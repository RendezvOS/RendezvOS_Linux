/*
 * Disk page-cache writeback on the VFS data thread (S2b).
 * Timer only posts TIMER_EXPIRE into this thread's inbox; writeback nests
 * FAT WRITE/FLUSH and resumes on VFS_MSG_BE_DONE. No blocking waits.
 */

#include "vfs_fsm_internal.h"

#include "vfs_handle.h"
#include "vfs_mount.h"
#include "vfs_page_cache.h"

#include <common/mm.h>
#include <common/string.h>
#include <linux_compat/errno.h>
#include <linux_compat/fs/vfs_path.h>
#include <linux_compat/ipc/fsm_hang_timeout.h>
#include <modules/log/log.h>
#include <rendezvos/error.h>
#include <rendezvos/ipc/ipc_serial.h>
#include <rendezvos/ipc/kmsg_system.h>
#include <rendezvos/mm/allocator.h>
#include <rendezvos/smp/percpu.h>
#include <rendezvos/task/thread.h>
#include <rendezvos/time.h>

#define VFS_WB_TIMER_TOKEN 0x5646535742ULL
#define VFS_WB_PERIOD_MS   2000ull

static rendezvos_timer_event vfs_wb_event;
static bool vfs_wb_timer_inited;
static Thread_Base *vfs_wb_data_thr;
static vfs_fsm_job_t *vfs_wb_owner;
static vfs_fsm_job_t *vfs_wb_pending;

static vfs_fsm_disp_t vfs_fsm_wb_run(vfs_fsm_job_t *j);

static error_t vfs_fsm_wb_arm_timer(void)
{
        tick_t gap;
        error_t err;

        if (!vfs_wb_data_thr) {
                return -E_IN_PARAM;
        }
        if (vfs_wb_timer_inited) {
                if (rendezvos_timer_event_exist(&vfs_wb_event)) {
                        (void)rendezvos_timer_event_cancel(&vfs_wb_event);
                }
                (void)rendezvos_timer_event_fini(&vfs_wb_event);
                vfs_wb_timer_inited = false;
        }
        err = rendezvos_timer_event_init(&vfs_wb_event,
                                         0,
                                         NULL,
                                         vfs_wb_data_thr,
                                         VFS_WB_TIMER_TOKEN,
                                         NULL);
        if (err != REND_SUCCESS) {
                return err;
        }
        gap = rendezvos_time_ms_to_count(VFS_WB_PERIOD_MS);
        if (!gap) {
                gap = 1;
        }
        err = rendezvos_timer_event_add(&vfs_wb_event, arch_timer_read() + gap);
        if (err != REND_SUCCESS) {
                (void)rendezvos_timer_event_fini(&vfs_wb_event);
                return err;
        }
        vfs_wb_timer_inited = true;
        return REND_SUCCESS;
}

void vfs_fsm_wb_timer_start(void)
{
        vfs_wb_data_thr = get_cpu_current_thread();
        if (vfs_fsm_wb_arm_timer() != REND_SUCCESS) {
                pr_error("[VFS] writeback timer arm failed\n");
        }
}

static void vfs_fsm_wb_release(vfs_fsm_job_t *j)
{
        vfs_fsm_job_t *next;

        if (vfs_wb_owner != j) {
                return;
        }
        vfs_wb_owner = NULL;
        next = vfs_wb_pending;
        if (!next) {
                return;
        }
        vfs_wb_pending = next->wb_link;
        next->wb_link = NULL;
        vfs_wb_owner = next;
        (void)vfs_fsm_wb_run(next);
}

static void vfs_fsm_wb_finish(vfs_fsm_job_t *j, i64 result)
{
        vfs_fsm_wb_release(j);
        vfs_fsm_finish(j, result);
}

static bool vfs_fsm_wb_enqueue(vfs_fsm_job_t *j)
{
        vfs_fsm_job_t **pp;

        if (!vfs_wb_owner || vfs_wb_owner == j) {
                vfs_wb_owner = j;
                return false;
        }
        j->wb_link = NULL;
        pp = &vfs_wb_pending;
        while (*pp) {
                pp = &(*pp)->wb_link;
        }
        *pp = j;
        return true;
}

bool vfs_fsm_handle_wb_timer(const kmsg_t *km)
{
        i64 tok;
        vfs_fsm_job_t *j;
        struct allocator *alloc;

        if (!km || !fsm_hang_timeout_is_timer_opcode(km->hdr.opcode)) {
                return false;
        }
        if (ipc_serial_decode(km->payload, km->hdr.payload_len,
                              KMSG_FMT_SYSTEM_TIMER, &tok)
            != REND_SUCCESS) {
                return false;
        }
        if ((u64)tok != VFS_WB_TIMER_TOKEN) {
                return false;
        }

        (void)vfs_fsm_wb_arm_timer();
        if (km->hdr.opcode == KMSG_OP_SYSTEM_TIMER_CANCEL) {
                return true;
        }
        if (vfs_wb_owner || !vfs_page_cache_any_dirty_under(NULL)) {
                return true;
        }

        alloc = percpu(kallocator);
        j = vfs_fsm_job_alloc();
        if (!j || !alloc || !alloc->m_alloc) {
                if (j) {
                        vfs_fsm_job_free(j);
                }
                return true;
        }
        j->chunk = (u8 *)alloc->m_alloc(alloc, PAGE_SIZE);
        if (!j->chunk) {
                vfs_fsm_job_free(j);
                return true;
        }
        j->kind = VFS_KIND_WB;
        j->wb_flush = true;
        j->state = VFS_ST_RUN;
        vfs_fsm_jobs_add(j);
        vfs_wb_owner = j;
        (void)vfs_fsm_wb_pump(j);
        return true;
}

static vfs_fsm_disp_t vfs_fsm_wb_issue_flush(vfs_fsm_job_t *j)
{
        error_t e;

        if (!j->ino.backend_port) {
                vfs_fsm_wb_finish(j, j->kind == VFS_KIND_WB ? 0 : -LINUX_EIO);
                return VFS_FSM_DONE;
        }
        vfs_fsm_job_set_port(j, j->ino.backend_port);
        e = vfs_fsm_issue_be(j, VFS_BACKEND_OP_FLUSH, VFS_STEP_WB_FLUSH);
        if (e == REND_SUCCESS || e == -E_REND_AGAIN) {
                return VFS_FSM_PARKED;
        }
        vfs_fsm_wb_finish(j, -LINUX_EIO);
        return VFS_FSM_DONE;
}

static bool vfs_fsm_wb_load_file(vfs_fsm_job_t *j, const char *path)
{
        if (!vfs_page_cache_inode_for_wb(path, &j->ino)) {
                return false;
        }
        strncpy(j->wb_hold, j->ino.path, sizeof(j->wb_hold) - 1);
        j->wb_hold[sizeof(j->wb_hold) - 1] = '\0';
        j->pg_off = 0;
        return true;
}

/*
 * Write dirty pages, then optionally FLUSH. The file being written is
 * j->wb_hold (path/path2 stay intact for rename/umount).
 */
vfs_fsm_disp_t vfs_fsm_wb_pump(vfs_fsm_job_t *j)
{
        const char *mount = NULL;
        u64 len = 0;
        u64 page_off = 0;
        i64 got;
        error_t e;

        if (!j || !j->chunk) {
                if (j) {
                        vfs_fsm_wb_finish(j, -LINUX_EIO);
                }
                return VFS_FSM_DONE;
        }

        if (j->kind == VFS_KIND_UMOUNT) {
                mount = j->path;
        }

        for (;;) {
                if (!j->wb_hold[0]) {
                        char next[VFS_PATH_MAX];

                        if (j->kind == VFS_KIND_FSYNC
                            || j->kind == VFS_KIND_RENAME) {
                                break;
                        }
                        if (!vfs_page_cache_next_dirty(
                                    mount, NULL, next, sizeof(next))) {
                                break;
                        }
                        if (!vfs_fsm_wb_load_file(j, next)) {
                                vfs_page_cache_discard(next);
                                continue;
                        }
                }

                got = vfs_page_cache_take_dirty_page(
                        j->wb_hold, &j->pg_off, j->chunk, &len, &page_off);
                if (got < 0) {
                        vfs_fsm_wb_finish(j, got);
                        return VFS_FSM_DONE;
                }
                if (got == 0) {
                        if (j->kind == VFS_KIND_FSYNC) {
                                break;
                        }
                        if (j->kind == VFS_KIND_RENAME) {
                                if (strcmp_s(j->wb_hold, j->path, VFS_PATH_MAX)
                                            == 0
                                    && vfs_page_cache_file_dirty(j->path2)) {
                                        if (!vfs_fsm_wb_load_file(j, j->path2)) {
                                                vfs_fsm_wb_finish(j,
                                                                  -LINUX_EIO);
                                                return VFS_FSM_DONE;
                                        }
                                        continue;
                                }
                                break;
                        }
                        /*
                         * Periodic writeback may cross mounts. Flush the
                         * file just written before the next path retargets
                         * j->ino at another backend.
                         */
                        if (j->kind == VFS_KIND_WB && j->wb_flush
                            && j->wb_hold[0]) {
                                return vfs_fsm_wb_issue_flush(j);
                        }
                        j->wb_hold[0] = '\0';
                        continue;
                }

                j->page_byte = page_off;
                e = vfs_fsm_issue_io(j,
                                     &j->ino,
                                     VFS_BACKEND_OP_WRITE,
                                     page_off,
                                     len,
                                     j->chunk,
                                     VFS_STEP_WB_PAGE);
                if (e == REND_SUCCESS || e == -E_REND_AGAIN) {
                        return VFS_FSM_PARKED;
                }
                vfs_page_cache_finish_page_wb(j->wb_hold, page_off, false);
                vfs_fsm_wb_finish(j, -LINUX_EIO);
                return VFS_FSM_DONE;
        }

        if (j->kind == VFS_KIND_WB) {
                vfs_fsm_wb_finish(j, 0);
                return VFS_FSM_DONE;
        }

        if (j->wb_flush) {
                if (!j->ino.backend_port && j->wb_hold[0]) {
                        (void)vfs_page_cache_inode_for_wb(j->wb_hold, &j->ino);
                }
                if (!j->ino.backend_port && j->kind == VFS_KIND_FSYNC
                    && j->path[0]) {
                        (void)vfs_page_cache_inode_for_wb(j->path, &j->ino);
                        if (!j->ino.backend_port) {
                                j->ino.backend_port =
                                        vfs_mount_backend_port_for_path(j->path);
                        }
                }
                if (!j->ino.backend_port && j->kind == VFS_KIND_UMOUNT) {
                        j->ino.backend_port =
                                vfs_mount_backend_port_for_path(j->path);
                }
                return vfs_fsm_wb_issue_flush(j);
        }

        return VFS_FSM_DONE;
}

static vfs_fsm_disp_t vfs_fsm_rename_continue(vfs_fsm_job_t *j);

static void vfs_fsm_wb_complete(vfs_fsm_job_t *j)
{
        if (j->kind == VFS_KIND_RENAME) {
                (void)vfs_fsm_rename_continue(j);
                return;
        }
        if (j->kind == VFS_KIND_UMOUNT) {
                i64 rc = vfs_mount_unregister(j->path, j->umount_flags);

                vfs_fsm_wb_finish(j, rc);
                return;
        }
        vfs_fsm_wb_finish(j, 0);
}

void vfs_fsm_resume_wb(vfs_fsm_job_t *j, i64 nested_result)
{
        vfs_fsm_disp_t d;

        if (!j) {
                return;
        }
        vfs_fsm_apply_cred(j);
        vfs_fsm_running = j;

        if (j->step == VFS_STEP_WB_PAGE) {
                bool ok = nested_result >= 0;

                vfs_page_cache_finish_page_wb(j->wb_hold, j->page_byte, ok);
                if (!ok) {
                        vfs_fsm_wb_finish(j,
                                          nested_result < 0 ? nested_result :
                                                              -LINUX_EIO);
                        return;
                }
                vfs_page_cache_note_storage(
                        j->wb_hold, j->ino.storage, j->ino.size);
                vfs_handle_sync_path(
                        j->wb_hold, j->ino.storage, j->ino.size);
                {
                        vfs_fsm_kind_t kind = j->kind;
                        bool flush = j->wb_flush;

                        d = vfs_fsm_wb_pump(j);
                        if (d == VFS_FSM_PARKED || kind == VFS_KIND_WB) {
                                return;
                        }
                        if (kind == VFS_KIND_RENAME || !flush) {
                                vfs_fsm_wb_complete(j);
                        }
                }
                return;
        }

        if (j->step == VFS_STEP_WB_FLUSH) {
                if (nested_result < 0) {
                        vfs_fsm_wb_finish(j, nested_result);
                        return;
                }
                if (j->kind == VFS_KIND_WB) {
                        j->wb_hold[0] = '\0';
                        d = vfs_fsm_wb_pump(j);
                        if (d == VFS_FSM_PARKED) {
                                return;
                        }
                        return;
                }
                vfs_fsm_wb_complete(j);
                return;
        }

        vfs_fsm_wb_finish(j, -LINUX_EIO);
}

static vfs_fsm_disp_t vfs_fsm_wb_run(vfs_fsm_job_t *j)
{
        vfs_fsm_disp_t d;

        if (j->kind == VFS_KIND_FSYNC) {
                return vfs_fsm_start_fsync(j);
        }
        if (j->kind == VFS_KIND_UMOUNT) {
                return vfs_fsm_start_umount(j);
        }
        if (j->kind == VFS_KIND_RENAME) {
                return vfs_fsm_start_rename_wb(j);
        }
        d = vfs_fsm_wb_pump(j);
        if (d == VFS_FSM_DONE && j->kind == VFS_KIND_WB && !j->wb_flush) {
                vfs_fsm_wb_finish(j, 0);
        }
        return d;
}

vfs_fsm_disp_t vfs_fsm_start_fsync(vfs_fsm_job_t *j)
{
        vfs_open_handle_t *file;
        struct allocator *alloc = percpu(kallocator);
        vfs_fsm_disp_t d;

        if (!j) {
                return VFS_FSM_DONE;
        }
        file = vfs_handle_get(j->handle);
        if (!file) {
                vfs_fsm_finish(j, -LINUX_EBADF);
                return VFS_FSM_DONE;
        }
        if (file->ino.is_dir) {
                vfs_fsm_finish(j, -LINUX_EISDIR);
                return VFS_FSM_DONE;
        }

        if (!vfs_page_cache_disk_inode(&file->ino)) {
                if (file->ino.backend_caps & VFS_BACKEND_CAP_WRITE_CACHE) {
                        (void)vfs_page_cache_flush_backing(&file->ino);
                }
                vfs_fsm_finish(j, 0);
                return VFS_FSM_DONE;
        }

        if (vfs_fsm_wb_enqueue(j)) {
                return VFS_FSM_PARKED;
        }

        if (!j->chunk) {
                if (!alloc || !alloc->m_alloc) {
                        vfs_fsm_wb_finish(j, -LINUX_ENOMEM);
                        return VFS_FSM_DONE;
                }
                j->chunk = (u8 *)alloc->m_alloc(alloc, PAGE_SIZE);
                if (!j->chunk) {
                        vfs_fsm_wb_finish(j, -LINUX_ENOMEM);
                        return VFS_FSM_DONE;
                }
        }

        j->ino = file->ino;
        vfs_page_cache_sync_inode(&j->ino);
        strncpy(j->path, file->ino.path, sizeof(j->path) - 1);
        j->path[sizeof(j->path) - 1] = '\0';
        strncpy(j->wb_hold, file->ino.path, sizeof(j->wb_hold) - 1);
        j->wb_hold[sizeof(j->wb_hold) - 1] = '\0';
        j->pg_off = 0;
        j->wb_flush = true;
        d = vfs_fsm_wb_pump(j);
        return d;
}

vfs_fsm_disp_t vfs_fsm_start_umount(vfs_fsm_job_t *j)
{
        struct allocator *alloc = percpu(kallocator);
        char norm[VFS_PATH_MAX];
        vfs_fsm_disp_t d;

        if (!j) {
                return VFS_FSM_DONE;
        }
        vfs_path_normalize(j->path, norm, sizeof(norm));
        strncpy(j->path, norm, sizeof(j->path) - 1);
        j->path[sizeof(j->path) - 1] = '\0';

        if (!vfs_page_cache_any_dirty_under(j->path)) {
                vfs_fsm_finish(j,
                               vfs_mount_unregister(j->path, j->umount_flags));
                return VFS_FSM_DONE;
        }
        if (vfs_fsm_wb_enqueue(j)) {
                return VFS_FSM_PARKED;
        }
        if (!j->chunk) {
                if (!alloc || !alloc->m_alloc) {
                        vfs_fsm_wb_finish(j, -LINUX_ENOMEM);
                        return VFS_FSM_DONE;
                }
                j->chunk = (u8 *)alloc->m_alloc(alloc, PAGE_SIZE);
                if (!j->chunk) {
                        vfs_fsm_wb_finish(j, -LINUX_ENOMEM);
                        return VFS_FSM_DONE;
                }
        }
        memset(&j->ino, 0, sizeof(j->ino));
        j->ino.backend_port = vfs_mount_backend_port_for_path(j->path);
        j->wb_hold[0] = '\0';
        j->wb_flush = true;
        d = vfs_fsm_wb_pump(j);
        return d;
}

bool vfs_fsm_rename_needs_wb(vfs_fsm_job_t *j)
{
        if (!j) {
                return false;
        }
        return vfs_page_cache_file_dirty(j->path)
               || vfs_page_cache_file_dirty(j->path2);
}

static vfs_fsm_disp_t vfs_fsm_rename_continue(vfs_fsm_job_t *j)
{
        /* path/path2 were preserved; start_twopath is in vfs_fsm_path.c.
         * Re-enter by issuing the backend rename from here would duplicate
         * prep. The path resume hook calls start after writeback.
         */
        j->wb_flush = false;
        vfs_fsm_wb_release(j);
        return vfs_fsm_start_path(j);
}

vfs_fsm_disp_t vfs_fsm_start_rename_wb(vfs_fsm_job_t *j)
{
        struct allocator *alloc = percpu(kallocator);
        vfs_fsm_disp_t d;

        if (!j) {
                return VFS_FSM_DONE;
        }
        if (vfs_fsm_wb_enqueue(j)) {
                return VFS_FSM_PARKED;
        }
        if (!alloc || !alloc->m_alloc) {
                vfs_fsm_wb_finish(j, -LINUX_ENOMEM);
                return VFS_FSM_DONE;
        }
        if (!j->chunk) {
                j->chunk = (u8 *)alloc->m_alloc(alloc, PAGE_SIZE);
                if (!j->chunk) {
                        vfs_fsm_wb_finish(j, -LINUX_ENOMEM);
                        return VFS_FSM_DONE;
                }
        }
        if (vfs_page_cache_file_dirty(j->path)) {
                if (!vfs_fsm_wb_load_file(j, j->path)) {
                        vfs_fsm_wb_finish(j, -LINUX_EIO);
                        return VFS_FSM_DONE;
                }
        } else if (!vfs_fsm_wb_load_file(j, j->path2)) {
                vfs_fsm_wb_finish(j, -LINUX_EIO);
                return VFS_FSM_DONE;
        }
        j->wb_flush = true;
        d = vfs_fsm_wb_pump(j);
        if (d == VFS_FSM_DONE) {
                return vfs_fsm_rename_continue(j);
        }
        return d;
}

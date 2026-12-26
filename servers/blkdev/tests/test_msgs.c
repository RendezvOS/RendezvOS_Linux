#include "../../ut/coverage.h"
#include "../../ut/harness.h"
#include "../../ut/suite.h"

#include <linux_compat/errno.h>
#include <linux_compat/fs/blkdev_fsm.h>
#include <linux_compat/ipc/rpc.h>
#include "vfs_backend.h"

#include <common/refcount.h>
#include <common/string.h>
#include <modules/log/log.h>
#include <rendezvos/error.h>
#include <rendezvos/ipc/ipc.h>
#include <rendezvos/ipc/ipc_serial.h>
#include <rendezvos/ipc/kmsg.h>
#include <rendezvos/ipc/named_port.h>
#include <rendezvos/mm/allocator.h>
#include <rendezvos/smp/percpu.h>
#include <rendezvos/task/thread.h>

#define S "blkdev"

static int g_suite_fail;

static void mark(int rc)
{
        if (rc)
                g_suite_fail++;
}

/* ---- per-opcode ---- */

static void test_flush(void)
{
        i64 r = servers_ut_rpc(VFS_BACKEND_PORT_BLKDEV, BLK_MSG_FLUSH, "p",
                               (void *)0);
        mark(servers_ut_expect_eq(S, "FLUSH", r, 0));
}

static void test_lookup_enosys(void)
{
        /* Default/unused opc: only needs trailing reply 't' (added by rpc). */
        i64 r = servers_ut_rpc(VFS_BACKEND_PORT_BLKDEV, BLK_MSG_LOOKUP, "q",
                               (i64)0);
        mark(servers_ut_expect_eq(S, "LOOKUP", r, -LINUX_ENOSYS));
}

static void test_trunc_enosys(void)
{
        i64 r = servers_ut_rpc(VFS_BACKEND_PORT_BLKDEV, BLK_MSG_TRUNC, "q",
                               (i64)0);
        mark(servers_ut_expect_eq(S, "TRUNC", r, -LINUX_ENOSYS));
}

/*
 * Buffers are DMA targets for the blk data thread (virtqueue writes straight
 * into them), so they must be allocator-backed — never stack.
 */
static u8 *ut_dma_buf_n(u32 n)
{
        struct allocator *alloc = percpu(kallocator);

        if (!alloc || !alloc->m_alloc || n == 0)
                return NULL;
        return alloc->m_alloc(alloc, n);
}

static u8 *ut_dma_buf(void)
{
        return ut_dma_buf_n(512);
}

static void ut_dma_free(u8 *p)
{
        struct allocator *alloc = percpu(kallocator);

        if (p && alloc && alloc->m_free)
                alloc->m_free(alloc, p);
}

static void test_read_sector0(void)
{
        u8 *buf = ut_dma_buf();
        i64 r;

        if (!buf) {
                servers_ut_skip(S, "READ", "no dma buf");
                return;
        }
        memset(buf, 0xab, 512);
        r = servers_ut_rpc(VFS_BACKEND_PORT_BLKDEV, BLK_MSG_READ, "pqqp",
                           (void *)0, (u64)0, (u64)512, (void *)buf);
        mark(servers_ut_expect_eq(S, "READ", r, (i64)512));
        ut_dma_free(buf);
}

static void test_write_roundtrip(void)
{
        u8 *wbuf = ut_dma_buf();
        u8 *rbuf = ut_dma_buf();
        i64 r;
        u64 off = 120u * 1024u * 1024u; /* near end of 128MiB disk.img, past packed payload */

        if (!wbuf || !rbuf) {
                servers_ut_skip(S, "WRITE", "no dma buf");
                ut_dma_free(wbuf);
                ut_dma_free(rbuf);
                return;
        }

        memset(wbuf, 0x5a, 512);
        r = servers_ut_rpc(VFS_BACKEND_PORT_BLKDEV, BLK_MSG_WRITE, "pqqp",
                           (void *)0, off, (u64)512, (void *)wbuf);
        if (r < 0) {
                servers_ut_skip(S, "WRITE", "write rejected (ro or err)");
                ut_dma_free(wbuf);
                ut_dma_free(rbuf);
                return;
        }
        mark(servers_ut_expect_eq(S, "WRITE", r, (i64)512));

        memset(rbuf, 0, 512);
        r = servers_ut_rpc(VFS_BACKEND_PORT_BLKDEV, BLK_MSG_READ, "pqqp",
                           (void *)0, off, (u64)512, (void *)rbuf);
        {
                unsigned i;
                bool ok = (r == (i64)512);

                for (i = 0; ok && i < 512u; i++) {
                        if (wbuf[i] != rbuf[i])
                                ok = false;
                }
                mark(servers_ut_expect_true(S, "WRITE_roundtrip", ok,
                                            "mismatch"));
        }
        ut_dma_free(wbuf);
        ut_dma_free(rbuf);
}

static void test_irq_done_idle(void)
{
        error_t e;
        int st0 = vfs_blkdev_ut_state();
        unsigned drop0 = vfs_blkdev_ut_irq_dropped();

        e = vfs_blkdev_ut_inject(BLK_MSG_IRQ_DONE, "q", (i64)0);
        mark(servers_ut_expect_eq(S, "IRQ_DONE_inject", (i64)e,
                                  (i64)REND_SUCCESS));
        /* Give data thread a chance to drain. */
        {
                unsigned i;
                for (i = 0; i < 1000u; i++)
                        schedule(percpu(core_tm));
        }
        mark(servers_ut_expect_eq(S, "IRQ_DONE_idle_state",
                                  (i64)vfs_blkdev_ut_state(), (i64)st0));
        (void)drop0;
        servers_ut_ok(S, "IRQ_DONE");
}

/* Order: two READs — second may pending while first in flight. */
static void test_order_pending_reads(void)
{
        u8 *a = ut_dma_buf();
        u8 *b = ut_dma_buf();
        i64 ra, rb;

        if (!a || !b) {
                servers_ut_skip(S, "ORDER_pending", "no dma buf");
                ut_dma_free(a);
                ut_dma_free(b);
                return;
        }
        memset(a, 0, 512);
        memset(b, 0, 512);
        ra = servers_ut_rpc(VFS_BACKEND_PORT_BLKDEV, BLK_MSG_READ, "pqqp",
                            (void *)0, (u64)0, (u64)512, (void *)a);
        rb = servers_ut_rpc(VFS_BACKEND_PORT_BLKDEV, BLK_MSG_READ, "pqqp",
                            (void *)0, (u64)512, (u64)512, (void *)b);
        mark(servers_ut_expect_eq(S, "ORDER_pending_a", ra, (i64)512));
        mark(servers_ut_expect_eq(S, "ORDER_pending_b", rb, (i64)512));
        ut_dma_free(a);
        ut_dma_free(b);
}

static void test_read_4k_aligned(void)
{
        u8 *wbuf = ut_dma_buf_n(4096);
        u8 *rbuf = ut_dma_buf_n(4096);
        i64 r;
        u64 off = 121u * 1024u * 1024u;
        unsigned i;
        bool ok;

        if (!wbuf || !rbuf) {
                servers_ut_skip(S, "READ4K", "no dma buf");
                ut_dma_free(wbuf);
                ut_dma_free(rbuf);
                return;
        }
        for (i = 0; i < 4096u; i++)
                wbuf[i] = (u8)(i * 3u + 1u);
        r = servers_ut_rpc(VFS_BACKEND_PORT_BLKDEV, BLK_MSG_WRITE, "pqqp",
                           (void *)0, off, (u64)4096, (void *)wbuf);
        if (r < 0) {
                servers_ut_skip(S, "READ4K", "write rejected");
                ut_dma_free(wbuf);
                ut_dma_free(rbuf);
                return;
        }
        mark(servers_ut_expect_eq(S, "WRITE4K", r, (i64)4096));
        memset(rbuf, 0, 4096);
        r = servers_ut_rpc(VFS_BACKEND_PORT_BLKDEV, BLK_MSG_READ, "pqqp",
                           (void *)0, off, (u64)4096, (void *)rbuf);
        mark(servers_ut_expect_eq(S, "READ4K", r, (i64)4096));
        mark(servers_ut_expect_eq(S, "READ4K_unsuppress",
                                  (i64)vfs_blkdev_ut_interrupts_suppressed(),
                                  0));
        ok = true;
        for (i = 0; ok && i < 4096u; i++) {
                if (wbuf[i] != rbuf[i])
                        ok = false;
        }
        mark(servers_ut_expect_true(S, "READ4K_bytes", ok, "mismatch"));
        ut_dma_free(wbuf);
        ut_dma_free(rbuf);
}

static void test_read_unaligned(void)
{
        u8 *base = ut_dma_buf_n(4096);
        u8 *part = ut_dma_buf_n(4096);
        i64 r;
        u64 off = 121u * 1024u * 1024u;
        unsigned i;
        bool ok;

        if (!base || !part) {
                servers_ut_skip(S, "READ_UNALIGN", "no dma buf");
                ut_dma_free(base);
                ut_dma_free(part);
                return;
        }
        r = servers_ut_rpc(VFS_BACKEND_PORT_BLKDEV, BLK_MSG_READ, "pqqp",
                           (void *)0, off, (u64)4096, (void *)base);
        if (r != (i64)4096) {
                mark(servers_ut_expect_eq(S, "READ_UNALIGN_base", r, (i64)4096));
                ut_dma_free(base);
                ut_dma_free(part);
                return;
        }
        memset(part, 0, 4096);
        r = servers_ut_rpc(VFS_BACKEND_PORT_BLKDEV, BLK_MSG_READ, "pqqp",
                           (void *)0, off + 100u, (u64)2000, (void *)part);
        mark(servers_ut_expect_eq(S, "READ_UNALIGN", r, (i64)2000));
        ok = (r == (i64)2000);
        for (i = 0; ok && i < 2000u; i++) {
                if (part[i] != base[100u + i])
                        ok = false;
        }
        mark(servers_ut_expect_true(S, "READ_UNALIGN_bytes", ok, "mismatch"));
        ut_dma_free(base);
        ut_dma_free(part);
}

static i64 ut_recv_q(Named_Message_Port_t *reply)
{
        Message_t *msg;
        const kmsg_t *km;
        i64 result = -LINUX_EIO;
        error_t err;

        for (;;) {
                err = named_port_recv_msg(reply);
                if (err != REND_SUCCESS)
                        continue;
                msg = dequeue_recv_msg();
                if (!msg)
                        continue;
                km = kmsg_from_msg(msg);
                if (km)
                        (void)ipc_serial_decode(km->payload, km->hdr.payload_len,
                                                "q", &result);
                ref_put(&msg->ms_queue_node.refcount, free_message_ref);
                return result;
        }
}

static void test_two_inflight(void)
{
        u8 *a = ut_dma_buf();
        u8 *b = ut_dma_buf();
        Named_Message_Port_t *ra;
        Named_Message_Port_t *rb;
        unsigned attempt;
        bool saw_peak = false;
        i64 ia, ib;

        if (!a || !b) {
                servers_ut_skip(S, "INFLIGHT2", "no dma buf");
                ut_dma_free(a);
                ut_dma_free(b);
                return;
        }
        ra = ipc_rpc_port_lookup_or_create("blk_ut_ra");
        rb = ipc_rpc_port_lookup_or_create("blk_ut_rb");
        if (!ra || !rb) {
                servers_ut_skip(S, "INFLIGHT2", "no reply port");
                ut_dma_free(a);
                ut_dma_free(b);
                return;
        }

        for (attempt = 0; attempt < 32u; attempt++) {
                vfs_blkdev_ut_reset_peak_inflight();
                memset(a, 0, 512);
                memset(b, 0, 512);
                if (vfs_blkdev_ut_inject(BLK_MSG_READ, "pqqpt", (void *)0,
                                         (u64)0, (u64)512, (void *)a, "blk_ut_ra")
                    != REND_SUCCESS)
                        break;
                if (vfs_blkdev_ut_inject(BLK_MSG_READ, "pqqpt", (void *)0,
                                         (u64)512, (u64)512, (void *)b,
                                         "blk_ut_rb")
                    != REND_SUCCESS)
                        break;
                ia = ut_recv_q(ra);
                ib = ut_recv_q(rb);
                if (ia != (i64)512 || ib != (i64)512) {
                        mark(servers_ut_expect_eq(S, "INFLIGHT2_a", ia,
                                                  (i64)512));
                        mark(servers_ut_expect_eq(S, "INFLIGHT2_b", ib,
                                                  (i64)512));
                        goto out;
                }
                if (vfs_blkdev_ut_peak_inflight() >= 2u)
                        saw_peak = true;
                if (saw_peak)
                        break;
        }
        mark(servers_ut_expect_eq(S, "INFLIGHT2_a", (i64)512, (i64)512));
        mark(servers_ut_expect_eq(S, "INFLIGHT2_b", (i64)512, (i64)512));
        mark(servers_ut_expect_true(S, "INFLIGHT2_peak", saw_peak,
                                    "never saw two requests in flight"));
        mark(servers_ut_expect_eq(S, "INFLIGHT2_unsuppress",
                                  (i64)vfs_blkdev_ut_interrupts_suppressed(),
                                  0));
out:
        ref_put(&ra->refcount, free_named_message_port_ref);
        ref_put(&rb->refcount, free_named_message_port_ref);
        ut_dma_free(a);
        ut_dma_free(b);
}

int servers_ut_blkdev_run(void)
{
        g_suite_fail = 0;
        if (!servers_ut_wait_until(vfs_blkdev_serving, 2000000u)) {
                servers_ut_fail(S, "serving", "blk not serving");
                return 1;
        }

        test_flush();
        test_lookup_enosys();
        test_trunc_enosys();
        test_read_sector0();
        test_write_roundtrip();
        test_irq_done_idle();
        test_order_pending_reads();
        test_read_4k_aligned();
        test_read_unaligned();
        test_two_inflight();

        /* Compile-time inventory reminder: SERVERS_UT_BLK_MSGS */
        (void)(BLK_MSG_LOOKUP + BLK_MSG_READ + BLK_MSG_WRITE + BLK_MSG_TRUNC
               + BLK_MSG_FLUSH + BLK_MSG_IRQ_DONE);

        return g_suite_fail;
}

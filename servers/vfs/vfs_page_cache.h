#ifndef _VFS_PAGE_CACHE_H_
#define _VFS_PAGE_CACHE_H_

#include <common/types.h>

#include "vfs_backend_ops.h"

struct page_slice;

void vfs_page_cache_reset(void);
void vfs_page_cache_drop(const char *path);

i64 vfs_page_cache_read_inode(const vfs_inode_t *ino, u64 offset, void *buf,
                              u64 len);

/*
 * Hit only: never populate on miss (no sync backend fill).
 * Returns -LINUX_EAGAIN if the file is not already cached.
 * Safe to call from VFS data/coop (unlike read_inode → ensure → fill).
 */
i64 vfs_page_cache_try_read_inode(const vfs_inode_t *ino, u64 offset, void *buf,
                                  u64 len);

i64 vfs_page_cache_write_inode(const vfs_inode_t *ino, u64 offset,
                               const void *buf, u64 len);

/*
 * S2 fill-on-reply (IO_PERF_PLAN): insert bytes that a backend READ already
 * delivered into the cache. Only pages fully covered by [offset, offset+len)
 * are stored (the page spanning EOF may be zero-padded to the file size —
 * those bytes are never served). A partially fetched page is skipped: it
 * would cache zeros for bytes we never read.
 * Pure CPU + kalloc, best-effort (silently no-ops on cap overflow, mapped
 * backend which self-fills, stale entry size, or OOM). Safe from the VFS
 * data dispatch — no waits (unlike read_inode → ensure → fill).
 */
void vfs_page_cache_fill_inode(const vfs_inode_t *ino, u64 offset,
                               const void *buf, u64 len);

i64 vfs_page_cache_clone_inode(const vfs_inode_t *ino,
                               struct page_slice **out_slice);

/* Write-through mirror after ramfs backend persisted bytes. */
void vfs_page_cache_sync_write(const vfs_inode_t *ino, u64 offset,
                               const void *buf, u64 len);

/* ramfs: copy dirty cache to kmalloc; cpio: drop overlay (no writeback). */
i64 vfs_page_cache_flush_backing(const vfs_inode_t *ino);
void vfs_page_cache_drop_backing(const vfs_inode_t *ino);

/*
 * Disk writeback cache (S2b). Safe on the VFS data thread: no backend waits.
 * A disk inode is WRITE_SOURCE without WRITE_CACHE / FLUSH_DROP.
 */
bool vfs_page_cache_disk_inode(const vfs_inode_t *ino);

/*
 * True when every on-disk byte of the page at @p page_off is either already
 * cached or fully covered by the pending write [@p wr_off, @p wr_off+@p wr_len).
 * False means the FSM must nest a page READ before storing the write.
 */
bool vfs_page_cache_write_page_ready(const vfs_inode_t *ino, u64 page_off,
                                     u64 wr_off, u64 wr_len);

/*
 * Store @p len bytes at @p offset, growing the cached file, marking pages
 * dirty. Missing pages are allocated zeroed — caller must have filled any
 * page that still needs on-disk bytes. Returns bytes stored or negative errno.
 */
i64 vfs_page_cache_store_dirty(const vfs_inode_t *ino, u64 offset,
                               const void *buf, u64 len);

/* Override LOOKUP/fstat size+storage from a dirty or extended cache entry. */
void vfs_page_cache_sync_inode(vfs_inode_t *ino);

bool vfs_page_cache_file_dirty(const char *path);
bool vfs_page_cache_any_dirty_under(const char *mount);

/*
 * Next dirty disk page of @p path at or after @p pgoff_io.
 * Copies the page snapshot into @p buf (up to PAGE_SIZE) and sets *@p len_out
 * to the bytes that belong to the file. Marks the page writeback-in-flight.
 * Returns 1 if a page was taken, 0 if none, negative on error.
 */
i64 vfs_page_cache_take_dirty_page(const char *path, u64 *pgoff_io, void *buf,
                                   u64 *len_out, u64 *page_off_out);

/* Writeback reply: clear dirty unless the page was rewritten meanwhile. */
void vfs_page_cache_finish_page_wb(const char *path, u64 page_off, bool ok);

/* After FAT WRITE mutates cluster/size, publish onto cache + caller refreshes handles. */
void vfs_page_cache_note_storage(const char *path, void *storage, u64 size);

/*
 * Next dirty disk file whose path is under @p mount (NULL = any).
 * @p after NULL starts at the beginning. Returns false when exhausted.
 */
bool vfs_page_cache_next_dirty(const char *mount, const char *after, char *out,
                               u64 out_cap);

/* Fill a backend inode from the cache entry (path, storage, size, caps). */
bool vfs_page_cache_inode_for_wb(const char *path, vfs_inode_t *out);

/* Drop even if dirty. Used when the file is unlinked or truncated. */
void vfs_page_cache_discard(const char *path);

#endif /* _VFS_PAGE_CACHE_H_ */

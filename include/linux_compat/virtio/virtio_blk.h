#ifndef _LINUX_COMPAT_VIRTIO_BLK_H_
#define _LINUX_COMPAT_VIRTIO_BLK_H_

#include <common/stdbool.h>
#include <common/types.h>
#include <linux_compat/virtio/virtio.h>
#include <rendezvos/error.h>

struct Thread_Base;

#define VIRTIO_BLK_T_IN  0u
#define VIRTIO_BLK_T_OUT 1u

#define VIRTIO_BLK_S_OK    0u
#define VIRTIO_BLK_S_IOERR 1u

#define VIRTIO_BLK_SECTOR_SIZE 512u

/* Runtime FSM depth. Boot/smoke still issues one sync xfer at a time. */
#define VIRTIO_BLK_DEPTH_MAX 8u

struct virtio_blk_req_hdr {
        u32 type;
        u32 reserved;
        u64 sector;
} __attribute__((packed));

#define VIRTIO_BLK_DEV_MAX 2u

/** Probe pci then mmio; bind every block device up to VIRTIO_BLK_DEV_MAX. */
error_t virtio_blk_probe(void);

u32 virtio_blk_count(void);
bool virtio_blk_present(void);
bool virtio_blk_present_dev(u32 dev);
u64 virtio_blk_capacity_sectors(void);
u64 virtio_blk_capacity_sectors_dev(u32 dev);

/**
 * Sector I/O (512-byte units). @p buf must be DMA-reachable (kmalloc), not
 * stack. Sync helpers poll get_buf (boot/smoke); runtime I/O uses submit +
 * IRQ→notify + try_complete (blkdev FSM).
 */
error_t virtio_blk_read_sectors(u64 sector, void *buf, u32 nsectors);
error_t virtio_blk_write_sectors(u64 sector, const void *buf, u32 nsectors);
error_t virtio_blk_read_sectors_dev(u32 dev, u64 sector, void *buf,
                                    u32 nsectors);
error_t virtio_blk_write_sectors_dev(u32 dev, u64 sector, const void *buf,
                                     u32 nsectors);

/**
 * Async: allocate DMA header + virtqueue_add. Does NOT kick. @p cookie_out is
 * opaque until virtio_blk_finish. Up to VIRTIO_BLK_DEPTH_MAX requests may be
 * in flight; submit fails with -E_RENDEZVOS when the device is full or wedged
 * after a timed-out sync xfer.
 *
 * Ordering contract (IRQ mode): submit → publish your "waiting for IRQ"
 * state → virtio_blk_kick_dev(). Kicking before the state is published lets
 * the completion interrupt race ahead and get dropped.
 */
error_t virtio_blk_submit(u32 type, u64 sector, void *buf, u32 nsectors,
                          void **cookie_out);
error_t virtio_blk_submit_dev(u32 dev, u32 type, u64 sector, void *buf,
                              u32 nsectors, void **cookie_out);

/** Notify the device after submit + state publish (see ordering contract). */
void virtio_blk_kick_dev(u32 dev);

/** Non-blocking harvest. -E_REND_AGAIN if used ring empty or a slot was
 * skipped. */
error_t virtio_blk_try_complete(void **cookie_out, u32 *len_out);
error_t virtio_blk_try_complete_dev(u32 dev, void **cookie_out, u32 *len_out);

/**
 * True while used->idx != last_used_idx. Drain loops must use this, not
 * "get_buf returned NULL": a bogus used id also returns NULL after skipping
 * one slot, and treating that as empty drops the remaining completions.
 */
bool virtio_blk_used_pending_dev(u32 dev);

/**
 * Runtime IRQ suppression. Only the blk data thread may call this: it is
 * the sole writer of avail->flags after irq completion is armed. ISR never
 * touches the flag. suppress=true sets NO_INTERRUPT; false clears it.
 * Both paths virtio_wmb() so the device observes the flag before the next
 * used-ring publish / interrupt decision.
 */
void virtio_blk_set_interrupt_suppress_dev(u32 dev, bool suppress);
bool virtio_blk_interrupts_suppressed_dev(u32 dev);

/**
 * Check device status byte and free the submit cookie. Returns REND_SUCCESS
 * or -E_RENDEZVOS / -E_IN_PARAM.
 */
error_t virtio_blk_finish(void *cookie);

/**
 * Bind this disk's IRQ notify to @p thr. Core ISR acks the device, then
 * delivers @p opcode / "q" / 0 to the thread inbox (system proxy).
 */
error_t virtio_blk_bind_irq_notify_dev(u32 dev, struct Thread_Base *thr,
                                       u32 module, u32 opcode);

/** Clear NO_INTERRUPT and arm irq_mode after notify is registered. */
void virtio_blk_enable_irq_completion(void);
void virtio_blk_enable_irq_completion_dev(u32 dev);

#endif

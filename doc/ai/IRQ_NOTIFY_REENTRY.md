# IRQ notify and per-CPU reentry gate

Status: implemented · remote bind result/busy 2026-12-27 · paired `run_all` `pass=54 fail=0` · `SERVER_UT` `pass=118 fail=0 skip=0`
Scope: core IRQ delivery + same-CPU reentry into allocator/`map` and other gated sections. Compat blk ISR consumes the new bind API.
Rename 2026-12-22: gate is `irq_reentry_*`. Local and claimed global IRQs carry the same `struct irq_deferred` hooks. Deferred pending-list and hook ops live in `irq_deferred`, not `irq_space`. Each CPU inits that pending list and its own local IRQ deferred nodes at the start of `arch_start_core`, before `register_irq_handler` can detach a local node. Each irq space inits global entry deferred nodes at space create. Install, pend, and ISR do not lazy-init those links. `irq_deferred_detach` births a local node that is not yet valid: BSP `register_irq_handler` can write another CPU’s still-zeroed local slot before that AP starts. That birth stays on detach, not on `arch_register_fixed_trap`. `virt_mm_init` may leave the reentry gate earlier; `list_empty` stays “initialized and circular to self”, and pend/drain skip a pending list that fails `list_node_is_valid`. Installing hooks does not enqueue. Once installed, hooks stay until a later register replaces them. NULL `deliver` means that IRQ has no deferred work. Detach unlinks a pending node and leaves the hooks. Defer hangs that IRQ on this CPU’s pending list. Outermost `irq_reentry_leave` drains that list: snapshot the tail, deliver only that batch. Failed nodes and nodes that pend during the drain wait for the next leave. Each node stays irq-off for take, deliver/send, and unlink-or-keep; IRQs restore only between nodes. Timer one-shots stay one irq-off batch on the timer node. Same-line coalesce is pending-list membership. Unbound IRQs ack and do nothing else.

## Why

Device IRQ and timer expire used to allocate and send IPC in the ISR. Kernel threads and syscall windows run with IRQs enabled. Same-CPU reentry into `kalloc` / `kfree` / `map` / `pmm` deadlocks MCS nodes and corrupts per-CPU allocator and `Map_Handler` state. Those paths were unlocked or per-CPU precisely because the same core was assumed not to reenter.

Constraints kept:

- Kernel threads stay interruptible except one deferred node's send window on outermost leave.
- IRQ may still cause allocation and a message; the send may be deferred, not refused forever.
- Soft IPI / TLB shootdown stay immediate outside that per-node window.
- x86 kernel TLB remains local `invlpg`; this change does not add kernel shootdown.

## Design

### 1. Device IRQ is a core notify source

Non-fixed device IRQs no longer take an upper-layer C handler.

1. `device_request_irq(dev, ack, ack_ctx, attr, &local)` claims the line, stores `irq_attr`, enables the line. Target may still be unbound. The claimed entry stores `struct irq_ack`. `trap_handler` delivers every claimed global IRQ through `irq_notify_isr`; global entries have no ISR pointer. GIC extra INTIDs are claimed global replicas that stay unbound, so notify acks nothing and returns. Future LPI / MSI spaces are ordinary global spaces on the same path.
2. `irq_notify_global_bind(cpu, local, &bind)` later names an `ipc_dest` plus `module` / `opcode` / `token`. The claimed global entry stores that same `irq_notify_bind` payload. Timer stays on `local_irq` and does not carry it. `@p cpu` is the IRQ owner. Dest is written and read only on that CPU: same-core bind irqsave; another CPU fills the owner's `irq_notify_bind_message` slot, sends the existing soft IPI doorbell, and waits until the owner applies bind. That busy/done wait is unbounded, like x86 TLB shootdown. Bind stores dest only; it does not send and does not replay IRQs that arrived while unbound. Each CPU inits that bind IPI slot in `arch_start_core` after `smp_ipi_init`; this is per-CPU trap bring-up, not an initcall.
3. ISR always: device `ack` if provided, then controller EOI in `trap_handler`.
4. Unbound IRQ: ack/EOI only. No pending list, no message.
5. Bound IRQ: if this CPU’s reentry gate is free and the line is not already on the pending list, `irq_notify_isr` calls `irq_notify_deliver_deferred`. If the gate is held, the line is already linked, or that send still owes work, hang the IRQ on this CPU’s pending list and return. Leave-path drain calls the same `irq_notify_deliver_deferred`.

IPI, timer hardware handling, spurious, exceptions, and syscall stay on their existing handlers. Timer expire *delivery* uses the same gate.

### 2. Per-CPU IRQ reentry nesting gate

The gate records that this CPU is inside a section an ISR must not reenter. Current callers are the MM/allocator paths, but the gate is same-CPU IRQ reentry, not an MM lock.

A per-CPU atomic nesting count covers every entry that mutates this CPU’s allocator, `Map_Handler`, pmm MCS node, or radix entry lock:

- `m_alloc` / `m_free` / `kalloc_process_cross_cpu_frees`
- `map` / `unmap` / `have_mapped` / map-handler window slots
- `pmm_lock` / `pmm_zone_lock` (covers `pmm_alloc` / `pmm_free` / refcount)
- `radix_entry_lock` / `unlock`

Enter increments. Leave decrements. Nested calls from the same CPU are normal (`kalloc` → `map` → `pmm`). The count is not a reject-on-reentry CAS bit.

IRQ send checks the count. Non-zero means “this CPU is inside a gated section”: enqueue the bound IRQ, do not allocate. When the outermost leave returns the count to 0, leave drains this CPU’s pending list.

If the count is 0 and the line is not already linked, the ISR may allocate and send immediately.

### 3. Deferred deliver rules

- Deferred deliver runs on the outermost `irq_reentry_leave`, after the count is back to 0. Gate-free ISR send stays inline in the IRQ handler.
- Drain saves local IRQs, snapshots the pending-list tail, then delivers only that batch. Each node is unlinked, then `deliver` runs and returns whether the node still owes work. True requeues the node at the current tail, after the snapshot. IRQs restore only between nodes. An empty list restores immediately. Nodes that pend while IRQs are restored, and nodes whose deliver failed, wait for the next leave.
- Deferred deliver itself allocates, so it re-enters the gate. Nested leave sees `irq_deferred_delivering` and returns without draining again.
- One outermost leave drains once. If deliver still fails, the IRQ stays on the pending list and the next outermost leave retries. Deliver must not spin forever.
- Retryable deliver failures (`-E_REND_AGAIN`, `-E_REND_NO_MEM`) leave the IRQ on the pending list.
- A deferred timer one-shot that cannot re-enter the tree is put back on the defer list. Timer registers those callbacks on its `local_irq` slot at init; `irq_global_alloc` installs `irq_notify_deliver_deferred` on the claimed entry. Those hooks stay for the timer CPU lifetime and for the claimed entry until a later register replaces them. `irq_notify` does not install deferred hooks. Free and local handler register detach the pending node; they do not drop the hooks. Defer hangs the IRQ on the pending list. Timer events themselves stay on `timer_notify_defer`. The timer deliver path keeps IRQs off for the whole one-shot batch so same-CPU cancel/fini still sees the event.
- Device `ack` stays in the ISR before send. Controller EOI stays in `trap_handler`. Deferred hooks only retry the send.
- Multiple IRQs on the same bound line coalesce because the IRQ is already on the pending list. Queued devices keep the event in the device ring; the message is only a wake hint.
- `irq_reentry_leave` on a zero count silently clamps the count to 0. The maintainer accepts that missing diagnostic as a known limitation.
- Owner-CPU defer enqueues on that CPU’s pending list. Dest bind/unbind runs on the owner CPU. Remote bind waits with `done_gen < expect_gen`, copies `result`, then releases `busy`. The IPI handler writes `result` then `done_gen` and leaves `busy` set. That busy/done wait has no spin cap. The next bound IRQ on the owner CPU sends.
- Known limitation, accepted: a failed deferred send retries only on the next outermost leave. Same-line coalesce keeps that line from pending again while the node stays linked. There is no earlier retry and no drop/unbind default.
- The unlink / deliver / failed-requeue window stays irq-off, so a same-CPU ISR cannot pend the same node in that gap.

## Call chain that must not reenter

```text
IRQ notify
  → kmsg_create / create_message_with_msg     // kalloc
       → maybe pmm + radix + map(root_vspace)
  → ipc_system_deliver_to / try_deliver
       → create_message_structure             // kalloc again
```

IPC queues themselves are lock-free. Bind stores a live `ipc_dest`, so the ISR does not take the named-port table lock. Timer one-shots and IRQ notify both build their kmsg, then `ipc_system_send`.

## Non-goals

- No irqsave on MCS wait.
- No split of PTE update and TLB flush.
- No ban on IRQ-caused IPC.
- No change to `core/docs/v0.1/full/` in this batch.

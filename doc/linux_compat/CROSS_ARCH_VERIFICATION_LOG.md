# Cross-Architecture Verification Log (linux_layer)

> **Purpose**: Record **paired** x86_64 / aarch64 runs after proc/signal/wait milestones.
> Harness PASS alone is insufficient — compare **stdout structure** and kernel-side noise.

**Last updated**: 2027-01-01（core `v0.1.3` 正式版配对验证 · **x86_64 + aarch64** `run_all` + `SERVER_UT`）

---

## 2027-01-01 — core v0.1.3 正式版（sync-trap IRQ 继承 + schedule 中断自保）

维护者在 `cd74be9`（`v0.1.3-rc` 之后唯一增量）上完成双架构配对验证，据此把 core tag 从 `v0.1.3-rc` 升为 **`v0.1.3`**（`cd74be9`）。维护者确认双架构配对通过；本次未保留逐条 stdout 明细，故不附数字。

**core 变更（`cd74be9`）**：
- 同步 trap 新增 `inherit_irq_state`（`struct arch_trap_desc` + `arch_trap_inherit_irq`）：`trap_handler` 入口按被中断帧的开关位重新开中断，NMI / `#DF` / `#MC` 及向量 ≥32 的 IRQ 保持关中断。动机：page fault 路径将来要在其中走 IPC（IPC 含 `schedule`），同步陷入的中断上下文实际需要开中断。
- `schedule()` 自保：入口 `arch_irq_local_save()`，`switch_to` 后 / `use_old_thread` 出口 `arch_irq_local_restore()`。替代旧契约"ISR 内禁止 schedule"（旧 `task_manager.c` 注释块删除）。
- aarch64 trap_info 改用 `union irq_source` 表示 + `aarch64_ec_map` 表；删除旧位打包宏（兼容层无引用，零适配）。

**结果**：`run_all` 与 `SERVER_UT=1` 双架构配对通过（维护者确认；具体数字以其运行记录为准）。

---

## 2026-12-28 — log MCS saves local IRQs

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=54 fail=0`** | **`pass=54 fail=0`** |
| `SERVER_UT=1` | **`pass=118 fail=0 skip=0`** | **`pass=118 fail=0 skip=0`** |
| CMDLINE | `sh /disk/tests/run_all.sh` | 同左 |
| Disks | `vd0` `disk.img` 262144 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**core**: `pr_*` and `log_put_locked` save local IRQs before the log MCS and restore after unlock. `sys_write` uses `log_put_locked`. `print` / `printk` stay unlocked. Default `SERVER_UT=0` x86_64 config and user payload restored.

---

## 2026-12-27 — remote bind handshake and portable sys_ctrl.h

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=54 fail=0`** | **`pass=54 fail=0`** |
| `SERVER_UT=1` | **`pass=118 fail=0 skip=0`** | **`pass=118 fail=0 skip=0`** |
| CMDLINE | `sh /disk/tests/run_all.sh` | 同左 |
| Disks | `vd0` `disk.img` 262144 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**core**: remote `irq_notify_global_bind` waits with `done_gen < expect_gen`; the waiter copies `result` then releases `busy`. Common `.c` files include `rendezvos/sys_ctrl.h`. Default `SERVER_UT=0` x86_64 config and user payload restored.

---

## 2026-12-27 — irq_global_free keeps ack/notify; system-send busy is IPC_BUSY

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=54 fail=0`** | **`pass=54 fail=0`** |
| `SERVER_UT=1` | **`pass=118 fail=0 skip=0`** | **`pass=118 fail=0 skip=0`** |
| CMDLINE | `sh /disk/tests/run_all.sh` | 同左 |
| Disks | `vd0` `disk.img` 262144 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**core**: `irq_global_free` only unclaims occupancy. Unload unbinds dest and clears ack before free. Pre-stage system-send busy is `-E_REND_IPC_BUSY`. Default `SERVER_UT=0` x86_64 config and user payload restored.

---

## 2026-12-27 — ipc_system send splits pre-stage BUSY from AGAIN

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=54 fail=0`** | **`pass=54 fail=0`** |
| `SERVER_UT=1` | **`pass=118 fail=0 skip=0`** | **`pass=118 fail=0 skip=0`** |
| CMDLINE | `sh /disk/tests/run_all.sh` | 同左 |
| Disks | `vd0` `disk.img` 262144 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**core**: `ipc_system_*` 在 stage 前的无 sender / 槽忙改为 `-E_REND_BUSY`；`-E_REND_AGAIN` 只表示 stage 之后、消息已由 core 放掉。`port.c` 与各投递调用方按 `ipc_system_send_msg_kept` 决定 put。默认 `SERVER_UT=0` x86_64 配置与 user payload 已恢复。

---

## 2026-12-27 — irq_global_free dest snapshot then put

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=54 fail=0`** | **`pass=54 fail=0`** |
| `SERVER_UT=1` | 本批未跑 | 本批未跑 |
| CMDLINE | `sh /disk/tests/run_all.sh` | 同左 |
| Disks | `vd0` `disk.img` 262144 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**core**: `irq_global_free` 改为快照 `notify.dest`、清零 `notify`、restore IRQ 后再 `ipc_dest_put`。配套只改了明确错误的文档。`SERVER_UT` 未跑。默认 `SERVER_UT=0` x86_64 配置与 user payload 已恢复。

---

## 2026-12-26 — restore system deliver pre-stage/post-stage ownership

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=54 fail=0`** | **`pass=54 fail=0`** |
| `SERVER_UT=1` | **`pass=118 fail=0 skip=0`** | **`pass=118 fail=0 skip=0`** |
| CMDLINE | `sh /disk/tests/run_all.sh` | 同左 |
| Disks | `vd0` `disk.img` 262144 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**core**: 恢复 `ipc_system_*` 原契约：stage 前失败消息仍归调用者；stage 成功后，成功由 transfer 消耗，失败清槽并 `ref_put`。`create_message_with_msg` 分配失败不再在函数内 put `Msg_Data`。`ipc_transfer_message` fill 失败仍直接 put 发送侧节点。调用方不再在 staged 失败后 put。`ipc_rpc_deliver_owned` 恢复 spare ref。`port.c` 去掉后来加上的 `-E_RENDEZVOS` 判定，恢复失败即 put。默认 `SERVER_UT=0` x86_64 镜像已恢复。

---

## 2026-12-26 — system deliver keeps the create ref on failure

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=54 fail=0`** | **`pass=54 fail=0`** |
| `SERVER_UT=1` | **`pass=118 fail=0 skip=0`** | **`pass=118 fail=0 skip=0`** |
| CMDLINE | `sh /disk/tests/run_all.sh` | 同左 |
| Disks | `vd0` `disk.img` 262144 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**core**: `create_message_with_msg` 成功后调用者已持有 `Message_t` 引用 1。`ipc_system_*` 失败只清 `send_pending_msg`，不再 put。成功仍由 transfer 消耗那一份。timer / notify / sleep / futex / wait / block_wake / port-close 失败路径由调用者 put。`create_message_with_msg` 分配失败会放下对 `Msg_Data` 的那次 get。默认 `SERVER_UT=0` x86_64 镜像已恢复。

---

## 2026-12-26 — time.c inline single-use helpers and drop extra scopes

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=54 fail=0`** | **`pass=54 fail=0`** |
| `SERVER_UT=1` | 未跑 | 未跑 |
| CMDLINE | `sh /disk/tests/run_all.sh` | 同左 |
| Disks | `vd0` `disk.img` 262144 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**core**: `time.c` 内联 `timer_event_defer_one` / `timer_event_on_defer` / `timer_have_deferred`，去掉 ISR 里只为声明局部变量而开的内层括号。`rendezvos_timer_event_exist_inner` 收成 `static`。`timer_deliver_deferred` 直接看 `timer_notify_defer` 是否为空，不再套一层 helper。默认 `SERVER_UT=0` x86_64 镜像已恢复。本批未跑 `SERVER_UT`。

---

## 2026-12-26 — irq_notify_deliver_deferred uses live dest pointer

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=54 fail=0`** | **`pass=54 fail=0`** |
| `SERVER_UT=1` | 未跑 | 未跑 |
| CMDLINE | `sh /disk/tests/run_all.sh` | 同左 |
| Disks | `vd0` `disk.img` 262144 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**core**: `irq_notify_deliver_deferred` 去掉本地 dest 快照，get/send/put 直接用 `&notify->dest`。ISR 与 leave drain 发送窗口内 dest 不会被改。默认 `SERVER_UT=0` x86_64 镜像已恢复。本批未跑 `SERVER_UT`。

---

## 2026-12-26 — irq_notify_deliver_deferred cleanup

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=54 fail=0`** | **`pass=54 fail=0`** |
| `SERVER_UT=1` | 未跑 | 未跑 |
| CMDLINE | `sh /disk/tests/run_all.sh` | 同左 |
| Disks | `vd0` `disk.img` 262144 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**core**: `irq_notify_deliver_deferred` 用 `goto out_put_dest` 收拢 `ipc_dest_put`。活 dest 仍先快照再 get/send/put。默认 `SERVER_UT=0` x86_64 镜像已恢复。本批未跑 `SERVER_UT`。

---

## 2026-12-26 — bind handshake msg naming; TLB IPI id starts invalid

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=54 fail=0`** | **`pass=54 fail=0`** |
| `SERVER_UT=1` | 未跑 | 未跑 |
| CMDLINE | `sh /disk/tests/run_all.sh` | 同左 |
| Disks | `vd0` `disk.img` 262144 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**core**: bind 握手槽改为 `irq_notify_bind_msg` / `irq_notify_bind_message`。x86 TLB 的 `smp_tlb_ipi_id` 初始化为 `IPI_ID_INVALID`，去掉 `smp_tlb_ipi_ready`。默认 `SERVER_UT=0` x86_64 镜像已恢复。本批未跑 `SERVER_UT`。已 review 的 `core/docs/v0.1/full/` 仍写着旧 ready 标志，本批未改。

---

## 2026-12-26 — bind IPI wait unbounded like TLB shootdown

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=54 fail=0`** | **`pass=54 fail=0`** |
| `SERVER_UT=1` | 未跑 | 未跑 |
| CMDLINE | `sh /disk/tests/run_all.sh` | 同左 |
| Disks | `vd0` `disk.img` 262144 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**core**: 去掉 `IRQ_NOTIFY_BIND_WAIT_SPINS`。`irq_notify_bind_remote` 的 busy / done 等待改成与 x86 TLB shootdown 相同的无界 `arch_cpu_relax()`。`smp_ipi_send` 失败仍清 `busy`。默认 `SERVER_UT=0` x86_64 镜像已恢复。本批未跑 `SERVER_UT`。

---

## 2026-12-26 — drop irq_notify_bind_ipi_ready

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=54 fail=0`** | **`pass=54 fail=0`** |
| `SERVER_UT=1` | 未跑 | 未跑 |
| CMDLINE | `sh /disk/tests/run_all.sh` | 同左 |
| Disks | `vd0` `disk.img` 262144 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**core**: 去掉 `irq_notify_bind_ipi_ready`。remote bind 不再每次复查 IPI 是否已 init。BSP 注册仍以 `irq_notify_bind_ipi_id != IPI_ID_INVALID` 防重复。默认 `SERVER_UT=0` x86_64 镜像已恢复。本批未跑 `SERVER_UT`。

---

## 2026-12-26 — ISR and deferred share irq_notify_deliver_deferred

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=54 fail=0`** | **`pass=54 fail=0`** |
| `SERVER_UT=1` | 未跑 | 未跑 |
| CMDLINE | `sh /disk/tests/run_all.sh` | 同左 |
| Disks | `vd0` `disk.img` 262144 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**core**: `irq_notify_isr` 在 gate 空闲且线未挂起时改调 `irq_notify_deliver_deferred`。收回只剩一个发送入口后的 `irq_notify_send`。bind 函数按 owner / remote / IPI / init / public bind 排在一起。默认 `SERVER_UT=0` x86_64 镜像已恢复。本批未跑 `SERVER_UT`。

---

## 2026-12-26 — drop irq_notify_clear and drop_bound

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=54 fail=0`** | **`pass=54 fail=0`** |
| `SERVER_UT=1` | 未跑 | 未跑 |
| CMDLINE | `sh /disk/tests/run_all.sh` | 同左 |
| Disks | `vd0` `disk.img` 262144 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**core**: 去掉 `irq_notify_clear` 和 `irq_notify_drop_bound`。unbind / rebind / `irq_global_free` 各自快照 dest、写入或置零 `notify`、再 `ipc_dest_put`。默认 `SERVER_UT=0` x86_64 镜像已恢复。本批未跑 `SERVER_UT`。

---

## 2026-12-26 — notify bind cleanup and payload assignment

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=54 fail=0`** | **`pass=54 fail=0`** |
| `SERVER_UT=1` | 未跑 | 未跑 |
| CMDLINE | `sh /disk/tests/run_all.sh` | 同左 |
| Disks | `vd0` `disk.img` 262144 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**core**: 收回只调用一次的 `irq_notify_bind_apply` / `irq_notify_bind_wait_flag` / `irq_notify_bound`。bind 在 dest get 之后整份写入 `irq_notify_bind`；clear 整份置零。`irq_register_deferred` 仍只写 `deliver` / `ctx`，不拷 `link`。默认 `SERVER_UT=0` x86_64 镜像已恢复。本批未跑 `SERVER_UT`。

---

## 2026-12-25 — deferred hooks stay installed; detach only unlinks

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=54 fail=0`** | **`pass=54 fail=0`** |
| `SERVER_UT=1` | 未跑 | 未跑 |
| CMDLINE | `sh /disk/tests/run_all.sh` | 同左 |
| Disks | `vd0` `disk.img` 262144 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**core**: deferred 钩子装上后保留到下一次 `irq_register_deferred` 替换。`NULL deliver` 表示这条 IRQ 不做 deferred。register 只在 `deliver` 和 `ctx` 都相同时直接成功。`irq_deferred_detach` 只摘 pending 链。`irq_global_free` 与 local `register_irq_handler` 走 detach。默认 `SERVER_UT=0` x86_64 镜像已恢复。本批未跑 `SERVER_UT`。

---

## 2026-12-25 — notify payload helpers

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=54 fail=0`** | **`pass=54 fail=0`** |
| `SERVER_UT=1` | 未跑 | 未跑 |
| CMDLINE | `sh /disk/tests/run_all.sh` | 同左 |
| Disks | `vd0` `disk.img` 262144 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**core**: `irq_register_deferred` 先 lookup 再处理 `NULL deliver`。global 登记按传入 `cpu_id` 找槽。notify 内部函数和 `irq_notify_clear` 只碰 `irq_notify_bind`；deferred `ctx` 指向 `entry->notify`。默认 `SERVER_UT=0` x86_64 镜像已恢复。本批未跑 `SERVER_UT`。

---

## 2026-12-24 — irq_notify / irq_deferred claim-free split

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=54 fail=0`** | **`pass=54 fail=0`** |
| `SERVER_UT=1` | 未跑 | 未跑 |
| CMDLINE | `sh /disk/tests/run_all.sh` | 同左 |
| Disks | `vd0` `disk.img` 262144 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**core**: 去掉 `irq_notify_entry_attach` / `detach`。`irq_notify` 只管 dest 与 `irq_notify_entry_clear`。`irq_global_alloc` 经 `irq_register_deferred` 装上 `irq_notify_deliver_deferred`。`irq_global_free` 分别 `irq_deferred_clear`、`irq_notify_entry_clear`、清 `ack`。默认 `SERVER_UT=0` x86_64 镜像已恢复。本批未跑 `SERVER_UT`。

---

## 2026-12-24 — deferred drain walk to snapshot tail

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=54 fail=0`** | **`pass=54 fail=0`** |
| `SERVER_UT=1` | 未跑 | 未跑 |
| CMDLINE | `sh /disk/tests/run_all.sh` | 同左 |
| Disks | `vd0` `disk.img` 262144 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**core**: `irq_deliver_deferred` 主循环改成从头处理到快照尾。去掉 `last` 和开中断后的 valid 复查。快照尾若被 clear 摘走，这一批结束。默认 `SERVER_UT=0` x86_64 镜像已恢复。本批未跑 `SERVER_UT`。

---

## 2026-12-24 — deferred drain snapshot tail

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=54 fail=0`** | **`pass=54 fail=0`** |
| `SERVER_UT=1` | 未跑 | 未跑 |
| CMDLINE | `sh /disk/tests/run_all.sh` | 同左 |
| Disks | `vd0` `disk.img` 262144 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**core**: outermost leave 只保留一条 per-CPU pending 链。drain 开始时记下尾节点，只交付这一批。失败节点挪到当前队尾，落到快照之后；开中断窗口里新 pend 的节点也落到快照之后。两者都等下一次 leave。去掉 `work` / `later` / `irq_pending_move_all`。默认 `SERVER_UT=0` x86_64 镜像已恢复。本批未跑 `SERVER_UT`。

---

## 2026-12-23 — owner-CPU dest bind

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=54 fail=0`** | **`pass=54 fail=0`** |
| `SERVER_UT=1` | **`ALL PASS`** `pass=118 fail=0 skip=0` | 同左 |
| CMDLINE | `sh /disk/tests/run_all.sh` | 同左 |
| Disks | `vd0` `disk.img` 262144 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**core**: claimed IRQ 的 dest 只由 owner CPU 读写。同核 bind 关本核中断；异核走现有软 IPI（填 owner 槽、门铃、等 done）。默认 `SERVER_UT=0` x86_64 镜像已恢复后再跑 `run_all` 仍 `pass=54 fail=0`。

---

## 2026-12-23 — deferred deliver returns pending

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=54 fail=0`** | **`pass=54 fail=0`** |
| `SERVER_UT=1` | **`ALL PASS`** `pass=118 fail=0 skip=0` | 同左 |
| CMDLINE | `sh /disk/tests/run_all.sh` | 同左 |
| Disks | `vd0` `disk.img` 262144 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**core**: `struct irq_deferred` 只留 `deliver`。它返回这次补送之后是否仍欠工作；drain 据此 unlink 或留下。去掉 notify 的 per-CPU keep 旁路和单独的 `have` 钩子。默认 `SERVER_UT=0` x86_64 镜像已恢复后再跑 `run_all` 仍 `pass=54 fail=0`。

---

## 2026-12-23 — unbound ack-only and per-node irq-off send

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=54 fail=0`** | **`pass=54 fail=0`** |
| `SERVER_UT=1` | **`ALL PASS`** `pass=118 fail=0 skip=0` | 同左 |
| CMDLINE | `sh /disk/tests/run_all.sh` | 同左 |
| Disks | `vd0` `disk.img` 262144 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**core**: 未 bind 的设备 IRQ 只 ack，不入 pending 链、不发消息。同一条已 bind 线靠 pending 链成员合并。每个节点的 take / deliver/send / unlink-or-keep 关本 CPU 中断，只在节点之间开中断。`irq_notify_bind` 只存 dest，不补送未 bind 期间丢掉的 IRQ。去掉 `notify_pending` 与 `notify_sending`。默认 `SERVER_UT=0` x86_64 镜像已恢复后再跑 `run_all` 仍 `pass=54 fail=0`。

---

## 2026-12-23 — per-node irq-off deferred drain

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=54 fail=0`** | **`pass=54 fail=0`** |
| `SERVER_UT=1` | **`ALL PASS`** `pass=118 fail=0 skip=0` | 同左 |
| CMDLINE | `sh /disk/tests/run_all.sh` | 同左 |
| Disks | `vd0` `disk.img` 262144 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**core**: 最外层 leave 只在挪 pending 链时关本 CPU 中断；每个节点的 `deliver` 开中断做。失败或未绑定的条目本轮不重试，等下一次 leave。deliver 期间新挂上的节点在本次 leave 返回前再给一次机会。timer 节点上的 deferred one-shot 仍整批关中断。默认 `SERVER_UT=0` x86_64 镜像已恢复后再跑 `run_all` 仍 `pass=54 fail=0`。

---

## 2026-12-23 — pending IRQ list and irq-off deferred drain

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=54 fail=0`** | **`pass=54 fail=0`** |
| `SERVER_UT=1` | **`ALL PASS`** `pass=118 fail=0 skip=0` | 同左 |
| CMDLINE | `sh /disk/tests/run_all.sh` | 同左 |
| Disks | `vd0` `disk.img` 262144 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**core**: 推迟时把 IRQ 挂上 per-CPU pending 链。最外层 leave 关本 CPU 中断后只排这条链，不再扫已注册钩子，也不再 round 重试。失败或未绑定的条目留在链上，等下一次 leave。`GLOBAL_IRQ_COMMON` 把设备 ack 收成 `struct irq_ack`。`notify_pending` 仍给 bind / 合并用。默认 `SERVER_UT=0` x86_64 镜像已恢复后再跑 `run_all` 仍 `pass=54 fail=0`。

---

## 2026-12-23 — unified per-CPU deferred IRQ list

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=54 fail=0`** | **`pass=54 fail=0`** |
| `SERVER_UT=1` | **`ALL PASS`** `pass=118 fail=0 skip=0` | 同左 |
| CMDLINE | `sh /disk/tests/run_all.sh` | 同左 |
| Disks | `vd0` `disk.img` 262144 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**core**: `struct irq_deferred` 带 `link`。安装钩子时挂到该 CPU 的 `irq_deferred_list`，清除时摘链。最外层 leave 只走这条已注册链表；timer local 与 claimed global 共用。defer 只置 pending，ISR 不改链表。`timer_notify_defer` 仍是 timer 事件表。默认 `SERVER_UT=0` x86_64 镜像已恢复后再跑 `run_all` 仍 `pass=54 fail=0`。

---

## 2026-12-22 — extract shared `irq_deferred` hooks

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=54 fail=0`** | **`pass=54 fail=0`** |
| `SERVER_UT=1` | **`ALL PASS`** `pass=118 fail=0 skip=0` | 同左 |
| CMDLINE | `sh /disk/tests/run_all.sh` | 同左 |
| Disks | `vd0` `disk.img` 262144 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**core**: local 与 claimed global IRQ 共用 `struct irq_deferred`。`irq_register_deferred` 直接收这份结构。leave 路径用 `irq_deferred_run` 跑钩子。默认 `SERVER_UT=0` x86_64 镜像已恢复后再跑 `run_all` 仍 `pass=54 fail=0`。

---

## 2026-12-22 — embed `irq_notify_bind` on claimed global IRQ

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=54 fail=0`** | **`pass=54 fail=0`** |
| `SERVER_UT=1` | **`ALL PASS`** `pass=118 fail=0 skip=0` | 同左 |
| CMDLINE | `sh /disk/tests/run_all.sh` | 同左 |
| Disks | `vd0` `disk.img` 262144 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**core**: `struct irq_notify_bind` 下到 `irq_space_common.h`，claimed global 条目用同一份 payload。timer 仍走 `local_irq`。默认 `SERVER_UT=0` x86_64 镜像已恢复后再跑 `run_all` 仍 `pass=54 fail=0`。

---

## 2026-12-22 — fold `irq_deferred_deliver` into outermost leave

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=54 fail=0`** | **`pass=54 fail=0`** |
| `SERVER_UT=1` | **`ALL PASS`** `pass=118 fail=0 skip=0` | 同左 |
| CMDLINE | `sh /disk/tests/run_all.sh` | 同左 |
| Disks | `vd0` `disk.img` 262144 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**core**: 收回只有 `irq_reentry_leave` 一个调用者的 `irq_deferred_deliver`。最外层 leave 直接做 delivering 标志与有界 round，再调 `irq_deliver_deferred`。默认 `SERVER_UT=0` x86_64 镜像已恢复后再跑 `run_all` 仍 `pass=54 fail=0`。

---

## 2026-12-22 — simplify IRQ deferred walk

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=54 fail=0`** | **`pass=54 fail=0`** |
| `SERVER_UT=1` | **`ALL PASS`** `pass=118 fail=0 skip=0` | 同左 |
| CMDLINE | `sh /disk/tests/run_all.sh` | 同左 |
| Disks | `vd0` `disk.img` 262144 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**core**: 去掉 `irq_deferred_scan`、hook 包装函数和 `for_each` 回调。`irq_deliver_deferred` 直接扫本 CPU local 槽，claimed global 线由 `irq_notify_deliver_claimed` 扫，返回是否仍有 pending。`time.c` 把 `timer_deliver_deferred` 挪回其调用的 helper 之后，避免未声明引用。默认 `SERVER_UT=0` x86_64 镜像已恢复后再跑 `run_all` 仍 `pass=54 fail=0`。

---

## 2026-12-22 — IRQ deferred hooks on local and claimed global entries

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=54 fail=0`** | **`pass=54 fail=0`** |
| `SERVER_UT=1` | **`ALL PASS`** `pass=118 fail=0 skip=0` | 同左 |
| CMDLINE | `sh /disk/tests/run_all.sh` | 同左 |
| Disks | `vd0` `disk.img` 262144 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**core**: `local_irq` 与 claimed global IRQ 共用 `have_deferred` / `deliver_deferred` / `deferred_ctx`。timer 注册到本 CPU 的 local timer IRQ；device notify 在 attach 时装上同一组钩子。`irq_deferred_deliver` 只走这些钩子，不再特化 timer / notify 名字。device `ack` 仍在 ISR 发送前；controller EOI 仍在 `trap_handler`。默认 `SERVER_UT=0` x86_64 镜像已恢复后再跑 `run_all` 仍 `pass=54 fail=0`。

---

## 2026-12-22 — fold `timer_event_send_owned` / `irq_notify_send_owned`

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=54 fail=0`** | **`pass=54 fail=0`** |
| `SERVER_UT=1` | **`ALL PASS`** `pass=118 fail=0 skip=0` | 同左 |
| CMDLINE | `sh /disk/tests/run_all.sh` | 同左 |
| Disks | `vd0` `disk.img` 262144 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**core**: `irq_notify_bind` 改为携带 `ipc_dest`。收回只有一个调用者的 `timer_event_send_owned` 与 `irq_notify_send_owned`，组 kmsg 与 `ipc_system_send` 回到 `timer_event_deliver_kmsg` / `irq_notify_send`。默认 `SERVER_UT=0` x86_64 镜像已恢复后再跑 `run_all` 仍 `pass=54 fail=0`。

---

## 2026-12-22 — `ipc_dest` + `ipc_system_send`

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=54 fail=0`** | **`pass=54 fail=0`** |
| `SERVER_UT=1` | **`ALL PASS`** `pass=118 fail=0 skip=0` | 同左 |
| CMDLINE | `sh /disk/tests/run_all.sh` | 同左 |
| Disks | `vd0` `disk.img` 262144 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**core/compat**: 去掉 `ipc_notify_*`。对端收成 `ipc_dest`，系统发送收成 `ipc_system_send`，声明在 `ipc.h`（不包含 `thread.h`）。timer / IRQ 各自构造 kmsg 再发送。IRQ 项内嵌 `notify_dest`。默认 `SERVER_UT=0` x86_64 镜像已恢复后再跑 `run_all` 仍 `pass=54 fail=0`。

---

## 2026-12-22 — Shared `ipc_notify_target` (thread/port, no union/kind)

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=54 fail=0`** | **`pass=54 fail=0`** |
| `SERVER_UT=1` | **`ALL PASS`** `pass=118 fail=0 skip=0` | 同左 |
| CMDLINE | `sh /disk/tests/run_all.sh` | 同左 |
| Disks | `vd0` `disk.img` 262144 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**core/compat**: timer 与 IRQ notify 共用 `ipc_notify_target`（`thread` / `port` 两个成员；恰好其一有效）和 `ipc_notify_send_q`。`port_put` 为 NULL 时走 `free_message_port_ref`。默认 `SERVER_UT=0` x86_64 镜像已恢复后再跑 `run_all` 仍 `pass=54 fail=0`。

---

## 2026-12-22 — IRQ reentry / deferred-deliver rename

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=54 fail=0`** | **`pass=54 fail=0`** |
| `SERVER_UT=1` | **`ALL PASS`** `pass=118 fail=0 skip=0` | 同左 |
| CMDLINE | `sh /disk/tests/run_all.sh` | 同左 |
| Disks | `vd0` `disk.img` 262144 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**core/docs**: 门改名为 `irq_reentry_*`，补发改名为 `irq_deferred_deliver` / `irq_notify_deliver_pending` / `timer_deliver_deferred`。pending 字段名未改。默认 `SERVER_UT=0` x86_64 镜像已恢复后再跑 `run_all` 仍 `pass=54 fail=0`。

---

## 2026-12-21 — IRQ notify + MM gate review fixes

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=54 fail=0`** | **`pass=54 fail=0`** |
| `SERVER_UT=1` | **`ALL PASS`** `pass=118 fail=0 skip=0` | 同左 |
| CMDLINE | `sh /disk/tests/run_all.sh` | 同左 |
| Disks | `vd0` `disk.img` 262144 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**core/compat**: drain 改为有界重试；timer defer 成员改为走 defer 链表；one-shot 回树失败则回到 defer 列表；drain 在 pop 到 deliver 之间关中断。`irq_mm_leave` 下溢钳到 0。virtio-blk IRQ claim 失败则 bind 失败，失败路径释放已 claim 的 IRQ。默认 `SERVER_UT=0` x86_64 镜像已恢复后再跑 `run_all` 仍 `pass=54 fail=0`。

---

## 2026-12-21 — IRQ notify + per-CPU MM gate

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=54 fail=0`** | **`pass=54 fail=0`**（含修复 bind 后连续 4 次 + 恢复默认镜像后再 1 次） |
| `SERVER_UT=1` | **`ALL PASS`** `pass=118 fail=0 skip=0` | 同左 |
| CMDLINE | `sh /disk/tests/run_all.sh` | 同左 |
| Disks | `vd0` `disk.img` 262144 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**core**: 设备 IRQ 改为 core notify；本 CPU MM 嵌套计数非 0 时 ISR 只 ack 并记 pending，最外层 leave 再分配/投递。timer one-shot 走同一道门。实施中 `irq_notify_bind` 曾要求 binder 必须在 IRQ 亲和 CPU 上，blk data 线程不在该 CPU 时 bind 失败、`/disk` 未挂上；改为按 owner CPU 查找。默认 `SERVER_UT=0` aarch64 镜像已恢复后再跑 `run_all` 仍 `pass=54 fail=0`。

---

## 2026-12-21 — S2b 盘 page cache 写回

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=54 fail=0`** | **`pass=54 fail=0`** |
| `SERVER_UT=1` | **`ALL PASS`** `pass=118 fail=0 skip=0` | 同左 |
| CMDLINE | `sh /disk/tests/run_all.sh` | 同左 |
| Disks | `vd0` `disk.img` 262144 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**compat**: 盘 WRITE 进 VFS 脏页；写回在 VFS 数据线程上 nest FAT WRITE/FLUSH。`/disk/tests/fsync` 两架构均 `[PASS]`：close 后、fsync 前 reopen 读到新字节，fsync 后再 reopen 仍一致。该测例失败时退出码非 0。`SERVER_UT` 含 `vfs::FSYNC_bad` 与 `vfs::FSYNC`。默认 `SERVER_UT=0` x86_64 镜像已恢复（`build/.server_ut_0`），恢复后再跑 `run_all` 仍 `pass=54 fail=0`，boot `/disk2/whoami ok`。

实施中修过两处：CREATE 之后的 LOOKUP 曾清掉 mount 相对路径，FAT 对 `/disk/...` 返回 ENOENT，OPEN 映射成 EIO；缓存写成功后 helper 已释放 job，调用方再读 `need_commit` 触发内核缺页。

---

## 2026-12-20 — S1c 动态 `NO_INTERRUPT`

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=53 fail=0`** | **`pass=53 fail=0`** |
| `SERVER_UT=1` | **`ALL PASS`** `pass=116 fail=0 skip=0` | 同左 |
| CMDLINE | `sh /disk/tests/run_all.sh`（默认镜像，测例未链入） | 同左 |
| Disks | `vd0` `disk.img` 262144 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**compat**: blk 数据线程独占写 virtio `avail->flags`；收割走 mask → drain → unmask → 复查 `used->idx`。ISR 仍只 ack + 合并投 `IRQ_DONE`。`READ4K_unsuppress` / `INFLIGHT2_unsuppress` 在 I/O 结束后看到 `NO_INTERRUPT` 已清。IRQ 条数未作 pass/fail。默认 `SERVER_UT=0` x86_64 镜像已恢复（`servers_ut_blkdev_run` size 7）。boot `/disk2/whoami ok`。S1c 后第一次 x86 `run_all` 曾在 `getpid` 处内核 NULL（`0x8`）panic；随后 4 次 x86 `run_all`（含恢复默认镜像那次）与 aarch64 `run_all` 均 `pass=53 fail=0`，未再复现。

---

## 2026-12-20 — S1a/S1b/S3 审查修补

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=53 fail=0`** | **`pass=53 fail=0`** |
| `SERVER_UT=1` | **`ALL PASS`** `pass=114 fail=0 skip=0` | 同左 |
| CMDLINE | `sh /disk/tests/run_all.sh`（默认镜像，测例未链入） | 同左 |
| Disks | `vd0` `disk.img` 262144 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**compat**: used-pending 改为先读 `used->idx` 再 `rmb`；`n_waiting` 对 ISR 可见；FAT 一次排空 parked nest send；需求读在飞时不再对同一簇发预取。S1c 仍未做。默认 `SERVER_UT=0` x86_64 镜像已恢复。boot `/disk2/whoami ok`。

---

## 2026-12-20 — S1a 多扇区 / S1b 深度 K / S3 fat32 簇缓存

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=53 fail=0`** | **`pass=53 fail=0`** |
| `SERVER_UT=1` | **`ALL PASS`** `pass=114 fail=0 skip=0` | 同左 |
| CMDLINE | `sh /disk/tests/run_all.sh`（默认镜像，测例未链入） | 同左 |
| Disks | `vd0` `disk.img` 262144 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**compat**: blk 对齐段最多 8 扇区直达 DMA；深度 K=8，`INFLIGHT2_peak` 见到两笔在飞。非对齐读 `off+100` 长 2000。fat32 簇缓存第二次读 `/tests/manifest` 与第一次一致；`READ_fatut_bytes` 在 dirty 窗口不再被缓存填簇覆盖后 PASS。S1c 未做。墙钟对比未跑。默认 `SERVER_UT=0` x86_64 镜像已恢复。boot `/disk2/whoami ok`。

---

## 2026-12-20 — S2 页吸附 / FAT stop 不自锁 / MMIO prepare 回收

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=53 fail=0`** | **`pass=53 fail=0`** |
| `SERVER_UT=1` | **`ALL PASS`** `pass=103 fail=0 skip=0` | 同左 |
| CMDLINE | `sh /disk/tests/run_all.sh`（默认镜像，测例未链入） | 同左 |
| Disks | `vd0` `disk.img` 262144 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**compat**: READ 冷路径吸到页尾，命中/resume 均按 `min(n, remaining)` 写用户缓冲。`/disk2` umount 后可见 `stopped vd1`，随后 REMOUNT_DISK2 PASS。boot `/disk2/whoami ok`。

---

## 2026-12-19 — mount M3：按设备 blk/FAT、umount 停实例、双盘

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=53 fail=0`** | **`pass=53 fail=0`** |
| `SERVER_UT=1` | **`ALL PASS`** `pass=103 fail=0 skip=0` | 同左 |
| CMDLINE | `sh /disk/tests/run_all.sh`（默认镜像，测例未链入） | 同左 |
| Disks | `vd0` `disk.img` 131072 sectors；`vd1` `disk2.img` 32768 sectors | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**compat**: listen `blk_vdN_listen` / `fat_vdN_listen`。boot 挂 `/disk`←`vd0`、`/disk2`←`vd1`，kern-read `/disk2/whoami`。`SERVER_UT` OPEN `/disk2/whoami`；umount `/disk2` 停 `fat_vd1` 后再挂。aarch64 virtio-mmio 按 MMIO 地址降序绑定，对齐 QEMU 命令行 `vd0`/`vd1`。默认 `SERVER_UT=0` 已复跑 x86_64 `run_all` 53/53。

---

## 2026-12-19 — mount 模型 M1–M2 + 单盘 FAT 随 mount

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=53 fail=0`** | **`pass=53 fail=0`** |
| `SERVER_UT=1` | **`ALL PASS`** `pass=100 fail=0 skip=0` | 同左 |
| CMDLINE | `sh /disk/tests/run_all.sh`（默认镜像，测例未链入） | 同左 |
| Rootfs | cpio=busybox `/`；测例 ELF 在 FAT `disk.img` → `/disk/tests` | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**compat**: lookup 只走 mount 表。`VFS_KMSG_FMT_MOUNT` 带 `source`；无 source 的 vfat → `ENODEV`。boot 在 overlay 之后才 `vfs_fat32_ensure_started`。`test_mount`（`/dev/vda2` → `./mnt`）仍 PASS。`SERVER_UT` 把 `vfs_cli_ut_*` 当内核 client，OPEN 不再被身份检查挡掉。

---

## 2026-12-18 — FAT 可写 FSM + `/disk` gate 复跑

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=53 fail=0`** | **`pass=53 fail=0`** |
| `SERVER_UT=1` | **`ALL PASS`** `pass=93 fail=0 skip=6` | 同左 |
| CMDLINE | `sh /disk/tests/run_all.sh`（默认镜像，测例未链入） | 同左 |
| Rootfs | cpio=busybox `/`；测例 ELF 在 FAT `disk.img` → `/disk/tests` | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**compat**: FAT WRITE/TRUNC/FLUSH/CREATE/MKDIR/UNLINK 走可恢复 `fat32_step_t`；缺簇 nest READ、脏窗口 nest WRITE；成功步进先记 `step_done` 再刷盘。`/disk` 写路由到 vfat（`WRITE_SOURCE`）；page cache 仅 ramfs（`WRITE_SOURCE+WRITE_CACHE`）。`SERVER_UT=1` 覆盖 FAT 入站 opcode（含 CREATE/MKDIR/UNLINK）。默认 `SERVER_UT=0` 不链 `servers/*/tests`。`vfs::OPEN` 对 `/disk/tests/manifest` 仍 SKIP（既有 6 skip）。

---

## 2026-12-18 — FAT 步进 FSM + `/disk` gate 复跑

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=53 fail=0`** | **`pass=53 fail=0`** |
| `SERVER_UT=1` | **`ALL PASS`** `pass=74 fail=0 skip=6` | 同左 |
| CMDLINE | `sh /disk/tests/run_all.sh`（默认镜像，测例未链入） | 同左 |
| Rootfs | cpio=busybox `/`；测例 ELF 在 FAT `disk.img` → `/disk/tests` | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**compat**: FAT 解析改为 `fat32_step_t` 可恢复步进 + per-job 单簇窗口；BLK_DONE 后续跑游标，不再 restart。`SERVER_UT=1` 覆盖 FAT 入站 opcode（LOOKUP/READ/WRITE/TRUNC/FLUSH/READDIR/BLK_DONE）。默认 `SERVER_UT=0` 不链 `servers/*/tests`。

---

## 2026-12-16 — blk/fat/vfs → `ipc_fsm_*`（boot 合规 + `/disk` gate）

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=53 fail=0`**（单次干净） | 连续 **~17/20** 全过；偶发 hang（测间/exec）或 munmap KP |
| CMDLINE | `sh /disk/tests/run_all.sh` | 同左 |
| Rootfs | cpio=busybox `/`；**测例 ELF 在 FAT `disk.img` → `/disk/tests`** | 同左 |
| SMP | 4 | 4 |

**compat**: Server 迁入 `ipc_fsm_*`（协议 `BLKDEV_FSM` / `FAT32_FSM` / `VFS_FSM`）。Boot：FAT 禁 data 面 `vfs_backend_ipc_call` ping；轮询 `vfs_blkdev_serving`；`/disk` 由 boot 线程 `VFS_MOUNT`。`ipc_rpc_reply_to_caller` 统一 nest/具名回复。

**Residual（aarch64）**: 少数跑次在测例之间挂死（getdents PASS 后未进下一测）或 `munmap` 内核页错（FAR 像用户 VA 进 `ref_get`）。未关；继续盯 unreachable IPC / MM。

---

## 2026-12-16 — `/disk` run_all intermittent closed (virtio poll + nest cookie)

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` ×15 continuous | **15/15** `pass=53 fail=0` | **15/15** `pass=53 fail=0` |
| Singles ×5 (`getpid,brk,mmap,dup2,execve,clone,close,test_futex_basic`) | **40/40** | **40/40** |
| CMDLINE | `sh /disk/tests/run_all.sh` | 同左 |
| SMP | 4 | 4 |

**Root cause**: virtio-blk irq `wait_buf` could wedge the blk leaf on missed wake → FAT nest→blk LOOKUP/READ never resumed (unreachable IPC). Also hardened nest cookie SMP uniqueness + peer-table fail-closed.

**Fix**: bounded `wait_buf`; virtio-blk keeps **poll completion** (`irq_mode` off); nest cookie `atomic64_fetch_inc`; no peer-slot steal; nest reply transfer bounded + orphan peer clear. Pattern Log 2026-12-16.

---

## 2026-12-15 — Disk D0–D3：FAT nest→blk + `/disk` `run_all`

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Busybox `run_all` | **`pass=53 fail=0`**（~8s） | **`pass=53 fail=0`** |
| CMDLINE | `sh /disk/tests/run_all.sh`（默认） | 同左 |
| Rootfs | cpio = busybox `/`；测例在 **FAT `disk.img` → `/disk/tests`** | 同左 |
| SMP | 4 | 4 |
| Shutdown | clean `KERNEL: System halted.` | 同左 |

**compat 变更（本 gate）**: FAT nest→blk；per-job 多槽窗口。**Page cache（2026-12-15 续）**: ensure 仅 KVA；FAT 经 private `fill_owned` + `try_publish`；coop `try_read` hit-only。**Boot（同日续）**: FAT 镜像用 direct virtio，`vfs_fat32_boot_io_done` 后再让 blk 进 coop；`boot_ready` 前对 blk 做 sector ping。见 Pattern Log 2026-12-15。

**注**: 先前 x86「卡在 futex」是并发 qemu / `LOG=true` 污染；干净单实例全过。  
**再测（同日夜）**: aarch64 单测例 ×5 = **30/30**；`run_all` 连续重跑仍偶发（约 4/10）。**已由 2026-12-16 节关闭。**

---

## 2026-07-09 — Phase 4 FS bootstrap + page_slice 统一加载

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Harness | **52/52 PASS**, Failed 0/52 | **52/52 PASS**, Failed 0/52 |
| Shutdown | clean `KERNEL: System halted.` | clean |
| SMP | 4 CPUs | 4 CPUs |
| VFS | `cpio 59 entries, ramfs 0 entries` | same |
| initramfs harness | `LINUX USER TEST SUITE START (initramfs)` Total 52 | same |
| ELF load | `start gen task from elf slice …` per test | same |

**compat 变更（本 gate）**: initramfs cpio 链进镜像；`vfs_kern_read_file_slice` 统一 middle-layer 读；manifest/ELF page_slice；execve `linux_exec_load_elf_slice`；删除 contiguous `vfs_kern_read_file`。详见 [`FILE_LOADING.md`](FILE_LOADING.md)。

### FS stdout 矩阵（harness PASS ≠ 全绿）

| 测例 | 主题 | x86_64 stdout | aarch64 stdout |
|------|------|---------------|----------------|
| #21 | open | PASS | PASS |
| #28 | read | PASS | PASS |
| #5 | close | PASS | PASS |
| #11 | fstat | PASS | PASS |
| #12 | getcwd | PASS (stub `/`) | PASS |
| #17 | mkdir | PASS | PASS |
| #48 | unlink | PASS | PASS |
| #8 | execve → test_echo | PASS | PASS |
| #32/#33 | test_execve* | PASS (harness) | PASS |
| #51 | write | PASS | PASS |
| #3 | chdir | **FAIL** ENOSYS | **FAIL** |
| #13 | getdents | **FAIL** | **FAIL** |
| #22 | openat | **FAIL** | **FAIL** |
| #6/#7 | dup/dup2 | **FAIL** ENOSYS | **FAIL** |
| #27 | pipe | **FAIL** ENOSYS | **FAIL** |
| #19/#46 | mount/umount | **FAIL** ENOSYS | **FAIL** (deferred) |

**结论**: Phase 4 **bootstrap 达成**（cpio open/read/fstat、ramfs mkdir/unlink、initramfs execve、page_slice harness）。  
**下一目标**: 目录语义 — [`DIRECTORY_PHASE.md`](DIRECTORY_PHASE.md)（chdir、cwd、openat dirfd、getdents64；**不需**新建 Linux inode 层）。

### 下一步验证

- [x] initramfs 52/52 harness — x86_64 + aarch64 ✅
- [x] #21/#28 open+read stdout PASS ✅
- [x] #8 execve VFS path stdout PASS ✅
- [ ] #3/#13/#22 chdir/getdents/openat stdout PASS（Step 7）
- [ ] append 双架构 post-directory run

---

## 2026-06-13 — Phase 2E + 3.5 time + core DAIF/sleep gate

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Harness | **52/52 PASS**, Failed 0/52 | **52/52 PASS**, Failed 0/52 |
| Shutdown | clean `KERNEL: System halted.` | clean |
| SMP | 4 CPUs | 4 CPUs |
| VFS server | `vfs_server_port` registered | same |
| #16 gettimeofday | `[PASS]` | `[PASS]` |
| #17 sleep/nanosleep | `sleep success` | `sleep success` |
| #19 uname / #20 times | PASS | PASS |
| #21 sigaltstack | PASS | PASS |
| #52 execve | `execve success!` | `execve success!` |
| #50/#51 open/openat | stdout `[FAIL]` (ENOSYS, expected) | same |

**core 变更（本 gate 前/中，maintainer review）**: aarch64 DAIF L1/L2（syscall inherit I、`switch_to` restore outgoing DAIF）；x86 timer 细节。FS 前无新增 core 阻塞项。

### #49 stdout regression（harness PASS ≠ stdout PASS）

2026-05-19 gate 要求 #49 三个子测例 stdout 全 PASS；本 run **回退**：

| 子测例 | x86_64 | aarch64 | 典型失败 |
|--------|--------|---------|----------|
| `test_fork_wait_basic` | PASS | **FAIL** | `wait4 returned PID=-1`（`-ECHILD` via libc） |
| `test_wnohang` | **FAIL** | **FAIL** | 第二次阻塞 `wait4(pid)` → `FAIL: wait4 failed` |
| `test_multiple_children` | **FAIL** | **FAIL** | `unexpected exit_code 0/42 from pid 67/66`（未 reap 的上一子进程 zombie） |

**根因（compat）**: 子进程 `sys_exit` 向父进程 `queue SIGCHLD`；`wait4_block_on_port` 把默认 `SIGCHLD` 当作可投递信号 → `WAIT_INTERRUPT` / `-EINTR`，阻塞 wait 未 reap。遗留 zombie 被 `wait4(-1)` 先收走。

**修复**: `linux_signal_wait4_should_return_eintr()` — `SIGCHLD` + `SIG_DFL`/`SIG_IGN` 不中断 wait4；`WAIT_INTERRUPT` 路径先尝试 reap 再决定是否 EINTR。

**x86_64 + aarch64 修复后验证** (post-fix run logs): #49 stdout **3/3 PASS** — reaped 10/20/30 from PID 68/69/70；harness 52/52 both arches。

### FS stdout backlog（Phase 4 目标）

与 2026-05-19 类似，约 14 个 FS 相关测例 stdout `[FAIL]`（pipe/dup/read/close/…），harness 仍 PASS。`sys_openat` 等返回 `-ENOSYS` 直至 initramfs + vfs_server 实现。

### 下一步验证

- [x] #49 三子测例 stdout 3/3 PASS — **x86_64 + aarch64 post-fix** ✅
- [ ] Phase 4 首个里程碑：`open`/`read`/`close` 让 #50 真正 `[PASS]`

---

## Run command (both arches)

```bash
make ARCH=x86_64 config && make ARCH=x86_64 user && make ARCH=x86_64 build
make ARCH=x86_64 run | tee x86_64_run.log

make ARCH=aarch64 config && make ARCH=aarch64 user && make ARCH=aarch64 build
make ARCH=aarch64 run | tee aarch64_run.log
```

Quick diff (replace script path as needed):

```bash
python3 scripts/compare_run_logs.py x86_64_run.log aarch64_run.log   # if present
# Or grep harness + key tests manually (see checklist below).
```

---

## 2026-05-19 — Phase 1/2 proc + signal + wait parity gate

### Global metrics

| Metric | x86_64 | aarch64 |
|--------|--------|---------|
| Harness | **52/52 PASS**, Failed 0/52 | **52/52 PASS**, Failed 0/52 |
| `NULL pointer` | 0 | 0 |
| `Unhandled page fault` | 0 | 0 |
| `[SIGNAL] deliver` / invalid handler | 0 | 0 |
| `[PROC] wait4` errors | 0 | 0 |
| `unimplemented id=124` (wrong sched_yield on x86) | 0 | 0 |
| stdout `[FAIL]` / Assert Fatal tests | 20 (same set) | 20 (same set) |

The 20 stdout failures are **shared backlog** (sleep, munmap, VFS/IO syscalls), not arch regressions.

### Key integrated tests (stdout parity)

| # | Test | x86_64 | aarch64 | Notes |
|---|------|--------|---------|-------|
| 07 | test_wait | PASS | PASS | `wait child success.` |
| 08 | signal delivery | PASS | PASS | handler + kill |
| 39 | test_clone | PASS | PASS | `Child says successfully!` |
| 41 | test_waitpid | PASS | PASS | no post-wait fault |
| 44 | SIG_DFL / SIG_IGN | PASS | PASS | Test 1–4 incl. `PASS: SIG_IGN still works` |
| 49 | test_fork_wait | PASS | PASS | 3 subtests + Summary; see below |

### #49 `test_fork_wait` structure (must match)

Both arches:

```
*** test_fork_wait_basic PASSED ***
*** test_wnohang PASSED ***
*** test_multiple_children PASSED ***
=== Test Summary ===
Total tests: 3
Passed: 3
Failed: 0
[TEST 49/52] PASS          ← MUST appear after Summary, not mid-test
```

**Reaped exit codes (multiple children)** — both:

```
Parent: Reaped PID=68, exit_code=10
Parent: Reaped PID=69, exit_code=20
Parent: Reaped PID=70, exit_code=30
```

WNOHANG subtest: both use `WNOHANG returned 0` → blocking wait → `Child exited normally`.

---

## Fixes validated in this gate

### Kernel / linux_layer

| Issue | Fix | Files |
|-------|-----|-------|
| aarch64 `rt_sigreturn` incomplete restore | Full EL0 trap frame save/restore | `linux_layer/signal/arch/signal_context_*.c`, `signal_restore_arch_*.h` |
| Signal arch `#ifdef` in deliver | Split to `linux_layer/signal/arch/` | `signal_deliver.c`, `signal_restore.c` |
| SIG_IGN stale pending + spurious warn | `linux_signal_flush_pending()`; special-handler helpers | `signal_queue.c`, `sys_rt_sigaction.c`, `signal_deliver.c` |
| Fork child inherits `test_cookie` → runner early PASS | `linux_thread_append_copy` clears cookie | `linux_elf_init.c` |
| aarch64 clone child user SP | `arch_set_thread_user_sp` on clone stack | `sys_clone.c` (earlier gate) |

### User payload

| Issue | Fix | File |
|-------|-----|------|
| `rt_sigaction` static `sigaction` corrupted after handler | Stack-local act + `memset` | `test_sig_dfl.c` |
| Fork loop shared stack `i` (all children exit 10) | `SPAWN_ONE_CHILD(0/1/2)` literals + `multiple_child_entry(idx)` | `test_fork_wait.c` |
| SMP printf garble in #49 | `write()` one-line helpers (no `snprintf` — minimal link) | `test_fork_wait.c` |
| x86 wrong yield syscall (124=getsid) | `SYS_sched_yield` (24 on x86) | `test_fork_wait.c` |

### core/ (maintainer-approved, earlier in arc)

- aarch64 `arch_syscall_get_user_return` reads **SP_EL0** via `mrs`, not stale `tf->SP`.

---

## Regression checklist (run after proc/signal/fork changes)

1. **Harness**: `Passed: 52/52`, `Failed: 0/52` on **both** arches.
2. **Kernel noise**: no NULL PF, no `[SIGNAL] deliver: invalid user handler`, no `[PROC] wait4` errors.
3. **#44**: `PASS: SIG_IGN still works` present; no `rt_sigaction(SIG_IGN) returned error`.
4. **#49 ordering**: `[TEST 49/52] PASS` **after** `=== Test Summary ===`.
5. **#49 exit codes**: reaped 10, 20, 30 (not three×10).
6. **Fork review**: `thread.append_hooks.copy` must clear boot-wait-only fields (`boot_wait_cookie`, `clear_tid`) unless explicitly Path-B `/init`.

---

## Known acceptable differences

- **WNOHANG branch timing**: may take “child still running” vs “already exited” path depending on scheduling; both valid if subtest PASS.
- **SMP stdout ordering**: child “Running” lines may appear out of PID order on aarch64; lines must not be garbled after `my_write` fix.
- **Harness vs stdout**: 20 tests print `[FAIL]` while harness still PASS — documented backlog, not arch skew.

---

## Next verification targets (not in this gate)

- **#49 wait4 SIGCHLD/EINTR** — stdout parity（见 §2026-06-13）
- Phase 4 VFS (#10–#51 stdout FAIL set)
- Phase 3 execve 3b–3d (env/auxv, FS ELF)
- Path B signal delivery on fork bootstrap frame ([`SIGNAL_IMPLEMENTATION_STATUS.md`](SIGNAL_IMPLEMENTATION_STATUS.md))

---

## Related docs

- Roadmap: [`SYSCALLS.md`](SYSCALLS.md)
- Signal detail: [`SIGNAL_IMPLEMENTATION_STATUS.md`](SIGNAL_IMPLEMENTATION_STATUS.md)
- wait4 detail: [`archive/WAIT4_IMPLEMENTATION_STATUS.md`](archive/WAIT4_IMPLEMENTATION_STATUS.md)
- test_cookie / fork: [`BUGFIX_FORK_SYSCALL_STALE_USER_CONTEXT.md`](BUGFIX_FORK_SYSCALL_STALE_USER_CONTEXT.md) §B
- Decisions: [`../ai/DECISIONS.md`](../ai/DECISIONS.md)

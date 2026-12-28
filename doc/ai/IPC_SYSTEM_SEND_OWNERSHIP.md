# `ipc_system_*` 所有权：用错误码分开 stage 前后

Status: implemented · 2026-12-27 · 维护者选定方案 C（拆错误码）
Scope: `ipc_system_try_deliver` / `ipc_system_deliver_to` / `ipc_system_send`。
Canonical code: `core/kernel/ipc/ipc.c`、`core/include/rendezvos/ipc/ipc.h`、`core/include/rendezvos/error.h`。

`ipc_try_send_msg` / `ipc_transfer_message` / `send_msg` 的错误码没有改。

---

## 1. 分界

| 阶段 | 错误码 | 消息归谁 |
|------|--------|----------|
| pre-stage | `-E_IN_PARAM` / `-E_REND_RC_UNEQUAL` / `-E_REND_IPC_BUSY` | 仍归调用方 |
| SUCCESS | `REND_SUCCESS` | core 已消费 |
| post-stage 失败 | `-E_REND_AGAIN` 以及 `PORT_CLOSED` / `NO_MEM` / `NO_MSG` 等 | core 已清槽并 `ref_put` |

`-E_REND_IPC_BUSY` 只表示 stage 之前的两种情况：没有 sender persona，或 `send_pending_msg` 槽忙。

`-E_REND_AGAIN` 在 `ipc_system_*` 上只表示 stage 之后：

- `try_deliver`：port 上没有 waiter
- `deliver_to`：receiver 正在 exit

调用方看到这三枚 pre-stage 码才 put。`AGAIN` 时不要 put，也不要重试同一条已经释放的指针。

---

## 2. 调用方怎么跟

- `port.c` 注入 `PORT_CLOSED`：只在 pre-stage 三枚码时 put。
- `ipc_rpc_deliver_owned`：spare ref 同样只在 pre-stage 三枚码时 put。`deliver_to` 的 post-stage `AGAIN` 仍映射成 `-E_RENDEZVOS`。
- 唤醒 / exit notify / timer / irq notify：pre-stage 失败自己 put。需要重试时，`IPC_BUSY` 与 post-stage `AGAIN` 都表示这次没投出去；`IPC_BUSY` 之后消息还在，但这些路径本来就是每次重新造消息。
- FSM nest 发送：`deliver_owned` 的 `IPC_BUSY` 在 nest 边界仍报成 `AGAIN`，上层 park 逻辑不用改。控制线程直接调 `deliver_owned`，所以它重试 `IPC_BUSY`。

---

## 3. 没有改的

`send_msg` / `ipc_try_send_msg` 的 `AGAIN` 仍是「没会合上，消息还在发送方队列」。那是另一条 API，不要和 `ipc_system_*` 的 `AGAIN` 混读。

# WORLD — 真实 WorldRoot 生命周期绑定

本模块复用已固定的 Eternity 9388749c5ceade45b2bf53ed12ec21dd8ad56579 的 WorldRoot、SessionOwner、LoginServer、WorldServer 与 DB drain coordinator，仅在授权 reference-link 构建中使用。不复制上游实现或改变原版行为；尚无真实依赖组装入口调用。上游许可待核实。

## 启动

先构造真实 SessionOwner、全部 phase/service provider、compose_scheduled_root。调用 start_live_endpoint 时必须在同一 world strand，提供独立 socket executor、同一 registry、仅一个 offline loopback realm、实际 roster/command/selection pools。检查实际 owner 后 root.start()，成功才 bind_live_transport 并将真实 transport 写入外部持有的 shared_ptr，再 start()。不公布在线 realm；上游 start 仅提交异步工作，不代表 socket/客户端就绪。启动异常保留 root 和已构造 transport；如果 root.start 或 transport 构造失败，仍需调用者处理真实部分启动状态，不能用本模块伪造清理。

## 关闭

LiveWorldShutdown 保留已组装的 root、SessionOwner、真实 login/world transport、realm directory 与实际 DB tracker（必须来自同一 registry）。begin 把 realm 下线并停止新 roster/selection。由实际调用者在 world strand 定时 poll，保持 socket/world/DB 执行器存活：

1. 向真实 LoginServer / WorldServer 提交 stop；socket strand 回调通过原子收据传递。使用已有 TransportDrain 区分提交与真实完成，重试实际失败通知；WorldServer false 明确阻塞。
2. 等待真实外部、未跟踪的生产者与 transport 流量 fence。必须提供具体非阻塞检查器；不能传固定 true 来代替。
3. 调用上游 begin_shutdown_after_transport_closed，继续 poll_shutdown 使用同一 world clock，等待真实 DB 通知、session/admission/instance/lease 及 root shutdown 成功。异常保留所有权，非幂等开始调用不自动重试。
4. 实际 socket/worker/handler quiescence 后释放 transport；等待其他 root aliases 解除，world strand 释放 root。
5. 调用 owner.shutdown；上游检查 session、transfer、zone disconnect、runtime 和 gate leases。仍有资源则继续等待，成功后才释放 owner。

Phase::blocked 不是安全析构状态，必须保留依赖并明确处理失败。调用者须保证传入的 login 与 realm/network 是同一实际服务，并处理其他 owner 引用与外部依赖；本模块没有创建/关闭线程，不会把超时判为完成。没有自动运行或暴露完整世界。独立 WorldShutdownOrder 测试仅检查状态顺序和失败边界，授权 C++ 绑定进入 whole-archive link-check；尚未获授权执行该构建，也无真实 SQL / Game.exe。

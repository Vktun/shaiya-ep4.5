# 统一 WorldHost 组装阶段

prepare_world_host 将 WorldResources 接到真实 SessionOwner / WorldRoot：同一 WorldUsers、ActorLoadRules、Experience、GroundItemPool、角色选择 replica pools、原版 UID/creation rules、SQL roster/commands，安装 ZoneSelector、MovementBinding、transfer directory、retained quest zone disconnect 与实际 save preparation。ActorLoadOptions 强制实际共享 pool；死亡元数据由调用者提供原版 inherited allocation values，Actor 自己初始化 deadline。角色进入权限复用 configure_initial_admission；拒绝重复 runtime owner。MobPool、init、zone objects 和 schedule 共用真实目录及 RNG；Root 继续使用原版 phases。返回未启动 PreparedWorldHost，不自动开 socket 或发布 realm。SQL load_world_base 可能初始化本地缺失基准，不是只读检查。HostOwners 通过 alias 保留资源和 world users 到 SessionOwner 销毁；调用者必须遵守已有 LiveWorldShutdown 的释放顺序，不能在 shutdown 时保留额外 root/owner alias。

当前仍需要实际部署填充 WorldHostInputs（真实 social/guild/scene、mob AI/skill/retention、NPC、quest、日志、DB dispatcher、移动与复活、frame provider、原版 inherited metadata 与种子）。禁止使用空 callback 或 fake success。此工厂尚未连接 main 的 isolated roster probe，不声称完整启动或在线。未运行授权 C++ 构建、SQL 或客户端联调；前一资源启动独立 CI #99 已通过。仍阻塞于装备证据和 Actor triple damage ledger 写入桥。下一步优先提供实际启动 provider 及可验证的启动/停止流程，不能把 PreparedWorldHost 的存在视为游戏可玩。

## 启动与部分失败关闭

start_prepared_host 使用实际 PreparedWorldHost 的 SQL roster、commands、selection、network registry。先构造真实 loopback WorldServer，再 root.start，最后开始 accept。端口冲突发生于世界激活前；root.start false/throw 时仍保留真实 transport，realm 保持 offline。若 listener 从未构造成功，LiveWorldShutdown 可处理 world absent，仍需真实 login stop receipt。prepare_offline 仅用于 fresh root，不得提前调用 transport.start。

take_host_shutdown 在构造真实 shutdown owner 后交接并释放 host 与调用者的 root/session/transport aliases，避免这些引用阻碍 release。调用者保存返回对象再 begin/poll，保持 socket/world/DB executors 活跃。未实现独立 main、真实部署 providers 或 readiness 发布；授权编译和真实启动/停止失败测试尚未执行。

## 双端点统一启动与失败边界

start_prepared_endpoints 固定使用 PreparedWorldHost 的同一 network registry 与单一 offline RealmDirectory；登录只绑定本机端口，先保留实际 LoginServer，再通过 start_prepared_host 绑定 WorldServer、启动 root、提交 world accept，最后提交 login accept。调用者必须提供实际隔离认证/限流 backend；没有自动 realm online 或 readiness 假设。任一步失败保留已存在 listener，take_host_shutdown 允许从未构造的登录/世界端点为空；TransportDrain 独立测试覆盖 world-only、两端均未构造及真实失败通知，缺失端点不需要伪造 stop receipt；仍必须执行外部 producer、实际 root/DB、资源和 owner 的关闭门禁。部分 root.start 失败是否能够完全释放须实测，不能因无 listener 推断 root 清理完成。未执行授权构建及真实端口冲突/SQL/客户端测试。本次未新增 main，也未补齐实际部署服务提供者。

# WORLD-009 — 主地图与副本选择

ZoneSelector 直接使用已有 WorldRoot / MobPrimaryZones。主地图通过 lease(map_index(*map))，副本通过 WorldRoot::select_instance(map, user.access) 使用原版队伍、公会、排行、管理员权限和实例创建规则。不另造副本权限或地图配置。

在构造真实 SessionOwner 前创建同一 strand/maps 的 ZoneSelector，安装其 select() 到 VerticalWorldSessionAdmissionPorts.select_zone。RootInputs.selector 传同一 selector；compose_root 绑定 weak root 并在两个 admission 更新回调外包裹 SelectionScope。租约保留至整个同步更新返回（包括 waiting list 安装及 handoff 发布）；嵌套 pass 保留到最外层，异常也释放。Location 3 重查只接受已经安装的真实 zone，不重新创建私有实例。缺失地图、权限不符、关闭状态返回空，交由上游正常拒绝/断线；异常交给真实 failure provider 记录及恢复，不能吞掉底层部分创建故障。

原版动态 zone 的 enqueue_wait 由 compose_root 强制绑定到同一 root.thread_zones().enqueue_wait；拒绝外部队列回调。不添加第二套地图列表。外部 world owner 仍须提供访问状态、真实 AI、广播、祭坛、NProtect、SQL save、故障清理和 world frame update。此绑定不实例化完整 live world，也不能解决上游动态初始化部分失败的所有恢复问题。

## 测试

独立 Runtime CI 新增 SelectionScope 测试：pass 外拒绝、嵌套 pass、多个租约、异常清理和重复运行。该测试不包含真实地图实例。实际 ZoneSelector 加入授权 reference-link 构建；未授权编译、真实地图和客户端入图仍未执行。保持原版玩法与数值不变。

## 实例队列接线

make_zone_inputs 不再接受外部 enqueue_wait；返回尚未完成接线的 MobZoneServicesInputs。compose_root 在转移 pool 前校验 strand、地图所有者及 selector 尚未绑定，随后安装弱 root 路由并完成 root 绑定。动态实例创建后直接进入 WorldThreadZones 原有等待列表，原帧驱动负责 FIFO 提升；拒绝未绑定、错误 strand、外来地图、主地图或关闭中的 world。整个 admission pass 也持有实际 root 的强引用，避免途中销毁。新增 ep45-instance-wait-test，检查实际列表的等待/提升顺序、重复拒绝、关闭约束以及未绑定路由拒绝。此 fixture 不构造完整 WorldRoot。上游 ZoneRegistry 在 enqueue 前已经插入实例；若分配/入队异常，原版部分创建恢复仍需实际故障联调，不能据此宣称异常可安全恢复。授权链接尚未执行。

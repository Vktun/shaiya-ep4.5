# WORLD-010 / WORLD-012 — 玩家移动及断线资源绑定

新增 MovementBinding，复用固定上游 VerticalMoveSharedWorld、VerticalMoveRuntimeComposition、VerticalWorldSessionGameplay。它解决 SessionOwner 构造要求 gameplay 回调、移动组件又需要该 owner 的 registry 的初始化顺序：先 install 代理，构造同一 SessionOwner，再 bind 实际 registry/world users，接受连接之前必须成功。

## 原版移动

0501 由上游真实 dispatcher 处理：角色存活与移动限制、距离检查、原版速度表、位置修正、网格迁移、实体出现/消失、姿态及优先级广播。速度表、Duel/Guild/Shop、Party buffer、其它 opcode 处理与原版日志策略必须由真实所有者提供，不填固定成功或自定义速度。使用现有 movement queue/cadence，不再创建第二套队列。

## 退出

install 同时包装 runtime.disconnect 与独立 zone_completion。后者必须传给同一 owner.install_session_zone_services 或 install_retained_quest_zone_services；不能绕过。底层实际退出/保存/网络 fence 完成后，原版 movement decorator 关闭同一个队列，再执行后续完成回调。SynchronousRoute 只在上游 wrapper 同步选取下游函数时有效；实际保存仍可异步，不能用它代替 SQL/IO drain。缺少绑定或未消费路由会拒绝，不假定已保存。外部仍须安装真实 zone disconnect、ActorScene、priority flush、其它 gameplay、SQL preparation/save 和世界 frame 服务；未在 roster 模式开启移动。

## 验证

独立 Runtime CI 新增路由测试（嵌套、异常、漏消费、重复运行）；它不是实际移动/保存测试。movement_binding 加入已有授权参考链接静态库编译。真实参考工程授权及链接仍未完成，SQL、原版地图与客户端尚未联调，因此当前尚不能认定 0501 移动或断线保存已成功运行。

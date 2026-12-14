# WORLD-009 — Actor 场景绑定

新增 actor_scene_binding，使用真实 VerticalWorldSession、VerticalScene、WorldNativeSendPorts、共享发送缓冲区与原版网格/距离遍历。不更改属性、攻击公式或协议。

- make_actor_scene 验证 session、快照及 party character ID，确保场景和世界发送共享同一实际 packet pool，保留所有服务依赖，并使用上游动态 zone resolver 及 bind/unbind。场景不强持有 session；调用者必须在 session 的 party projection 销毁前 drain 所有 actor aliases。
- send_zone_cell_view 使用原版半径两个 cell 的 Z-major 裁剪遍历、ZoneUsers.broadcast_cell、实际 recipient lease 与共享 buffer；可供现有 zone_object_services 的 cell_send 使用。
- ActorScene nearby 采用原版 combat 60 单位 / priority 5，使用已有 user_priority_area 和队列，不等同移动 80/120 cadence，也不进行全图广播。
- 原版 effect database、party、damage、taunt、social 等仍须绑定真实服务。未提供则拒绝创建。对实际发送结果不作成功承诺。

## 组装方式

在现有 SessionOwner::Runtime::Ports.actor_scene provider 中调用 make_actor_scene；调用者必须在 world strand 持有真正的 session/zone，且提供共享 WorldNativeSendPorts/PartyMembershipSendWorld，以及现有 effect、combat、social 服务。传给 zone_object_services 的 cell_send 可调用 send_zone_cell_view。调用者需另外完成真实 priority flush、movement、zone entry、DB 保存和关闭生命周期。

本次新增源文件纳入 ep45-live-world，需确认参考工程使用许可后通过 reference-link 构建。尚未实例化真实 scene provider，未执行客户端入图或广播测试；原版地图、SQL 与 AI 等阻塞未解除。

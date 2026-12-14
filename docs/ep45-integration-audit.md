# EP45 — 世界运行时集成检查

本轮先修复已有代码，不新增尚未验证的战斗模块。

- 上游 PartyMembershipUser::send_socket 默认 -1，VerticalWorldSession 关闭时恢复 -1，但原版移动 runtime composition 在 configure_admission 后要求该值非 -1。此前 MovementBinding 未提供该投影。现在先执行实际配置回调，再验证 WorldChannel 的 connection_identity、弱 generation、active 与 send port，只有实际连接仍活跃才设置 0 为兼容的在线标志。0 不是实际 socket descriptor，不传给系统 socket API。真实 socket 关闭与排队写入依旧由 WorldChannel 和已有断线围栏管理；active 是快照，不保证后续发送成功。此处只适用于 reference 投影中的 -1 判定，不等价于真实连接握手成功。
- zone_entry_binding.hpp 直接包含 UserViewLiveAppearance 定义，不依赖偶然的传递 include。
- 角色加载检查同时拒绝非有限 XYZ，之前只调用地图 X/Z 边界校验。
- ep45-world-link-check 使用 Linux GNU-compatible linker 的 whole-archive，将 ep45-live-world 的所有成员加入最终 executable。此前静态库创建成功、或个别 fixture 链接成功，不足以证明其余成员符号完整。该目标只验证最终链接，不启动游戏或 SQL。

## 验证状态

保存/重登比较工具独立 CI 已通过（49208775917）。授权 reference-link 仍需由有权使用参考工程的操作者确认后执行；未执行全库编译，不能把静态 API 检查说成链接成功。真实游戏服务器尚未组装启动，未执行客户端入图、移动、退出重登或战斗。不要在集成门槛解除前将 WORLD-016 标为完成。

下一阶段普通攻击使用已存在的 MobCombatSchedulerZoneServices、VerticalCombatSchedulerWorld、VerticalCombatTargetSchedulerWorld 及 VerticalCombatViewNormalWorld。注意上游的 equipment-aware 调度在解除怪物变形后再读取武器，不能以提前读取的武器快照替代原版顺序；需验证真实目标、伤害、死亡、仇恨及装备磨损提供者，不添加空成功实现。

## 本轮修复

主地图 lease 接收内部 map index，不是外部 MapID。改用同一 authority.map_index(*map)，避免地图编号不连续或排序不同造成选择错误。原版 selector 不变。

登录/roster 启动及 io.run 处理异常后尝试真实 transport drain；停止请求提交失败保持 pending，并由定时轮询重新提交，不将请求异常当作清理完成。已接受提交不重复注册回调；同步完成也支持。原始运行错误即使成功清理仍返回非零。二次清理异常或真实异步完成缺失仍为未验证故障路径，不声称完整恢复。新增独立测试覆盖拒绝、重试、去重和同步回调。完整服务端链接及真实网络测试尚未执行。

## 实际 TCP 登录集成测试

新增 ep45-login-tcp-smoke，使用真实 LoginServer 在本地临时端口监听，真实独立 SQLite 凭据、IdentityGate、LoginLimiter，以及固定参考工程已有的测试客户端工具（通过 include 使用，不复制源码）。测试错误密码、不存在/禁用账户、身份不匹配、正确 UID、离线 realm 拒绝切换、真实关闭回调和剩余认证工作。SQL 身份使用明确的测试 fixture，不连接真实 SQL；不创建角色、不启动 WorldRoot。仅加入有授权的参考链接构建，尚未执行。独立 CI 不能证明该测试通过。

## 登录至角色列表的真实 TCP 交接测试

ep45-world-handoff-smoke 组合实际 LoginServer / WorldServer、独立 SQLite 凭据、同一个 SessionRegistry、原版测试协议 peer 与角色列表 encoder。使用本机临时端口，测试登录 UID、在线 realm、登录 socket 关闭后 handoff 保留、错误 token 不消耗合法 handoff、分片 A301 正常认领、加密 greeting/五槽 roster 传输、原版有界重复认领拒绝以及双服务真实 drain 后会话与 claim 释放。SQL 身份与角色记录是明确的合成 fixture；不执行创建角色、真实 SQL、入图或战斗。授权验证脚本增加此目标并为二进制 fixture 增加超时，超时判失败而非成功清理。实际编译及执行仍待授权；不使用假定的 CI 成功状态。

[装备感知攻击绑定及相位差异](ep45-combat-zone-binding.md)：新增真实 retained session/zone 调用边界；上游 WorldRoot 的旧相位尚不可直接替换，不提前读取武器、不叠加第二次攻击。

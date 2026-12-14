# EP45-004 — 原版世界调度组装

新增 compose_scheduled_root，将已有 RootInputs 和真实 WorldScheduleInputs 组装到同一个 WorldRoot，替代调用者自行编写帧回调的做法。必须提供全部真实 phase 服务；无缺省空实现。不启动网络或宣告 realm。

## 三个真实调度路径

| 路径 | 使用的参考组件 | 工作内容 |
|---|---|---|
| 地图帧 | WorldFrameDriver / WorldRoot::update_active_frame | 上游提升待激活实例，处理地图封包、玩家攻击、持续效果、怪物/NPC、物品/任务/天气、排行/市场/KC/祭坛、场景发送与实例回收 |
| 全局发送 | WorldSendComposition / WorldSendDriver | 使用已绑定的全局 admission list 处理角色等待、发送、失联、KC timer 和公会更新 |
| 数据库 | WorldDbDriver | manager/DB packets、真实退出期限及经验活动 |

三个驱动运行于同一 world strand，共用 world_frame_tick_ms 时基。地图帧和 DB cadence 直接复用原版参考实现的 250ms；send period 必须由调用者提供经验证的原版配置，不自行猜测。不能再重复调用 update_admission、primary-only frame 或额外启动第二个调度器。真实退出仍依赖已存在的 save/drain/lease 屏障；失败回调必须停止新接入并执行真实恢复，不能仅记录后继续公开 realm。

## 使用及边界

先创建相同 strand 的 SessionOwner、ZoneSelector、WorldAssets、地图/AI/广播及保存资源。传入所有真实服务、共享 counters 与故障处理后调用 compose_scheduled_root；返回尚未 start 的 root，调用者需保留它并显式执行 root.start()，启动失败依照上游生命周期清理；只有实际启动成功才允许构造/公布网络世界。尚未将该函数接入 isolated-roster 启动入口，未实现完整的实际服务提供者。

此模块已加入授权 reference-link 静态库构建。该工作流尚未执行；此前独立 selection scope CI 已通过（49206384153），不代表新调度库已编译或运行。真实资源、SQL、AI、场景、保存及客户端联调仍为阻塞项。

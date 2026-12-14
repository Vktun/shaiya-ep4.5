# EP45-004 — 在线入口的生命周期

本次修改实际 isolated-test / isolated-roster 启动程序，不新增检查可执行文件。SIGINT/SIGTERM 后先将 realm 标记 offline，再向 LoginServer 和 WorldServer 提交各自带真实完成回调的 stop。TransportDrain 仅跟踪两个传输层完成结果：登录回调代表已接受的认证任务及上游所跟踪的清理结束；世界回调代表应用 close 返回及上游跟踪的发送完成。世界 close 返回 false 不视为成功。io_context 在完成之前持续运行，不主动调用 io.stop() 伪造结束。

定期检查上游公开的认证 drain error、待处理的断开和 close 提交/通知失败，必要时请求上游重试。若真实后端不能完成，程序可能继续保持关闭中，不能承诺超时后数据已保存。失败的 stop 提交会请求基本 stop 并标记本次退出未验证。必须先保证隔离环境可用。

## 独立测试

```bash
cmake -S src/server/runtime -B build/runtime -G Ninja
cmake --build build/runtime --parallel 2
ctest --test-dir build/runtime --output-on-failure
```

覆盖单端点、双端点、不同完成顺序、失败、重复回调和未启动回调。独立 CI 不依赖上游。实际入口的链接及网络/SQL 关闭测试仍需获得授权后执行 reference-link 工作流。

## 正式 world owner 的下一条接入链路

固定上游已有 VerticalWorldSessionSqlOwner::sql_factory，可将已有角色列表/命令交给真实 session owner，自动复用 roster_world_serialized_factory、VerticalOwnedSelection 及 SQL loader。不要另造角色加载器。需要先在独立 world strand 中提供真实 Runtime::Ports、VerticalWorldSessionAdmissionPorts、WorldUsers、SQL preparation/save 绑定、共享库存/技能/任务/点数池以及地图、怪物、NPC、场景发送、效果和 disconnect 服务。

构造 WorldRoot 时通过同一个 session owner 的 root_bindings 接入，WorldServerOptions.owner_identity、realm 和 network_registry 必须与其匹配。关闭时先停止新接入和外部生产者；采用上游 WorldOwnerStop 及真实 session/DB drain 后，再由 WorldShutdownCoordinator 释放 zones。当前 TransportDrain 仅用于现有 roster 模式，绝不能替代正式世界所有者的保存和租约屏障。

## 未通过的门槛

尚未运行真实 ActorLoadPipeline、live zone 或 WorldAdmission。上游授权待确认、真实匹配资源和专用 SQL 数据库未提供；新增 C++ 联接入口也没有通过授权链接测试。没有修改任何玩法数值。

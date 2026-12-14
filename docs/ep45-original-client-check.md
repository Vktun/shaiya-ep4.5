# 原版客户端验收入口（P0）

遵守 AGENTS.md 与固定上游复用评估：自主渲染客户端保留诊断用途，不作为服务端可玩性的前置条件。先从授权来源取得与 EP4.5 服务端相匹配的原版 Game.exe、data.sah、data.saf 以及完整客户端依赖，存放 original/client（本地，不提交）。

```powershell
python scripts/verify_original_client.py --client original/client
python scripts/verify_original_client.py --client original/client --expected-manifest .local/trusted-client.json --assets-tool build/client-win32/Release/ep45-client-assets.exe
```

检查根目录三个文件名（ASCII 文件名不区分大小写，拒绝歧义、空文件、符号链接/reparse point）、PE32/i386 EXE 基本头部、可执行入口及段边界，流式 SHA256。expected-manifest 必须来自独立已核实来源，格式 {"schema":"ep45-client-fingerprints-v1","sha256":{"game.exe":"<64 lowercase hex>","data.sah":"<64 lowercase hex>","data.saf":"<64 lowercase hex>"}}。报告 observed_manifest 可供本地记录，不是可信版本凭证；禁止用本次观察值反过来冒充独立已知原版。COFF timestamp 不证明版本。可显式指定已有本仓库独立资源检查工具，只运行该工具，不执行 Game.exe，不修改登录地址、认证或反作弊。明文 SAH 接受仅表示索引结构通过；未知加密变体应另行核实。报告和哈希留在本地。

通过状态 inspection_passed_only 不表示真实 EP4.5、授权、安全、完整资源或可玩。下一步须在隔离 VM 中用合法已核对的原版客户端及完整服务端/SQL 测试：登录、创建、选择、入图、移动、普通攻击、退出与重登保存；逐项记录实际结果。独立合成 PE fixture 仅验证检查器，不是可执行游戏。真实文件尚未取得。

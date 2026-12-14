# CLIENT-001 / CLIENT-002 — 自主客户端通信基线

正式客户端代码从 src/client 开始，独立实现，不复制其他 Episode 代码，不修改原版 Game.exe。当前可执行目标 ep45-client-login 仅是本机登录联调终端程序，不是完整游戏客户端。

依据固定 Eternity 参考的已公开协议研究与本仓库服务端契约：2 字节小端总长度（2..2048）、A101 197 字节 RSA 公钥公告、随机 512 位秘密放入 128 字节小端原始 RSA、HMAC-SHA256、连续小端计数 AES-128 流、A102 账号和密码各最多 12 字节、A201 服务器列表。现代密码存储仍由服务端 AccountStore 完成，不依赖旧 MD5。旧协议不认证服务器公钥、不提供现代传输完整性，禁止公网/真实个人密码；本程序硬编码 127.0.0.1。只用于授权隔离环境。

## Windows x86 构建

在 Visual Studio 2022 + CMake + vcpkg 环境中安装 openssl:x86-windows，然后：

```powershell
cmake -S src/client -B build/client-win32 -A Win32 "-DCMAKE_TOOLCHAIN_FILE=$env:VCPKG_INSTALLATION_ROOT/scripts/buildsystems/vcpkg.cmake" -DVCPKG_TARGET_TRIPLET=x86-windows
cmake --build build/client-win32 --config Release
ctest --test-dir build/client-win32 -C Release --output-on-failure
```

Linux 独立根工程亦纳入客户端协议及本机 TCP 公钥公告测试。授权服务端实际启动后，可执行：

```powershell
build/client-win32/Release/ep45-client-login.exe --greeting-only 30800
build/client-win32/Release/ep45-client-login.exe --login 30800
```

登录账号与密码通过交互输入，不接受命令行密码；密码终端不回显。--login 模式只解析第一份 realm list（当前服务端仅一个 realm）；不输出 token。测试验证实际 RSA 私钥反算、连续 AES 已知向量、凭据与列表解析及合成 TCP 分片公告。真实服务端联调尚未执行。

原版完整客户端仍应通过授权来源取得并在 original/client 本地保存。精确版本与 SHA256 尚待真实文件确认；不能仅凭 EP4.5 标签推断协议匹配。后续优先完成角色创建及选择协议，之后再处理真实地图资源、渲染和 UI。保持60级及全部原版玩法数值不变。

## CLIENT-003/004/005 — 本地角色列表

```powershell
build/client-win32/Release/ep45-client-login.exe --roster 30800 30810 0
```

该命令仅选择首份服务器列表中明确在线的 realm；A202 响应必须匹配所选 realm 且地址为 127.0.0.1。世界端口由操作者明确指定，默认不推测、不信任远程地址。登录连接发送加密 close 后等待 TCP EOF；一次性 A301 claim 使用 UserUID + 16字节 token。World 采用原登录 key 与 SHA256(login IV) 前16字节派生的新 AES 流。校验 20字节 A301 greeting、0109 阵营/成长及五个 0101 槽位，解析 ID、等级、种族、职业、性别、地图、六维/HP MP SP、装备和删除/改名标记。空槽按原版7字节，非空83字节。拒绝重复槽位、重复 ID、错误长度、错误加密模式、缺失角色包；五槽收齐后发送加密 close 并等待 TCP EOF。没有进入世界 XOR 模式或真实地图，不输出 token。

新增独立合成 TCP 双端口 fixture（C++ RSA 私钥反算与测试 peer，Python 标准库传输桥），运行实际客户端；验证登录、会话交接、角色列表、两个连接关闭。另有协议状态及非法槽位回归。此合成 peer 共用独立客户端 AES 实现，已知向量验证其计数规则；仍不是与真实 Eternity 服务的联调。上轮 Windows x86 CI 与统一 CI 已通过。

CLIENT-003/004/005 边界加固：A102 成功必须包含非零 token；A202 异常/拒绝进入不可继续状态；非空角色严格验证正数 signed-DWORD CharID、1–60 级、种族/成长/职业范围，解析原版创建时间、发型/脸型/体型及披风字段。增加完整角色槽位及非法响应的独立协议回归。仅诊断客户端约束，不修改服务端原版规则。真实原版客户端、资源和授权服务端未联调。

## CLIENT-006 — 阵营与角色创建（隔离 SQL 写入）

```powershell
 ep45-client-login.exe --create-test 30800 30810 0 0 2 0 1 1 2 3 0 0 FixtureHero
```

参数依次为 login/world 端口、realm、country、slot、family、grow、hair、face、size、job、sex、name。只在已授权的本机可丢弃 SQL 库执行；先备份。0109 阵营无直接响应，不报告保存成功；仅允许空账号更换阵营，避免触发原版待删除角色清理。0102 使用原版 31 字节请求，客户端仅做槽位/成长/种族职业及 ASCII 测试名检查，实际数值、装备和出生由服务端原版规则决定。创建成功响应后读取五个刷新槽位（无0109），检查新角色身份、1级、外观及其他槽位不变；拒绝响应不重试。连接失败可能留下已提交记录，须重新连接及 SQL 验证。真实阵营、角色写入和客户端入图未验证。合成双端口 fixture 增加成功与拒绝场景。未支持原版名称编码或真实图形界面。

## CLIENT-008 — 创建后重新登录验收

在一次 --create-test 返回新角色后，记录其 UID 和 CharID，退出后重新登录同一测试账号：

```powershell
ep45-client-login.exe --verify-created 30800 30810 0 0 2 42 73 FixtureHero
```

参数：login/world 端口、realm、期望阵营、槽位、UID、CharID、角色名。示例编号必须替换成前次实际输出。新连接重新认证与交接，检查真实收到的 0109 和五槽列表，不发送阵营/创建命令，不自动重试；核对1级、无删除/改名标记的指定角色。与 --create-test 的缓存阵营区分开：这是新登录观测证据，不代表完整 SQL 事务或背包持久化。测试 peer 使用合成数据，增加正确及错误阵营的实际 TCP 拒绝路径。独立 CI 不代表真实游戏服务联调通过。

## CLIENT-009/010 — 角色选择准备与 XOR 基础

```powershell
ep45-client-login.exe --select-test 30800 30810 0 2 42 73
```

最后三个参数为槽位（0..4）、预期 UID 与 CharID，必须替换为真实测试身份。仅授权本地可丢弃 SQL 环境；选择可能更新 JoinDate、礼物等数据。0104 六字节选择请求校验完整 roster、阵营、非空槽、改名/删除标记。验证七字节成功响应及 CharID、0404 world-day；0105 解析点数、最大资源、方向、经验、金币、坐标与击杀计数。检查已知物品/仓库/技能/效果/任务批次尺寸及 0114、021b、010b 正常角色准备结束标记。最多512包，其他包只计数不声称已解析；失败后不重试，不支持自动角色。准备完成后发送关闭请求，尚未发0201或入图。独立 WorldXor 使用原版 SHA256 链和按 payload length 索引，测试已知向量；尚未在实际 TCP 中切换 XOR，需确认真实服务端切换边界与入图后数据。合成双端口 fixture 验证真实客户端选择和准备；不等于真实 Actor/SQL/地图已加载。

角色选择边界加固：必须匹配显式 UID/CharID；会话准备完成需提供同一角色的完整 EntryPreparation，禁止仅调用无参完成方法跳过检查。ACK 前仅接受已核实的 050b 通知（身份及长度检查），其他未支持通知拒绝；非有限坐标、前置乱序及错误 ACK 的独立/TCP fixture。其他 catalog 仍只是形状检查或计数，不等价完整恢复；未发送0201，不切换在线 XOR。

## CLIENT-011 — 初始入图 AES 快照诊断

```powershell
ep45-client-login.exe --zone-test 30800 30810 0 2 42 73
``
与 --select-test 参数相同（slot、期望 UID、CharID）；仅用授权、可丢弃本机 SQL 实例。完成角色准备后发送加密 0201 两字节请求。按固定参考的 vertical_async_entry_tcp_unit 中的初始场景 AES 序列，读取 0201 29 字节实体视图、051C 自身速度、0451 mode0 初始天气，严格要求自身 CharID、有限坐标和自身速度；其他快照包计数，不声明完整解码。只观察上述标记，最多4096包；不代表 zone location 4、地图 ID、完整 NPC/怪物数据或持久化已验证。收到可识别 NProtect 挑战拒绝，绝不伪造应答。随后发送仍采用 AES 的关闭请求；不发送移动。上游 TCP fixture 的 0x7779 是合成切换标记，不是真实客户端协议；因此不添加该标记，也不猜测 XOR 切换。真实服务器可能在其他时点切换或没有自视图，此模式应报告失败而不是尝试自动猜测。新增纯解析与合成双端口成功/缺少自身视图测试，待 CI。原版实际入图、完整场景、XOR 切换仍未验证。

## 客户端资源

[只读 SAF/SAH 索引与资源读取](ep45-client-resources.md) 已建立，暂不支持加密变体及图形渲染。

新增 --zone-xor-test LOGIN_PORT WORLD_PORT REALM SLOT UID CHAR_ID，与 --zone-test 的区别仅在发送0201之后采用 A301 seed 派生的 XOR 接收流。仍使用连续 AES 发送，包括关闭请求；不自动猜测切换边界。仅用于明确采用此边界的授权隔离端点；当前正式服务端边界未确认，合成 peer 不等于真实服务器联调。新增 XOR TCP 正常与缺失本角色拒绝场景。保留原 AES 模式。

## CLIENT-013 — 类型化场景状态

新增独立 SceneState，按类型分别保存玩家0201/0202、NPC 0e01/0e02、怪物0601/0602、掉落0401/0402、尸体0405/0406、门0403。严格检查尺寸和有限坐标；怪物仅有XZ，Y保持缺失，不编造高度。不同类别ID允许相同，重复出现更新、重复离开幂等。接入 AES/XOR 初始场景观察及实体计数输出。修复原版普通玩家 cell snapshot permission=0 被拒及本角色重复出现被拒；051c cell snapshot 的4字节可能不代表角色ID，允许零但不拿未匹配字段作为本角色速度。当前只维护已接收的有限场景，不是完整在线对象同步；未解析移动/战斗/模型或实际地图。独立合成测试覆盖同ID跨类别、更新、离开、坏坐标及长度、门状态等。保持游戏数值不变。

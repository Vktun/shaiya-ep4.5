# EP4.5 上游复用评估与验收策略

评估日期：2026-12-14。依据 references/README.md 固定提交的 README 与 LICENSE 文件；不是完整逐文件法律审计或构建验证。公开可访问不等于可复制；第三方许可证不授予游戏资产及原始专有代码权利。

## 决策

保持 EP4.5（60 级）原版协议、数据库语义、数值和行为。优先在获得授权后运行版本匹配的原版客户端/服务端；现有自主客户端是诊断及兼容验证工具，不再将重建整个图形引擎作为可玩服务端的前置条件。

| 固定上游 | 性质与证据 | 许可检查 | 复用决定 |
|---|---|---|---|
| [Eternity 9388749](https://github.com/Spelunkern/Eternity/tree/9388749c5ceade45b2bf53ed12ec21dd8ad56579) | EP4.5 C++20/Linux/SQL Server 还原；README 明示尚不可玩，已实现若干组件而未在线接通 | LICENSE/ LICENSE.md 未找到 | 第一服务端研究基线；取得许可后才链接、复制或派生；保留原版对照测试 |
| [EricDutra client 12b5bc0](https://github.com/EricDutra/shaiya-client/tree/12b5bc0479fc08441aa91deb932a54a35f139dc8) | 独立 C++20 DX11 客户端；README 声明 WLD/SMOD、MLT/3DC、ANI 蒙皮、移动、天空、水与效果 | LICENSE/ LICENSE.md 未找到 | 第一渲染候选；联系作者核实许可、版本与第三方来源，未授权不移植 |
| [Parsec e5cbc6d](https://github.com/matigramirez/Parsec/tree/e5cbc6d72367a4796bad080e4b34edf3c9cc96b8) | .NET 格式库；ANI/MLT/MON/3DC/3DO/SMOD/WLD/svmap/ENV/EFT/SData 等；上游明确仅测试 EP5/6/8 | MIT，固定 LICENSE 已读 | 优先作为独立资源验证工具或按模块移植；EP4.5 需样本差分，不把 EP5 默认值当 EP4.5 |
| [shStudio 6b17af5](https://github.com/1ly4337/shStudio/tree/6b17af5bc69b4b464d2e83ce4a804d50d18f82ce) | C++ Win32 资源编辑器；src/formats/model、world、core/image、render3d | MIT，固定 LICENSE 已读 | 优先审查现有解析/图像算法后局部复用；编辑器显示不等同原版运行行为 |
| [Shaiya-Core d6a1948](https://github.com/Spelunkern/Shaiya-Core/tree/d6a1948c28e1eaa725fcaa3e81f0aee1e5a4c6b2) | 原二进制补丁/扩展框架，README 标记归档且不推荐继续使用 | BSD-3-Clause | 不整体采用；只评估独立工具和确证版本的修复，不迁移硬编码地址或新增玩法 |
| [client-decomp c3549e9](https://github.com/cupsocino/shaiya-client-decomp/tree/c3549e99c54d968b601d2e4081454597d18fac31) | EP5.4 逆向重建 C++/x86，Zig，D3D11；等价性未建立 | LICENSE 未找到 | 不作为 EP4.5 原版源码；待授权及版本差异审核 |
| [Rapture 85d8ae8](https://github.com/mrjxyz/Rapture/tree/85d8ae88266567394f623c3d623c33a44bd2b1a7) | Go EP5.4 模拟器，使用 EP4.5 SQL 数据库 | BSD-3-Clause | 数据库契约、测试模式候选；不直接移植 EP5.4 协议和玩法 |
| [Imgeneus 0ce3555](https://github.com/aosyatnik/Imgeneus/tree/0ce355594d521c3a06a08f24d0a9b60ebc8a459f) | C#/.NET6 EP8 模拟器，MySQL | GPL-3.0 | 暂不引入源码依赖；架构和测试设计参考 |
| Teos / Eden | Teos 固定 README/LICENSE 未找到；Eden README 指 EP8/PostgreSQL/Lua | 未确认 | 不直接集成 |

疑似原始源码候选 SK-Shaiya/Shaiya-Ep-4.5-ep-5-Source 未取得 README；Dev-Shaiya/Shaiya README 仅标题。不能据名称判定来源、完整性或授权；不下载或运行未知压缩包。PS_Login README 声明为原二进制修改版（NASM），非完整官方 C++ 源码。其他登记项目仍待逐项评估。

## 模块优先级

1. P0：授权原版 Game.exe + 匹配 EP4.5 服务端/SQL/资源，固定哈希、隔离环境，登录、建角、入图、移动、普通攻击、保存重登；Eternity 组件在获得许可后优先接入，不重写其已有战斗/技能/AI。
2. P1：Parsec 或 shStudio 的 ANI/MLT/MON 及地图/模型解析；先验证固定版本 API、合法依赖、EP4.5 样本及异常输入，再选择独立工具或最小移植。当前已有 SAH/DDS/TGA/WLD/SMOD 不因复用策略而无测试替换。
3. P2：取得 EricDutra 客户端授权后验证独立构建与 EP4.5 素材，再评估角色/动画/渲染模块；不是直接替换原版客户端的理由。
4. P3：在线完整行为差分通过后再优化性能与架构，不引入跨版本内容。

## 每次移植的门禁

记录上游 URL、固定 SHA、原始文件、许可证及署名、改动说明；检查文件级第三方来源和依赖；建立 EP4.5 版本字段、样本与原版行为对照；独立编译/CI，真实资源与在线测试单列。不允许用合成 fixture 通过冒充原版兼容。无授权的来源仅保留研究记录。原版程序、游戏素材及数据库不得因上游代码许可而自动视为可再分发。

本次仅完成初步来源/许可/功能审查，没有导入第三方实现，没有运行上游构建，也没有真实 EP4.5 资源验收。

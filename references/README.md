# 参考工程 / References

固定快照：2026-12-14。以下为 Git submodule 引用，保留各上游历史与许可；不属于本项目正式实现，也不表示可编译或兼容 EP4.5。使用前需检查许可证、资源授权与安全性。

| 路径 | 上游 | 固定版本 | 用途 |
|---|---|---|---|
| core/Eternity | [Spelunkern/Eternity](https://github.com/Spelunkern/Eternity) | [9388749](https://github.com/Spelunkern/Eternity/commit/9388749c5ceade45b2bf53ed12ec21dd8ad56579) | EP4.5 服务端还原，主研究基线 |
| core/Teos | [ShaiyaTeos/Teos](https://github.com/ShaiyaTeos/Teos) | [282689e](https://github.com/ShaiyaTeos/Teos/commit/282689e2ea907180025b433c821163af8a2f7567) | EP4 原版扩展研究 |
| core/Shaiya-Core | [Spelunkern/Shaiya-Core](https://github.com/Spelunkern/Shaiya-Core) | [d6a1948](https://github.com/Spelunkern/Shaiya-Core/commit/d6a1948c28e1eaa725fcaa3e81f0aee1e5a4c6b2) | 客户端及服务端扩展，版本适配待验证 |
| client/shaiya-client-decomp | [cupsocino/shaiya-client-decomp](https://github.com/cupsocino/shaiya-client-decomp) | [c3549e9](https://github.com/cupsocino/shaiya-client-decomp/commit/c3549e99c54d968b601d2e4081454597d18fac31) | EP5.4 客户端逆向参考，不直接用于 EP4.5 |
| client/shaiya-client | [EricDutra/shaiya-client](https://github.com/EricDutra/shaiya-client) | [12b5bc0](https://github.com/EricDutra/shaiya-client/commit/12b5bc0479fc08441aa91deb932a54a35f139dc8) | 独立客户端及渲染参考 |
| tools/Parsec | [matigramirez/Parsec](https://github.com/matigramirez/Parsec) | [e5cbc6d](https://github.com/matigramirez/Parsec/commit/e5cbc6d72367a4796bad080e4b34edf3c9cc96b8) | 资源格式解析，EP4.5 兼容需测试 |
| tools/shStudio | [1ly4337/shStudio](https://github.com/1ly4337/shStudio) | [6b17af5](https://github.com/1ly4337/shStudio/commit/6b17af5bc69b4b464d2e83ce4a804d50d18f82ce) | 资源编辑 |
| tools/shaiya-updater | [kurtekat/shaiya-updater](https://github.com/kurtekat/shaiya-updater) | [afe83c5](https://github.com/kurtekat/shaiya-updater/commit/afe83c586ccc09b832950c95ad6e6baef30d0224) | 更新器参考 |
| server/Rapture | [mrjxyz/Rapture](https://github.com/mrjxyz/Rapture) | [85d8ae8](https://github.com/mrjxyz/Rapture/commit/85d8ae88266567394f623c3d623c33a44bd2b1a7) | EP5.4 独立服务端参考 |
| server/Imgeneus | [aosyatnik/Imgeneus](https://github.com/aosyatnik/Imgeneus) | [0ce3555](https://github.com/aosyatnik/Imgeneus/commit/0ce355594d521c3a06a08f24d0a9b60ebc8a459f) | C# 服务端架构参考 |
| server/Eden | [tristonplummer/Eden](https://github.com/tristonplummer/Eden) | [44937d8](https://github.com/tristonplummer/Eden/commit/44937d8d6f5e32fcc6a8aece70125352a3a68eff) | 独立服务端参考 |
| server/ShaiyaGenesis | [Drakkus/ShaiyaGenesis](https://github.com/Drakkus/ShaiyaGenesis) | [6729726](https://github.com/Drakkus/ShaiyaGenesis/commit/67297261f03a983b3d9fa5fad801215cf6f1303f) | 早期模拟器参考 |
| other/Shaiya-GX | [Spelunkern/Shaiya-GX](https://github.com/Spelunkern/Shaiya-GX) | [038d4ed](https://github.com/Spelunkern/Shaiya-GX/commit/038d4ed7c9db8a88510f65fc227af8d6e096c24e) | 独立游戏工程 |
| other/shaiya-episode-5 | [kurtekat/shaiya-episode-5](https://github.com/kurtekat/shaiya-episode-5) | [79e0df8](https://github.com/kurtekat/shaiya-episode-5/commit/79e0df8b0f92f2d0ae7d263c16ff110ccd03ed54) | EP5 扩展参考 |
| other/shaiya-episode-6 | [kurtekat/shaiya-episode-6](https://github.com/kurtekat/shaiya-episode-6) | [0589231](https://github.com/kurtekat/shaiya-episode-6/commit/0589231c03763deb3aabd948f1c678288839a276) | EP6 扩展参考 |
| other/shaiya-essentials | [Spelunkern/shaiya-essentials](https://github.com/Spelunkern/shaiya-essentials) | [94a789c](https://github.com/Spelunkern/shaiya-essentials/commit/94a789c5c34838cdb5f4ae746c08981e9a21c2de) | 客户端扩展参考 |

## 优先工作

只针对 EP4.5，优先检出核心工程：

```bash
git submodule update --init references/core/Eternity
```

其他模块按需要检出，暂不参与主工程构建。不得将其他版本的玩法或未经验证的协议直接混入 EP4.5。原版行为必须通过版本匹配的授权程序及回归测试验证。

## 仅登记的待核实资源

以下为前期调研线索，未在本次提交验证版本、授权或可用性，不自动下载：

- [Dev-Shaiya/Shaiya](https://github.com/Dev-Shaiya/Shaiya)：疑似源码压缩包，来源及授权不明。
- [SK-Shaiya/Shaiya-Ep-4.5-ep-5-Source](https://github.com/SK-Shaiya/Shaiya-Ep-4.5-ep-5-Source)：版本待核实。
- [ShaiyaTeos/PS_Login](https://github.com/ShaiyaTeos/PS_Login)：登录参考。
- [EricDutra/shaiya-ep8](https://github.com/EricDutra/shaiya-ep8)：EP8 兼容参考。
- [Lahrenheit/sah-unpacker](https://github.com/Lahrenheit/sah-unpacker)：资源工具。
- [Edanchen/Shaiya-ADM-Tool](https://github.com/Edanchen/Shaiya-ADM-Tool)：管理工具。
- [mitrax215/shaiya-html-notice-boards](https://github.com/mitrax215/shaiya-html-notice-boards)：公告工具。
- [NeverBronze/Shaiya.Server](https://github.com/NeverBronze/Shaiya.Server)：服务端参考。

## 更新原则

不跟踪浮动分支；需要升级参考时单独提交新的 gitlink，并记录影响和测试结果。保留上游署名及许可证，不提交未获授权的游戏资源、数据库或凭据。

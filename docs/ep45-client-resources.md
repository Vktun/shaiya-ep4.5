# CLIENT-012 — 只读资源包

基于 Parsec 固定 MIT 版本 e5cbc6d72367a4796bad080e4b34edf3c9cc96b8 的 Sah/SDirectory/SFile 格式描述，及 shStudio 固定版本的 51 字节头部交叉核对，独立 C++ 实现明文 SAH/SAF 索引；未复制上游代码或游戏资源。

明文 SAH：SAH 三字节签名，32位版本（含义未知，保留），32位总文件数，40字节保留区。递归目录名/文件名是小端32位字节计数加名称（可有末尾 NUL）；文件记录为64位偏移、32位长度及版本。末尾允许无 trailer 或8字节零 trailer。SAF 是原始数据区，不假定每项资源内容明文。实际 EP4.5 档案未提供，因此只宣称支持上述共同明文格式，非所有区域或版本。

```powershell
ep45-client-assets.exe original/client/data.sah original/client/data.saf list
ep45-client-assets.exe original/client/data.sah original/client/data.saf stat Character/Human/model.3DC
ep45-client-assets.exe original/client/data.sah original/client/data.saf sha256 Character/Human/model.3DC
```

路径只是示例，先从 list 确认真实索引。read 子命令将单个资源原始字节写 stdout；只用支持二进制重定向的 shell（如 cmd.exe 或 PowerShell 7.4+），输出到新的临时文件，**不得重定向覆盖输入档案**。不按档案中的路径自动落盘，不支持打包、修改或覆盖源资源。C++ read 接口按虚拟路径查询、最多64MiB单项读取，64位偏移，128MiB索引上限、50万文件、10万目录、32层深度等为诊断安全上限，不是原版限制。ASCII 大小写折叠、反斜杠兼容，其他名称按原始字节保留，尚无 CP949/GBK/Unicode 转码。拒绝重复或冲突路径、非法路径、越界、截断、未知 trailer 和非 SAH 签名。不能证明两个档案匹配或数据内容正确；sha256 可作为实际资源对照。挂载期间源文件应保持静态。

独立测试使用自建二进制 fixture，包括 Linux 稀疏文件的 4GiB 以上偏移；Win32 测试覆盖基础读取，不使用真实游戏素材。尚不支持加密索引、SData 内容、3DC/DDS 解码、地图或渲染。原版客户端 Game.exe 与资源的版本/SHA256 仍待真实文件验证。

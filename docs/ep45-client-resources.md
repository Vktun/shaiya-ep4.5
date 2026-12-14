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

## DDS 与明文 Monster.SData

`ep45-client-decode SAH SAF dds-info PATH` 输出尺寸/格式/mip 数；`dds-rgba` 输出顶层 mip 的 RGBA8 原始像素（使用二进制重定向，只写新文件）。支持普通二维 DXT1/DXT3/DXT5 和紧密排列的32位 BGRA/RGBA，验证完整 mip 链及尺寸，限制4096×4096；不支持 DX10、立方体、体积、其他格式或填充行。不会上传 GPU 或渲染。合成测试验证颜色、透明度、边缘块、mip 及截断。

`monster-info` 读取明文 Monster.SData 的记录计数、原始名称、模型编号、等级、AI、HP、体型、属性（名称保留原始字节，不在终端打印），按 Parsec 固定 MIT 版本 MonsterRecord 的字段宽度实现；未验证原版 EP4.5 地区变体，不把行索引当作 MobID。识别 SEED 签名但不解密，需授权工具提供明文；不支持其他 SData 表。所有测试使用合成字节，不改变服务端数值。真实资源尚未提供。

## 3DO / 旧版 3DC 网格

按 Parsec 固定 MIT 提交的 _3do、_3dc、Static3dc、MeshFace 及顶点描述独立实现。3DO：名称 + 顶点计数 + 32字节顶点（坐标/法线/UV）+ 三角面计数 + 3个16位索引。旧版3DC：版本0 + 骨骼矩阵（每项16 float）+ 40字节顶点（额外权重与4个骨骼字段）+ 三角面；披风版无矩阵表，必须显式选择。拒绝版本444、非有限浮点、超限计数、越界索引和剩余数据。原版资源未提供，尚不能保证所有 EP4.5 地区变体兼容。骨骼字段保留原始字节，未验证调色板、矩阵语义或蒙皮计算。

```powershell
ep45-client-decode.exe data.sah data.saf 3do-info Item/3DO/example.3DO
ep45-client-decode.exe data.sah data.saf 3dc-info Character/Human/example.3DC
ep45-client-decode.exe data.sah data.saf cape-info Character/Cape/example.3DC
# 诊断 OBJ：只写新文件，保持原坐标、法线、UV 与三角面方向
# 推荐 cmd.exe 或 PowerShell 7.4+ 重定向
ep45-client-decode.exe data.sah data.saf 3dc-obj Character/Human/example.3DC > preview.obj
``

路径均为示例。OBJ 仅供几何检查，不输出骨骼动画、材质或伪造纹理引用。合成 fixture 覆盖三个布局、三角面索引、错误版本/权重、截断及原始几何导出。不修改原版资源，未进行 GPU 绘制。

## Direct3D 11 离屏诊断预览（Windows）

```powershell
ep45-client-preview.exe data.sah data.saf 3do Item/3DO/example.3DO Item/Texture/example.dds > preview.ppm
``
显式指定网格布局和实际 DDS 路径，不猜测材质匹配。通过 Direct3D 11 WARP 软件设备、顶点/索引缓冲、RGBA8 纹理上传、HLSL 顶点与像素着色器、深度缓冲、DrawIndexed 与 staging 回读生成 128×128 RGB PPM。必须使用二进制重定向（cmd.exe/PowerShell 7.4+）且写入新文件。仅诊断 XY 正交投影，临时归一化坐标、不修改源数据；不支持真实游戏相机、骨骼蒙皮、透明混合、灯光、材质、窗口或交互。Windows CI 合成三角形验证纹理颜色、背景及覆盖面积，若 Runner WARP 不可用应报告失败，不伪造渲染成功。真实 EP4.5 文件未提供，不能声称原版模型已成功显示。

## WLD 地表地形前缀（FLD）

`ep45-client-decode SAH SAF wld-info PATH` 读取授权资源包中的 FLD WLD 地形段：地图边长、(size/2+1)² 个16位高度、相同数量的纹理索引、定长纹理/脚步音字段与 tile size。依据固定 Parsec MIT Wld/WldTerrainLayer 及 shStudio MapHeight 的字段布局交叉核对；独立实现，不复制素材。按参考编辑器采用有符号 SHORT、Y=raw×0.015−200，X 为外层、Z 为内层，2单位间距。bilinear preview_height 仅预览，不是原版碰撞、三角面插值或角色移动规则。严格偶数地图边长2..8192、有限 tile size、纹理索引及255 sentinel、截断/越界验证；不支持 DUN、未知格式或后续对象/水面/天空段，明确报告未解析字节数。全部测试为合成资源，真实 EP4.5 WLD 与高度解释待实物核对。

## Win32 交互式模型预览

```powershell
ep45-client-viewer.exe data.sah data.saf 3do Item/3DO/example.3DO Item/Texture/example.dds
``
左键拖动旋转、滚轮缩放、R 复位、Esc 退出；窗口大小变化重建交换链目标及深度缓冲，最小化时不绘制。复用离屏 MeshDraw，使用 WARP 软件设备、原始模型和纹理；相机为诊断正交投影，非原版游戏相机，不改变源文件。新增 --smoke 执行真实窗口两次 Present、相机和 resize；原有离屏像素测试继续验证共享 GPU 通路，跨平台相机测试验证宽高比及输入。CI 尚待执行；未提供真实授权素材，非完整游戏窗口，不含灯光、动画、场景连接或 UI。

## FLD 地形块 D3D11 WARP 预览

`ep45-client-preview.exe data.sah data.saf wld World/0.wld Terrain/Detail/example.dds 0 0 64 64 > terrain.ppm`。最后四个参数为格点起始 X/Z、格数 X/Z（1..255）；格点间距2，16位索引可覆盖最多65536顶点。通过真实 WLD 高度段生成三角网格，参考邻域计算单位法线，跨块共享同一世界坐标与全局归一化 UV。预览是 XZ 俯视、显式单张 DDS，不是原版多层纹理混合、碰撞或三角面规则，尚无游戏窗口。只写新 PPM 文件，路径为示例。CPU 测试覆盖边界、接缝、法线、最大索引；Windows WARP fixture 使用合成 WLD 与 DDS 验证实际绘制及像素回读。真实 EP4.5 素材尚待提供。

## WLD 多块地图区域预览

```powershell
ep45-client-viewer.exe data.sah data.saf wld World/0.wld Terrain/Detail/example.dds 0 0 256 256
ep45-client-preview.exe data.sah data.saf wld-region World/0.wld Terrain/Detail/example.dds 0 0 256 256 > region.ppm
``
参数为起始格点 X/Z 与区域格数 X/Z，范围1..512且不得越过地图边界。每128格分块，最多16块；各块保留相同的世界坐标、边缘法线和全局UV，所有块使用统一包围盒、相机及深度缓冲，帧开始只清屏一次。窗口初始为倾斜俯视，R恢复该视角，鼠标拖动及滚轮可旋转缩放。当前每块各自上传同一DDS，故多块模式限制解码纹理4MiB；这是诊断资源预算，不是原版限制。仅显式单张DDS、区域预览，不支持整个8192地图一次绘制、原版地表混合、建筑、碰撞或网络实体。新增跨块边缘/投影与 WARP 四象限回读、实际窗口多块绘制测试（合成数据），真实资源尚未验收。

## SMOD / WLD 场景物体前缀

按固定 Parsec MIT 版本 Smod、SmodMesh、SmodVertex、WldObjectInstance 核对布局：SMOD 保留中心、半径、视图/碰撞包围盒、36字节纹理顶点和独立12字节碰撞顶点，三角索引均为16位。WLD 在 FLD 地形之后解析 layout 名和 Building/Shape/Tree/Grass/两类 VAni/Dungeon 七组资源及40字节实例，保留原始位置、forward/up 和资产索引；其余段不解析。命令 `ep45-client-decode SAH SAF smod-info PATH` 与 `wld-objects PATH`。诊断放置采用正交 forward/up 基，未确认原版矩阵语义；拒绝非正交、退化基和非法索引。真实原版素材与碰撞行为尚未验证。

### 单个建筑与地形联合预览

`ep45-client-viewer.exe data.sah data.saf wld-building World/0.wld Terrain/ground.dds 0 0 128 128 0 Entity/Building/house.smod Entity/Texture/wall.dds Entity/Texture/roof.dds`。四个区域参数后是 WLD building 实例序号、对应 SMOD 路径，再按 SMOD 子网格顺序显式提供每张 DDS（1..16）；模型文件 basename 必须与 WLD 资源名一致，实例原点必须在区域内。示例路径及表面数量不代表真实地图。所有地形与建筑子网格使用统一相机、深度及不同材质，累计纹理上传64MiB、总32个绘制项预算。正交方向基仅诊断假设；不自动遍历全部建筑、树木、碰撞或真实材质路径。合成窗口测试包含两种建筑材质、地形、缺少材质拒绝。真实原版资源尚未验证。

### 批量建筑预览与资源缓存

`ep45-client-decode.exe data.sah data.saf region-info World/0.wld Terrain/ground.dds 0 0 128 128 Entity/Building Entity/Texture`；交互窗口将 region-info 改为 wld-scene 并使用 ep45-client-viewer.exe。两个末尾参数是模型和纹理的显式档案根路径（- 表示档案根）；保留引用的相对子路径、ASCII 大小写折叠、仅纹理后缀 .tga 转 .dds。缺失、非法路径或预算超限立即失败，不做全局同名搜索、不静默省略对象。以建筑原点筛选区域（不做碰撞盒裁剪），缓存已解码 SMOD 与 DDS，每个实例仍独立变换网格。Scene 按同一 Texture 对象共享 GPU SRV，当前不做几何实例化或共享着色器；单次最多32绘制项、50万顶点、300万索引、64MiB模型原始数据及64MiB唯一纹理解码预算。该目录及后缀转换是诊断约定，不是已验证的原版资源查找规则。树木等其他类型、地表多层混合及实际原版地图仍未接入。合成测试覆盖重复建筑、缓存数量、区域筛选、缺失纹理、路径拒绝与 Windows 窗口；真实资源尚待提供。

### WLD 四角地表材质诊断预览

固定 shStudio MapHeight::loadTextures 参考每8格取四角纹理索引，原版客户端的混合细节未确认。独立实现诊断规则：全局8格分块四角索引（地图末端截短），双线性权重混合各层 RGBA，tile_size 解释为世界单位重复周期，最近邻周期采样；255 用显式 fallback 纹理（16世界单位周期）。区域纹理每格4像素，最多2048×2048，所有地形块共享同一区域UV与GPU纹理。不是原版材质着色器或原版混合权重；不修改WLD、碰撞、资源。按显式 terrain root 查找 .tga/.dds，优先实际 TGA，缺失时仅同路径 DDS；没有全局同名查找。64MiB源纹理缓存预算，缺失/坏 tile size/非法路径直接失败。建筑仍采用此前显式目录与缓存规则。

```powershell
ep45-client-preview.exe data.sah data.saf wld-layered World/0.wld Terrain/fallback.dds 0 0 128 128 Terrain/Detail > layered.ppm
ep45-client-viewer.exe data.sah data.saf wld-layered World/0.wld Terrain/fallback.dds 0 0 128 128 Entity/Building Entity/Texture Terrain/Detail
``

另有 `ep45-client-decode ... layer-rgba WLD FALLBACK X Z NX NZ TERRAIN_ROOT` 原始RGBA输出及 `region-layered-info ... MODEL_ROOT TEXTURE_ROOT TERRAIN_ROOT` CPU场景检查。路径仅示例。合成红蓝材质验证精确插值、子区域一致性、255、实际 TGA/DDS 及失败路径，Windows 增加离屏像素与窗口验收。真实 EP4.5 原版资源、材质权重与显示效果仍待对照验证。

### VAni 环境顶点动画与 WTR 水面资源

基于固定 Parsec MIT 版本 Vani/VaniMesh/VaniVertexFrame/Wtr 的布局，独立读取 VAni 中心、半径、包围盒、网格计数、帧计数、每表面纹理与三角索引、36字节逐帧顶点。检查完整文件及未选帧，但只保留所选帧，禁止越界帧和索引、非有限数据、未知骨骼字段。WTR 保留三个未知头字段和256字节纹理名称表，不推断水面高度或动画周期。

```powershell
ep45-client-decode.exe data.sah data.saf vani-info Entity/VAni/example.vani 0
ep45-client-decode.exe data.sah data.saf wtr-info World/example.wtr
ep45-client-viewer.exe data.sah data.saf wld-vani World/0.wld Terrain/ground.dds 0 0 128 128 4 0 Entity/VAni/example.vani 0 Entity/Texture/example.dds
``

wld-vani 在地形区域参数之后提供组号4或5、实例序号、与WLD引用 basename 一致的模型路径、帧号及每表面显式DDS。复用诊断方向基与统一深度缓冲，只展示选择的静态帧，不实现原版播放时序、插值、alpha混合、风动或全场景自动加载。单表面 vani-obj 可导出选帧。树木、草地专用格式和实际水面、天空均未确认，不以临时几何替代。真实素材未提供，合成资源测试待CI。

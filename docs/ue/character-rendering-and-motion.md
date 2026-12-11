# 角色造型、任意刷新率渲染与播放节奏

## 来源与目的

确立「大肥鱼」社区二创鲸鱼娘的视觉身份底线、109 段紧凑高画质素材打包管线、任意显示器刷新率（60/120/144/165/240/360Hz/VRR）下逐帧平滑新动作的 GPU 实时光流合成架构、无闪烁跨片过渡机制，以及逐动作与整体播放节奏契约。产品取舍优先级固定为：**角色与动画精致 > 动画数量 > 交互方式丰富**。

## 模块职责与边界

- **负责**：角色原貌与配色保护；109 段动画分类与紧凑容器 `assets/fatfish.pak` 契约；24fps 源片向自适应 VFR 关键帧 + 首轮 GPU 四层双向光流突发与 2 片段/48 MB LRU 缓存 + AVX2 分块合成与 `UpdateLayeredWindowIndirect` 局部脏矩形呈现；中蓝衬底无除法 Premultiplied 反解、内部安全区轻度 CAS 锐化与 16:9 画布缩放；三档自适应跨片过渡；播放速率计算与减弱动态行为。
- **不负责**：窗口透明穿透与 Z-Order 维护（见 [窗口交互、命中穿透、拖动与置顶层级](window-interaction-and-zorder.md)）、动作触发与状态机规则（见 [动作状态机、单槽队列与本机信号](behavior-and-local-signals.md)）。

## 视觉身份与紧凑素材管线

### 1. 角色身份与配色保护

- 源自 [PC2005-cloud/dsh-pet](https://github.com/PC2005-cloud/dsh-pet)（固定提交 `31aa345b11a18fc16d5fd35c42b8b9441071170e`），完整保留 109 个原始动画文件名及 14 个分类（玩耍 27、时节 21、小动作 18、吃什么 12、工作状态 6、余额动画演示 6、点击回应 5、移动 3、睡眠 3、对话 3、文字 2、观察 1、待机 1、拖动 1）。
- 严格保留蓝发（藏蓝暗部、中蓝发束、浅蓝高光）、鲸鳍耳、鲸鱼尾巴、蓝白女仆装与 Q 版比例。
- **色彩边界**：运行时绝不套用全画面色调滤镜；GPU 将源空间已连续预乘中蓝 `#587090` 的像素按精确 P010 MSB 范围还原并做无除法 Premultiplied 反解（`rawAlpha <= 6/255` 归零、`6/255 < rawAlpha <= 19/255` 采用 `smoothstep` 软膝过渡、`rawAlpha > 0.992` 钳为 `1.0`），确保直出与插值采样不再二次混入背景色；白蕾丝、肤色与不透明内部区域保持原色不做全局去白或改色，内部安全区（`a > 0.985` 且四邻域透明度 `> 0.985`）仅允许微幅亮度细节恢复/CAS 锐化（增幅限 `[-0.025, +0.025]`）。

### 2. 紧凑打包 `assets/fatfish.pak` 与重建来源说明

- **权威编码源**：上游 `PC2005-cloud/dsh-pet` 的 `dsh-pet/assets/webm/*.webm`（640×360 VP9/VP8-alpha、24fps，经显式 `-c:v libvpx-vp9` / `libvpx` 解出真 `yuva420p` 直线 RGBA）是 109 段动画的唯一权威编码源。仓内保留 [ASSET_LICENSE.md](../../ASSET_LICENSE.md)、[assets/manifest.json](../../assets/manifest.json) 与打包工具 [tools/build_compact_pak.py](../../tools/build_compact_pak.py)、[tools/trim_pak_budget.py](../../tools/trim_pak_budget.py)。注：[assets/manifest.json](../../assets/manifest.json) 条目内部分 `file` / `fps` / `interpolationSourceFile` 字段系历史元数据兼容保留，实际打包读取 `id`、`sourceFile`、`playbackRate` 与 `category`。
- **运行态单容器 `assets/fatfish.pak`（安全目标 ≤ 11.50 MB，硬上限 ≤ 11.85 MB，十进制 `/ 10^6`）**：
  1. **逐片 Tight-Crop ROI 裁剪（8px 源对齐 → 16px 虚拟映射）**：在 `640×360` 源空间按每段全帧 `alpha > 8` 的联合包围盒外扩 3px 并按 **8px** 对齐（最小 `64×64`，保 360px 满高动作零拉伸，消除平均约 64% 透明留白），严格 `2×` 映射为 `FFPAK001` 虚拟 `1280×720` **16px 对齐** `roiRect = (x/1280, y/720, w/1280, h/720)`，保证人物锚点与比例丝毫不偏。
  2. **源空间连续中蓝衬底 `#587090` 与 `1:1` 零重采样直出**：离线生成 `c_comp = kf_rgb * a01 + #587090 * (1 - a01)`；所有片段直接以 `640×360` 原生 ROI **`1:1` 直出编码**（跳过不必要上采样与 `bicubic` 负瓣渗漏），仅当非 `1:1` 缩放时 RGB 与 Alpha 共用 `bilinear (antialias=True)` 同核采样，运行时在 Shader 中按无除法公式精确反解为标准 Premultiplied RGBA。
  3. **自适应 VFR + RIFE 4.25 全位移测速 + 1:1 双轨 AV1 MP4**：保留真 24fps 时间轴对应时间戳表，高速帧对（`local_p99 > 14.0` 或 `local_mad > 3.5`）强设 `max_gap = 1`；全帧对统一以 RIFE 4.25 全位移（`flow[2:4] - flow[:2]`，`i1 - i0 == 1` 强设 `timestep = 0.5`）经前景归一化 `3×3` 池化测定 `motionRadius`，`FLAG_STATIC_PAIR` 按 360p 全位移 `p95 < 1.2` 判定。全片保持全画布等效 `640×360`，文字与核心 8 片段（`CORE_TEXT_IDS`）下调初始 CRF（RGB `56`、Alpha `42`，全片 Alpha 质检最多 8 轮步进 `-3` 下探至底线 `26`；预算裁剪由 [tools/trim_pak_budget.py](../../tools/trim_pak_budget.py) 按高 `pm_psnr` 裕度优先压缩非核心片）配合运行时内部 CAS 锐化保真文字笔画；RGB 轨（10-bit `yuv420p10le` SVT-AV1，禁用 `enable-tf`）与 `1:1` 同分辨率 Alpha 轨（8-bit `yuv420p` SVT-AV1，禁用 `enable-tf` / `enable-overlays` / `enable-restoration`）封装进单双轨 MP4，由 Windows Media Foundation `IMFSourceReader` + `av1C` `high_bitdepth` 三级防错配识别 + D3D11VA 硬解直出 `P010` / `NV12` 显存纹理（实测 109 段容器 `11,448,688` 字节 / `11.449 MB`、`15,946` 关键帧）。
  4. **离线 RIFE 4.25 防伪影元数据 + 预存包围盒 + 跨片矩阵**：每关键帧对附带 `visualBounds`（`uint16[4]`，运行时零回读）、`motionRadius`、`flowModeFlags`（静帧/常规/刚体文字保护/突变熔断）与 `rigidBox`（文字及魔方等刚性道具保护框），以及 `109×109` 量化首尾姿态距离矩阵（约 6 KB）。

## 任意刷新率 GPU 光流合成、无缝换片与节奏契约

### 1. 混合作业突发缓存（GPU Burst + AVX2 + ULW 局部脏矩形）与任意刷新率时钟

- 主循环严格由 Windows `DCompositionWaitForCompositorClock`（回退显示器 VBlank 间隔等待，零轮询忙等）驱动，结合 `WM_DISPLAYCHANGE` 实时刷新目标显示频率，适配 `60/120/144/165/240/360Hz` 与 VRR 显示器；连续相位公式：
  $$\phi_n = \phi_{n-1} + \Delta\tau_n \cdot f_{\text{vfr}}(k) \cdot R_{\text{overall}} \cdot R_{\text{clip}}$$
- **Pass 1 GPU 突发解码与光流提取**：首次播放某片段时，由 `IMFSourceReader` + D3D11VA 经 `av1C` `high_bitdepth` 三级防错配绑定解码关键帧并运行 **GPU 四层金字塔双向光流 Compute Shader**（`CS_UnpackFrame` 按 `u_rgbW - 1.0` 独立钳位 4:2:0 色度底边防止 8px 对齐纹理渗噪、`refineOneWayLK` 仅在精细层启用零流竞争、`CS_DownsampleGuide` / `CS_FlowPyramidLevel` / `CS_FlowBilateralFilter`）及 `PS_InterpolateComposite`（无二次乘 `c.a` 与 `> 0.985` 安全区轻度 CAS 锐化）；导出 CPU ROI 瓦片流时同步执行：
  1. **全量 `sad0` 预计算、正反分向校验与静止别名拒绝**：`sad0` 对全前景瓦片预计算并取消全局熔断摧毁；对 `v01`（`modeHint=1`）与 `v10`（`modeHint=2`）及对称中点同步评分，放宽非一致遮挡瓦片 `r < 0.68` 并通过端点静止检测（`sadEnd <= 220 && sadEnd * 4 < sad0`）剔除均匀色块别名误匹配，随后经 `3` 轮 `5×5` ICM、孤立 `fgNbrCount == 0` 保留与薄细节 `±3` 格迁移恢复。
  2. **分数步进轨迹中点 Splat 与前景叠层门禁**：沿轨迹分数步进 `frac = s / (steps + 1)`（`steps <= 12`）精准填充过渡 `!tileFg` 槽与经 `sFly * 100 < sad0 * 72` 验真的已改变重合槽，严格钳制于 `[minFgTx..maxFgTx]`。
  3. **瓦片边界保形与遮挡去鬼影合成（`renderSmoothFlowTile8`）**：水平与垂直方向均对 `> 2px` 零背景跳变及 `> 10px` 运动断崖保持本地流；在 `(a0 > 120 && a1 < 24)` / `(a1 > 120 && a0 < 24)` 的空洞遮挡边消除半透明残影环，并对 `aMax > 1` 弱边清零且在无 Morph 切段时并集快照旧 ROI（`morphUnionWin`）彻底清零。
- **Pass 2+ 零 GPU 驱动常驻唤醒（< 0.1% CPU 核心机制）**：循环/复播阶段完全绕开持续 DXGI SwapChain 提交，每个 VBlank 仅运行 CPUID 检测的 **AVX2 8 像素连续块光流合成**（不支 AVX2 时自动回退标量路径）并通过 `UpdateLayeredWindowIndirect`（`pptDst = nullptr`、`prcDirty` 仅覆盖当帧活动矩形、`SourceConstantAlpha` 承载全局不透明度）写入透明桌面。
- **物理变化率自适应 VBlank 分频与静态跳过**：静态区间（`dirtyTileCount ≤ 3` 且无 Splat/弱边脏区）跳过冗余 GDI 提交；极微幅呼吸/休眠（`dirtyTilePct ≤ 25%` 或 `≤ 45%`）在 ≥90Hz 显示器平滑分频至 `40–60 FPS`；动作段保持 `1:1` 物理刷新率逐帧呈现全新平滑动作。
- **`#hint` 轻提示层**：在 2.4s/6s 提示窗口期内由 `ID2D1DCRenderTarget` + DirectWrite 离线栅格化后于 RAM 中 Alpha-Over 合成进 DIB，平时零纹理、零计算。
- **渲染暂停与节能休眠**：系统锁屏（`sessionLocked`）、挂起、用户设置不透明度 `0%` 或减弱动态待机静帧时，停止渲染与 GDI 更新并进入内核事件等待；恢复后从原时间轴位置无缝续播。

### 2. 三档自适应跨片过渡与设备容错

- **三档自适应跨片过渡**：每次动作切换捕获当前可见画布快照 `morphFullCanvas`（结束后立即释放缓冲）并查 `109×109` 姿态距离矩阵：`MAD < 14` 采用 `160ms` 缓动渐变过渡；`14 ≤ MAD ≤ 32` 采用 `110ms` 过渡；`MAD > 32` 采用 `80ms` 快速交叉溶解。
- **防卡死边界与播放容错**：单调高精度时钟（QPC）精确推进相位并在关键帧越界时顺序解码 1 帧前置槽；若首帧打开或解码失败，自动触发 `onClipFailed` 提示 6 秒并切下一有效片段，同时记录 `d3d-init-failed` 边界日志。

### 3. 播放节奏体系与减弱动态

- 实际播放速率公式：`effectiveRate = overallPlaybackRate × clipCorrectionRate`。
- **整体速度**（`playbackRate`）：默认 `1.00×`，范围 `0.50×–2.00×`，步进 `0.05×`；修改即时作用于时钟推进系数，绝不中断或重播当前动作。
- **逐片校正**（[assets/manifest.json](../../assets/manifest.json)）：仅 `待机呼吸休闲` 与 `女仆屈膝礼仪` 设为 `2×`，其余 107 段保持 `1×`。「标准节奏 1×」按钮仅复位整体速度为 `1.00×` 并保留逐片校正。
- **减弱动态**：系统开启减弱动态（`SPI_GETCLIENTAREAANIMATION == 0`）时，自动待机停在可解码静帧；显式用户互动、菜单点播或新信号到达仍允许完整播完一次。

## 关键状态与取舍边界

- 若单段片段硬件解码失败，记录 `failedClips`、提示 6 秒并切下一有效片段；手动点播会临时清除该片段失败标记允许重试。
- D3D11 设备丢失（`DXGI_ERROR_DEVICE_REMOVED/RESET`）时，主渲染循环通过 `device->GetDeviceRemovedReason()` 自动检测并递增 `deviceLostCount`，安全释放资源、记录 `d3d-device-reset` 后自动重建初始化并保留当前片段与相位续播；`--verify-render` 离线验收同步走与桌面一致的生产级 AVX2/Scalar 光流合成路径。

## 可观察验收口径

1. 核对 [assets/manifest.json](../../assets/manifest.json) 共登记 109 段动画，且仅 `待机呼吸休闲` 与 `女仆屈膝礼仪` 的 `playbackRate` 为 `2`。
2. `assets/fatfish.pak` 经 109 段自动化画质体检满足 `pm_psnr >= 23.0 dB`、`pm_ssim >= 0.985`、粒子/常规透明泄漏与边缘 MAE 达标；关键动作渲染样本经 `--verify-render` 无边缘残影环或文字歪曲。
3. 运行态分发包（含 `Start.vbs`、`runtime/FatFishPet.exe`、`assets/fatfish.pak` 与设置/许可文件，十进制 `/ 10^6`）总体积 `≤ 14.00 MB`；稳态常驻系统总 CPU `< 0.10%`；`opacity=0%` 后暂停绘制与提交。

# 大肥鱼（FatFishPet）

<p align="center">
  <img src="assets/portrait.png" width="240" alt="大肥鱼鲸鱼娘预览">
</p>

基于 [PC2005-cloud/dsh-pet](https://github.com/PC2005-cloud/dsh-pet) 角色与 109 段动画素材打造的 **Windows 原生超轻量桌面宠物**。采用 C++20 / Win32 分层窗口 + 首轮 D3D11/Media Foundation AV1 硬件突发解码与四层光流 + AVX2 缓存合成架构，在 `60Hz / 120Hz / 144Hz / 240Hz+ / VRR` 任意显示器刷新率下逐帧呈现平滑新动作；完整运行分发包体积约 `12.2 MB`（其中 109 段双轨 AV1 动画容器 `assets/fatfish.pak` 仅 `11.45 MB`），稳态常驻系统总 CPU 低于 `0.1%`，完全离线运行。

> **许可与署名提示**：
> 本仓库原创 C++20/HLSL 与构建脚本采用 [FatFishPet Non-Commercial Source-Available License 1.0](LICENSE)（非商业源码可用），设置面板内嵌 `LixingComponents 0.3.0` 与 Microsoft WebView2 SDK 等第三方声明见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)；大肥鱼鲸鱼娘形象、109 段动画容器及衍生图标归属于社区二创 [PC2005-cloud/dsh-pet](https://github.com/PC2005-cloud/dsh-pet)（`@上善无形` / `@ZipZipPipe`），继续受 **`CC BY-NC-SA 4.0`** 约束，详见 [ASSET_LICENSE.md](ASSET_LICENSE.md)。本项目并非 DeepSeek 官方软件。

## 主要特性

- **极低开销与任意高刷平滑**：首次播片时通过 Media Foundation 解码双轨 10-bit RGB + 1:1 全分辨率 Alpha AV1 并提取 GPU 双向光流，复播由 AVX2 分块合成 + `UpdateLayeredWindowIndirect` 紧致脏矩形提交桌面，避开持续 DXGI SwapChain 导致的显卡驱动 CPU 底噪；静止与 `0%` 不透明度休眠近乎零唤醒。
- **109 段丰富动作与日常陪伴**：完整保留 109 段动画与 14 个分类，支持左击互动、双击喂白饭、滚轮吐泡泡、按住拖动与摇鼠标旋转、右键 105 段动作点播、三阶段睡觉锁，以及按系统声音（WASAPI Loopback 峰值）、本机 ChatGPT 输入区控件状态、前台应用类别、电源/显示器拓扑、2000–2060 农历节庆和负载阈值自动反应。
- **零侵入窗口与透明穿透**：无任务栏占位、绝不抢占前台焦点，按预存可见包围盒与 DIB 缓冲直读实现透明区域鼠标穿透；允许透明留白出屏、严格保持角色主体在工作区内，并在 `WS_EX_TOPMOST` 意外丢失或被普通窗口遮挡时低风暴自动复位。
- **按需 WebView2 设置面板与本机 HTTP 接口**：设置窗关闭即销毁（零常驻浏览器进程），支持点击穿透、不透明度、逻辑尺寸（`96–2048 px`）、整体速度（`0.50–2.00×`）、声音开关与可选登录自启；提供仅监听 `127.0.0.1` 的鉴权 HTTP 状态与点播接口（详见 [integration.md](integration.md)）。

## 快速上手（终用户推荐）

1. 前往 [GitHub Releases](https://github.com/Cormor/FatFishPet/releases) 下载 **`FatFishPet-v1.0.1-win-x64.zip`** 并解压到任意英文或中文目录；
2. 双击 `Start.vbs`（或 `Start.cmd`）启动大肥鱼，系统托盘出现小鲸鱼图标；
3. 右键角色或托盘图标即可喂饭、摸头、点播动作、调节尺寸透明度，或复制本机 HTTP 接入配置（重复运行 `Start.vbs` 或加 `--settings` 可直接打开设置窗）。

> 系统要求：Windows 10/11 (x64)，内置或系统已安装的 Microsoft Edge WebView2 Runtime（绝大多数 Win11 及已更新 Win10 均自带；缺失时自动降级为原生 Win32 轻量设置窗）。

## 从源码构建（开发者）

本仓库仅托管纯源码、构建脚本与轻量元数据；大型二进制产物 `runtime/FatFishPet.exe` 与 `assets/fatfish.pak` 不提交进 Git 历史。

### 环境准备
- Windows 10/11 (x64)
- Visual Studio 2022（或 Build Tools）含「使用 C++ 的桌面开发」（MSVC x64 + Windows 10/11 SDK）

### 步骤 1：编译原生程序
```bat
git clone https://github.com/Cormor/FatFishPet.git
cd FatFishPet
tools\build_native.bat
```
- 构建脚本会自动校验 `vendor\lixing-components\release.json` 内各文件 SHA-256，并在未设置 `%WV2INC%` 时通过 [tools/fetch_webview2_sdk.ps1](tools/fetch_webview2_sdk.ps1) 从 NuGet 官方源下载并校验锁定版本 `Microsoft.Web.WebView2 1.0.4370.26` 至 `build\webview2-sdk\`。
- 若本机已预装 Edge WebView2 SDK，也可先 `set WV2INC=<路径>`（支持平铺目录或官方 NuGet 解压目录）再运行 `tools\build_native.bat`。
- 编译输出位于 `runtime\FatFishPet.exe`。

### 步骤 2：获取或重建动画容器 `assets\fatfish.pak`
- **常规开发推荐**：直接从 [GitHub Releases](https://github.com/Cormor/FatFishPet/releases) 下载单独提供的 **`fatfish.pak`**（并核对 `fatfish.pak.sha256`），放到仓库的 `assets\fatfish.pak` 即可双击 `Start.vbs` 运行。
- **完全离线重编码重建（可选，高硬件门槛）**：
  1. 从 [PC2005-cloud/dsh-pet](https://github.com/PC2005-cloud/dsh-pet)（提交 `31aa345b11a18fc16d5fd35c42b8b9441071170e`）取得 `dsh-pet/assets/webm/` 下的 109 个透明 `.webm`；
  2. 准备 NVIDIA CUDA GPU、CUDA 版 PyTorch（依赖见 [tools/requirements-pak.txt](tools/requirements-pak.txt)）、Practical-RIFE 4.25（含 `IFNet_HDv3.py` 与 `flownet.pkl`）以及同时编入 `libvpx-vp9` 解码器与 `libsvtav1` 编码器的 `ffmpeg`；
  3. 运行 [tools/build_compact_pak.py](tools/build_compact_pak.py) 生成 `assets/fatfish.pak`（若需压进更紧的字节预算，可配合 [tools/trim_pak_budget.py](tools/trim_pak_budget.py)）。

## 离线渲染与契约验证

若需在不启动桌面常驻窗口、不修改本机配置与注册表的前提下检验打包素材、Shader 与 D3D11/AVX2 光流管线：

```bat
runtime\FatFishPet.exe --verify-render .\verify_out
runtime\FatFishPet.exe --verify-resize .\verify_resize.json
```

## 文档索引

模块级需求、用户体验（UE）、渲染参数与接口契约统一归口于 [docs/ue/README.md](docs/ue/README.md)：

- [角色造型、任意刷新率渲染与播放节奏](docs/ue/character-rendering-and-motion.md)（参考摘录：[design.md](design.md)）
- [窗口交互、命中穿透、拖动与置顶层级](docs/ue/window-interaction-and-zorder.md)
- [外观与操作设置面板及菜单](docs/ue/appearance-and-settings.md)
- [动作状态机、单槽队列与本机信号](docs/ue/behavior-and-local-signals.md)（参考摘录：[behavior.md](behavior.md)）
- [本机 HTTP 接口、ChatGPT 局部观察与诊断](docs/ue/local-api-and-chatgpt.md)（用户接入指南：[integration.md](integration.md)）

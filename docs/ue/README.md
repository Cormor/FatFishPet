# 大肥鱼（FatFishPet）模块级 UE 与契约文档

本目录是 **大肥鱼（FatFishPet）** 需求、用户体验（UE）、交互规则、视觉渲染规格与本机对外接口契约的唯一权威归口。根 [README.md](../../README.md) 直接链接本索引及各核心模块文档。

## 当前运行形态与版本基线

- **角色身份**：DeepSeek 社区二创蓝发鲸鱼娘（蓝发、鲸鳍耳、鲸鱼尾巴、蓝白女仆装；与 DeepSeek 官方无隶属关系），素材来源与署名约束见 [ASSET_LICENSE.md](../../ASSET_LICENSE.md)。
- **当前版本**：`1.0.0-native`（C++20 原生超轻量任意刷新率桌面版，版本定义于 [src/resources.rc](../../src/resources.rc) 与 [src/win/pet_window.cpp](../../src/win/pet_window.cpp)）。
- **启动入口**：`Start.vbs`（`Start.cmd` 委托 `wscript.exe Start.vbs` 启动，完整透传命令行参数；`cscript.exe //Nologo Start.vbs` 支持无弹窗脚本校验）。支持重复打开自动唤起设置面板，亦支持 `--settings` 启动参数。
- **运行时形态（单进程超轻量原生架构）**：
  - 唯一常驻进程：**原生 C++20 Win32 + 首轮 GPU 硬件突发解码光流 + AVX2 缓存合成 + Media Foundation 单执行体** `runtime/FatFishPet.exe`（内置专属图标 [assets/app.ico](../../assets/app.ico) 与 PE 版本信息，系统进程名显示为 `FatFishPet` / `大肥鱼 (FatFishPet)`，全链路统一承载 `WS_EX_LAYERED` 分层局部脏矩形合成、GPU 四层光流与 AVX2 任意刷新率插帧、Raw Input 与 `SWP_NOSIZE` 移动、Z-Order 自愈、WASAPI 系统声音事件、UIA 3.0 ChatGPT 局部观察、动作状态机与 `127.0.0.1` HTTP 服务）；
  - 按需设置窗口：**关闭即销毁的 Edge WebView2 宿主**（静态链接 `WebView2LoaderStatic.lib`，通过 `SetVirtualHostNameToFolderMapping` 映射 `https://fatfish.local/` 离线加载随包 `LixingComponents 0.3.0` 离线组件包，`tools/build_native.bat` 构建前自动核验 [vendor/lixing-components/release.json](../../vendor/lixing-components/release.json) SHA-256；`UserDataFolder` 固定于 `%LOCALAPPDATA%\FatFishPet\WebView2`，关闭设置窗后零浏览器常驻进程）；
  - 紧凑素材容器：`assets/fatfish.pak`（109 段 Tight-Crop ROI 10-bit RGB + 1:1 全分辨率 Alpha 双轨 AV1 流、源空间连续预乘衬底与离线 Practical-RIFE 4.25 防伪影元数据、预计算可见包围盒与 109×109 跨片姿态对齐矩阵；从 Release 分发包获取或通过 [tools/build_compact_pak.py](../../tools/build_compact_pak.py) 由上游 109 段透明 WebM 重建）。
- **技术架构选型说明**：
  - 本项目面向 Windows 桌面长期悬浮陪伴，设定了**运行分发包总体积 ≤ 14 MB（含可执行文件、109 段动画资产与 UI 资源）、常驻系统总 CPU < 0.1%、任意显示器刷新率（60/120/144/240Hz+）平滑动作输出**目标。实测持续提交 D3D11/D3D12 SwapChain 仅显卡驱动即存在 `1.09%–1.33%` CPU 固定底噪，而重型跨平台运行时会带来数十至上百 MB 基础包体，故采用「首轮 GPU 硬解/光流突发 + 2 片段/48 MB LRU 缓存 + AVX2 分块合成 + `UpdateLayeredWindowIndirect` 局部脏矩形」混合原生架构；设置面板使用离线随仓 `vendor/lixing-components` `0.3.0` 组件包。
- **共享配置与有界日志目录**：`%USERPROFILE%\.config\FatFishPet`（`settings.json` 与 `logs/YYYY-MM-DD.jsonl`），所有启动入口共用，可通过 `/health.dataDir` 核验实际路径。

## 模块索引

| 模块文档 | 职责范围 | 核心源码 / 资源对应 |
| --- | --- | --- |
| [角色造型、任意刷新率渲染与播放节奏](character-rendering-and-motion.md) | 角色身份与配色底线、109 段 Tight-Crop ROI 双轨 AV1 打包（`fatfish.pak`）、首轮 GPU 硬解/光流突发 + 2 片段 LRU + AVX2/ULW 任意刷新率合成、三档跨片 Morphing、双层速率与减弱动态 | `src/renderer/*`、[tools/build_compact_pak.py](../../tools/build_compact_pak.py)、[assets/manifest.json](../../assets/manifest.json) |
| [窗口交互、命中穿透、拖动与置顶层级](window-interaction-and-zorder.md) | 无框透明无任务栏 `WS_EX_LAYERED` 主窗、零 GPU 回读 DIB Alpha 实时命中与点击穿透、同进程 Raw Input、6 DIP 拖动与 `SWP_NOSIZE` 移动、预存轮廓限位、`screen-saver` 防风暴置顶自愈与原生回归验收 | `src/win/*` |
| [外观与操作设置面板及菜单](appearance-and-settings.md) | 原生 Win32 右键/托盘菜单结构、按需创建/关窗即毁的 WebView2 设置窗口生命周期与就绪门禁、`LixingComponents 0.3.0` 控件映射（含可选登录启动）、参数实时联动与串行保存、恢复显示机制 | `src/ui/*`、[settings.html](../../settings.html)、[settings.js](../../settings.js)、[settings.css](../../settings.css)、`vendor/lixing-components/` |
| [动作状态机、单槽队列与本机信号](behavior-and-local-signals.md) | 单槽最新请求覆盖调度（消除空态回退垃圾排队）、睡眠三阶段锁与唤醒保护、余额 6 段思考变体、同进程 Raw Input/键鼠联合空闲/去壳防抖前台/原生 WASAPI 声控/剪贴板/电源显示器/节庆农历/10 秒负载采样 | `src/behavior/*`、`src/signals/*`、[behavior-rules.json](../../behavior-rules.json) |
| [本机 HTTP 接口、ChatGPT 局部观察与诊断](local-api-and-chatgpt.md) | `127.0.0.1:47839` WinSock2 本地 HTTP 契约（`/health`、`/state`、`/action`）与鉴权边界、状态来源优先级、原生 COM UIA 3.0 ChatGPT 输入区停止按钮局部观察、配置落盘与边沿有界日志 | `src/http/*`、[src/signals/chatgpt_uia.cpp](../../src/signals/chatgpt_uia.cpp)、[src/core/config_log.cpp](../../src/core/config_log.cpp) |

## 根目录参考文档说明

- [../../design.md](../../design.md)、[../../behavior.md](../../behavior.md)、[../../integration.md](../../integration.md)：为方便外部读者及程序右键菜单「打开接入说明」（直接打开根目录 `integration.md`）继续保留的入口摘要，权威细节统一以 `docs/ue/` 下对应模块文档为准。

## 维护与变更约定

- 变更角色外观、动作调度、窗口层级、设置项、本机信号或 HTTP 契约时，须同步维护对应 `docs/ue/*.md` 与代码实现，避免双源漂移。
- 涉及离线渲染与资产容器校验时，可执行 `runtime\FatFishPet.exe --verify-render <outDir>` 进行无窗口端到端自检。

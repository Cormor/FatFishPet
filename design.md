> [!IMPORTANT]
> **权威归口提示**：本项目的模块级需求、用户体验（UE）、交互与接口契约已统一归口至 [docs/ue/README.md](docs/ue/README.md)，本页对应内容已拆分并归口至 [角色造型、任意刷新率渲染与播放节奏](docs/ue/character-rendering-and-motion.md)、[窗口交互、命中穿透、拖动与置顶层级](docs/ue/window-interaction-and-zorder.md) 与 [外观与操作设置面板及菜单](docs/ue/appearance-and-settings.md)。

# 大肥鱼设计依据

[用户说明](README.md) · [动作与信号](behavior.md) · [素材署名与许可](ASSET_LICENSE.md)

## 角色与素材

大肥鱼沿用上游 [PC2005-cloud/dsh-pet](https://github.com/PC2005-cloud/dsh-pet)（固定提交 `31aa345b11a18fc16d5fd35c42b8b9441071170e`）的 DeepSeek 社区二创鲸鱼娘。设计以原版透明 WebM 画面为准，保留鲸鳍耳、鲸尾、蓝白女仆装，以及藏蓝暗部、中蓝发束和浅蓝高光。原版透明 WebM 是人物画面和透明轮廓的权威源，[portrait.png](assets/portrait.png) 是首帧预览，[app.ico](assets/app.ico) 为角色主题应用图标。

## 紧凑素材容器与渲染管线

- [紧凑打包脚本](tools/build_compact_pak.py)直接从上游 `assets/webm/*.webm` 在 `640×360` 源空间按 8px 对齐紧密裁剪 Tight-Crop ROI（映射为 `FFPAK001` 虚拟 `1280×720` 16px 对齐坐标），全片以 `1:1` 原分辨率直出编码（核心文字 8 段降低初始 CRF 至 `56/42`，全片 Alpha 重试下探至 `26` 保真边缘与抑泄漏；预算裁剪通过 [tools/trim_pak_budget.py](tools/trim_pak_budget.py) 按高 PSNR 裕度优先压缩），源空间 `#587090` 连续预乘衬底与高速段 `max_gap = 1` + RIFE 4.25 全位移测速，连同 10-bit AV1 RGB 轨与 8-bit `1:1` 全分辨率 AV1 Alpha 轨编码封装进 `assets/fatfish.pak`（实测 `11,448,688` 字节 / `11.449 MB`、`15,946` 关键帧，附带预计算可见包围盒与 `109×109` 首尾姿态 MAD 矩阵）。
- 运行时渲染架构：原生 C++20 `FatFishPet.exe` 在首次播放片段时经 Media Foundation 解码 + GPU 四层光流 Compute Shader 写入 `2 片段 / 48 MB` LRU 缓存后关闭解码器；复播及逐帧插值完全通过 AVX2 连续图块合成 + `UpdateLayeredWindowIndirect` 紧致脏矩形在 `DCompositionWaitForCompositorClock` 物理显示时钟上执行（实时平滑且稳态系统总 CPU `< 0.1%`）。

## 渲染、拖动和输入

- 每一物理显示时钟沿 QPC 单调时钟平滑推进 $\phi_n$，不依赖外部补帧运行时。点击与悬停命中直接从当前合成本机 DIB 缓冲直接读取透明 Alpha（零 GPU 回读），透明区自动切换 `WS_EX_TRANSPARENT`。
- 鼠标移动至少 6 DIP 开始拖动，进入拖动后即使回到原点也不生成点击。位置更新在主窗线程直接对固定 HWND 执行 `SetWindowPos(... | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER)`，屏幕四侧依据 `MONITORINFO.rcWork` 与 `assets/fatfish.pak` 预存 `visibleBounds` 限位，透明留白可出屏。

## 外观与操作

- 主窗口扩展样式采用 `WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED`（不在任务栏占位、绝不抢占前台焦点），右键与托盘共用原生 Win32 菜单。设置窗口使用按需创建、关闭即毁的 Edge WebView2 宿主，离线映射加载随包 `vendor/lixing-components/`，就绪门禁与关闭原子落盘保证零白屏与零浏览器常驻残留。

### 窗口层级

- 桌宠主窗创建时置入 `screen-saver` 等级，监听低风暴桌面窗口事件（禁用全局 `LOCATIONCHANGE`/`HIDE`），短路过滤双条件（`WS_EX_TOPMOST` 标志丢失或可见相交普通窗口排在桌宠前 `ordinary-window-above`），通过 `SWP_NOACTIVATE` 自动无打扰修复并复核原生 Z-Order 读回。

### 共享组件版本

设置页从 `vendor/lixing-components` 加载令牌、组件样式和运行脚本（`components.js`），C19 开关由 `LixingComponents.Switch` 接管。该目录随应用交付，当前锁定 `LixingComponents 0.3.0`，[发行清单](vendor/lixing-components/release.json) 记录组件定义及各文件的 SHA-256（构建期由 `tools/build_native.bat` 自动校验）。

## 播放节奏

播放速率由整体速度乘以 [素材清单](assets/manifest.json) 的逐片校正值。整体速度默认 `1×`，范围 `0.50–2.00×`、步进 `0.05×`。「标准节奏 1×」将整体速度设为 `1×`，保留片段校正。只有 `待机呼吸休闲` 和 `女仆屈膝礼仪` 采用逐片 `2×`，其余 107 段保持 `1×`。减弱动态效果时，自动待机停在可解码画面，显式动作仍按规则执行。

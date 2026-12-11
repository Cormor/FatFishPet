# 角色与动画素材署名及许可说明

FatFishPet 中的角色形象与 109 段动画源自上游开源社区项目，受原画师与上游作者的非商业署名及相同方式共享许可保护。

## 1. 上游来源与原作者署名（CC BY-NC-SA 4.0 必备要素）

- **上游动画仓库**：[PC2005-cloud/dsh-pet](https://github.com/PC2005-cloud/dsh-pet)，取自固定提交 `31aa345b11a18fc16d5fd35c42b8b9441071170e` 下 `dsh-pet/assets/webm/` 的 109 个透明 WebM 动画，完整保留原始动作命名与 [assets/manifest.json](assets/manifest.json) 14 个分类体系。
- **角色原型「溟月」**：B 站 [@上善无形](https://space.bilibili.com/4456176)。
- **DeepSeek 版女仆鲸鱼娘设计**：B 站 [@ZipZipPipe](https://space.bilibili.com/4168597)（[角色公开声明原文](https://www.bilibili.com/opus/1247156596114456581)：「大肥鱼是遵守 CC BY-NC-SA 4.0 协议的形象，不可以以任何形式商业化。若您非常喜爱该形象，希望其拥有实体，您可以自行定制。」）。
- **适用协议**：[知识共享 署名-非商业性使用-相同方式共享 4.0 国际（CC BY-NC-SA 4.0）](https://creativecommons.org/licenses/by-nc-sa/4.0/deed.zh-hans)。
- **第三方声明**：DeepSeek 及其他第三方名称与标志归相应权利方所有；本项目并非 DeepSeek 官方桌面宠物。

## 2. 本仓库对原素材所做的修改

1. **`assets/fatfish.pak`（派生动画容器，约 `11.45 MB`，通过 GitHub Releases 分发或自行重建）**：
   - 将上游 109 段 `640×360` 24fps VP9/VP8-alpha WebM 通过 `-c:v libvpx-vp9` / `libvpx` 解出真实直线 RGBA；
   - 按各片段全部帧 `alpha > 8` 的联合包围盒外扩 3px 并 8px 对齐紧密裁剪（Tight-Crop ROI，消除平均约 64% 透明留白），保持原始造型、深藏蓝/中蓝/浅蓝发色层次与边缘轮廓不做全局改色；
   - 在源空间预乘中灰蓝衬底 `#587090` 抑制缩采样渗色，并以 SVT-AV1 10-bit RGB 轨 + 8-bit 1:1 全分辨率 Alpha 轨双轨编码写入自定义 `FFPAK001` 容器，附带预计算可见包围盒、Practical-RIFE 4.25 运动阈值元数据与 109×109 跨片姿态距离矩阵（重构脚本见 [tools/build_compact_pak.py](tools/build_compact_pak.py)）。
2. **[assets/portrait.png](assets/portrait.png)**：由上游待机视频首帧提取的静态预览图。
3. **[assets/app.ico](assets/app.ico)**：基于大肥鱼鲸鱼娘角色主题绘制的 Windows 应用与系统托盘图标。

## 3. 相同方式共享（ShareAlike）范围声明

上述派生角色与动画资产（Release 分发中的 `assets/fatfish.pak`，以及仓库内的 [assets/portrait.png](assets/portrait.png) 与 [assets/app.ico](assets/app.ico)）继续整体适用 **`CC BY-NC-SA 4.0`**（署名、非商业性使用、相同方式共享），**不受根目录 [LICENSE](LICENSE) 自定义源码许可条款覆盖或附加额外限制**；根目录 [LICENSE](LICENSE) 仅覆盖原创 C++20/HLSL 程序代码、打包工具源码与文档。任何基于这些角色资产的再分发与二创须同步保留上述原作者署名、上游仓库链接 `<https://github.com/PC2005-cloud/dsh-pet>` 与 `CC BY-NC-SA 4.0` 协议。

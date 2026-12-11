# 第三方组件、上游出处与许可说明

根目录 [LICENSE](LICENSE) 仅适用于 FatFishPet 原创 C++20/HLSL 源码、构建脚本与文档；下述第三方组件及派生素材各自适用自身许可证（角色与动画资产另见 [ASSET_LICENSE.md](ASSET_LICENSE.md)）。

## 1. 随仓库或随 Release 分发包提供的第三方组件

| 组件 | 用途与包含形式 | 许可证 |
| --- | --- | --- |
| `Microsoft.Web.WebView2` (`1.0.4370.26`) | 设置面板按需宿主。构建期从 NuGet 校验下载，静态链接 `WebView2LoaderStatic.lib` 进入 `FatFishPet.exe` | BSD 3-Clause（全文见下） |
| `PC2005-cloud/dsh-pet` (`31aa345b11a18fc16d5fd35c42b8b9441071170e`) | 上游项目：[github.com/PC2005-cloud/dsh-pet](https://github.com/PC2005-cloud/dsh-pet)。`assets/manifest.json` 分类、动作命名与元数据结构源自上游，109 段动画资产授权另见 [ASSET_LICENSE.md](ASSET_LICENSE.md) | MIT License（代码与清单配置，全文见下） |
| `vendor/lixing-components/` (`0.3.0`) | 设置页面离线 UI 令牌与开关控件（`release.json` 为移除内部构建仓元数据的离线校验快照，源码/说明原样保留） | SimRacingOverlay Non-Commercial Source-Available License 1.0（全文见 [vendor/lixing-components/NOTICE.txt](vendor/lixing-components/NOTICE.txt)） |
| Howard Hinnant `civil_from_days` 算法 | [src/behavior/behavior_engine.cpp](src/behavior/behavior_engine.cpp) 内公历年月日反算逻辑 | Public Domain（Howards Hinnant Date Algorithms） |

### 1.1 Microsoft.Web.WebView2 (`1.0.4370.26`) — BSD 3-Clause License

```text
Copyright (C) Microsoft Corporation. All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are
met:

   * Redistributions of source code must retain the above copyright
notice, this list of conditions and the following disclaimer.
   * Redistributions in binary form must reproduce the above
copyright notice, this list of conditions and the following disclaimer
in the documentation and/or other materials provided with the
distribution.
   * The name of Microsoft Corporation, or the names of its contributors 
may not be used to endorse or promote products derived from this
software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
"AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
LIMITED TO THE WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
```

### 1.2 PC2005-cloud/dsh-pet — MIT License

```text
MIT License

Copyright (c) 2026 PC2005-cloud

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## 2. 仅开发者自行离线重建动画容器时准备的外部工具（不随仓库或 Release 分发）

运行 [tools/build_compact_pak.py](tools/build_compact_pak.py) 从原始 WebM 重新编码打包 `assets/fatfish.pak` 时，需由开发者自行在本地准备以下外部软件（均不随本仓库或二进制 Release 包提供）：

- **PyTorch（CUDA 版）与 NumPy**：受 PyTorch BSD-3-Clause / NumPy BSD 许可约束；
- **Practical-RIFE 4.25**（`IFNet_HDv3.py` 与权重）：MIT License；
- **FFmpeg**（须含 `libvpx-vp9` 解码器与 `libsvtav1` 编码器）：依实际编译配置受 LGPL / GPL / BSD 等许可约束。

## 3. 离线非商业边界说明

FatFishPet 桌面运行态严格保持纯本地离线（无外网请求），且角色动画素材受 `CC BY-NC-SA 4.0` 非商业与相同方式共享协议约束，因此本仓库不内置任何联网自动更新器或支付/赞赏界面组件。

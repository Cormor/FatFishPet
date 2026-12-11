# 窗口交互、命中穿透、拖动与置顶层级

## 来源与目的

桌面宠物需要长期悬浮在普通工作窗口之上陪伴用户，同时做到透明空白区域绝不拦截下方操作、拖动时不因 Windows 分数缩放越拖越大、绝不抢占前台应用键盘焦点，并在 Windows 窗口层级发生异常滑落时以近零 CPU 开销自动自愈。

## 模块职责与边界

- **负责**：无框透明无任务栏 `WS_EX_LAYERED` 主窗属性；零 GPU 回读的实时 DIB Alpha 命中与点击穿透切换；同进程 Raw Input 统一鼠标事件链路；6 DIP 拖动防误触、预存可见轮廓贴边限位与 `SWP_NOSIZE` 原生移动；低风暴 `screen-saver` 置顶层级监测、自动纠正与原生回归验收口径。
- **不负责**：设置窗口 UI 控件与参数校验（见 [外观与操作设置面板及菜单](appearance-and-settings.md)）、动作内容选择（见 [动作状态机、单槽队列与本机信号](behavior-and-local-signals.md)）。

## 交互与窗口契约

### 1. 主窗口基础属性

- 创建参数：原生 Win32 顶层无框窗口，扩展样式 `WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED`；常规动画帧通过渲染线程 `UpdateLayeredWindowIndirect`（`pptDst = nullptr` 不干扰拖动 `SetWindowPos`，紧致脏矩形 `prcDirty` 与预乘 `AC_SRC_ALPHA`）合成到桌面；仅当窗口大小、工作区限位位置或 DPI 变化时，由 UI 主线程经 `WM_APP_COMMIT_RESIZE_FRAME` 在单次 `UpdateLayeredWindowIndirect(pptDst, psize)` 中原子提交目标坐标与新尺寸位图（进入拖动态时自动忽略未落地缩放坐标），彻底消除跨线程尺寸回退与死锁。
- **绝不占任务栏、绝不抢焦点**：主窗与设置窗均不在 Windows 任务栏显示按钮；主窗首显与恢复均使用 `ShowWindow(hwnd, SW_SHOWNOACTIVATE)`，确保前台工作窗口继续接收键盘输入。
- **单实例与离线隔离**：采用唯一命名互斥体 `Local\FatFishPet.SingleInstance` 与隐式唤醒消息唤出设置窗；主程序保持纯离线本地运行，不连接任何外网。

### 2. 零 GPU 回读实时 Alpha 透明命中、点击穿透与同进程 Raw Input 链路

- **统一坐标源**：主线程消息窗口注册 Windows Raw Input 鼠标设备（`RIDEV_INPUTSINK`），`WM_INPUT` 直接入主窗消息循环，指针移动时更新归一化画布探针并判定命中，通过 `RI_MOUSE_LEFT_BUTTON_UP` 兜底拖动释放（防 UAC/提权窗抢占造成粘连）。
- **零回读像素级 Alpha 命中与轮廓**：
  - **可见轮廓 `visibleRegion`**：直接从 `assets/fatfish.pak` 预存的每关键帧 `uint16[4]` 包围盒表按当前相位 $t$ 线性插值取保守并集，**0 字节 GPU 回读**；
  - **像素级 Alpha 命中**：当 `!clickThrough` 且指针位于当前窗口画布内时，渲染线程在合成本帧 `ulwBits` DIB 内存缓冲后**直接读取鼠标对应像素 Alpha 字节**（`alpha > 32` 判定实体，零 D3D Staging 回读等待）；指针在透明区或窗外时切换 `WS_EX_TRANSPARENT` 放行给下层窗口（不使用额外全局鼠标钩子）。
- **整鱼点击穿透**：开启 `clickThrough` 后整个窗口保持 `WS_EX_TRANSPARENT` 并通知呈现状态；可通过系统托盘菜单、托盘双击「恢复显示和操作」或再次启动 `Start.vbs` 打开设置面板关闭穿透。

### 3. 直接交互手势与拖动移动契约

- **基础手势**（人物不透明区域）：
  - 单击（按下 `< 600ms` 且位移 `< 6 DIP`，230ms 双击消歧）：常态触发随机互动回应（`pet`），睡眠态唤醒（`wake`）；
  - 双击：喂白饭（`feed`）；
  - 滚轮：吐泡泡（`bubbles`，1200ms 冷却）；
  - 右键：弹出 Win32 原生上下文菜单；
  - 按住拖动：移动至少 `6 DIP` 才进入拖动状态（`drag.active = true`），进入拖动后即使回到起点也不再误触发单击/摸头。
- **原生只移动（防分数缩放膨胀）**：
  - 进程 Manifest 声明 `PerMonitorAwareV2`。常规拖动与非缩放位移直接在主窗线程对固定 HWND 执行 `SetWindowPos(hwnd, nullptr, physX, physY, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER)` 物理像素一步到位；缩放或跨 DPI 尺寸重算则由 UI 线程通过 `UpdateLayeredWindowIndirect(pptDst, psize)` 将新像素与锚点位移在单帧原子落地，不在缩放前先行用 `SetWindowPos` 改尺寸。
  - 拖动起止分别记录原生 `GetWindowRect` / `GetClientRect` 物理坐标与尺寸；松手后把实际位移送入行为引擎（用于决定左转奔跑、螃蟹走路、踏步或悬空反馈）并防抖持久化新逻辑坐标到 `settings.json`。
- **按可见轮廓限位与规范锚点**：屏幕四侧边界依据目标显示器的 `MONITORINFO.rcWork` 与当前 `visibleRegion` 计算，允许透明留白出屏、确保人物本体始终留在工作区内。缩放与 `WM_DPICHANGED`（优先取 `HIWORD(wParam)`）围绕规范舞台中心 `(0.50, 0.55)`（会话期 `double` 锚点，不被工作区限位覆写）重算，不回写污染 `settings.size`；跨 DPI 拖放结束（`WM_LBUTTONUP` / `WM_CAPTURECHANGED`）、真实进入 `dragging_` 或单路径 `WM_DISPLAYCHANGE`（带 `!dragging_` 守卫）时重置缩放锚点后再限位归位。

### 4. 防风暴置顶层级监测与自愈契约

- **裁剪高开销事件源 + 150ms 合并去抖**：
  - 严禁订阅全桌面 `EVENT_OBJECT_LOCATIONCHANGE (0x800B)` 与 `EVENT_OBJECT_HIDE (0x8003)`。仅监听 `EVENT_SYSTEM_FOREGROUND (0x0003)`、`EVENT_SYSTEM_MOVESIZEEND (0x000B)`、`EVENT_OBJECT_UNCLOAKED (0x8018)` 及严格过滤 `objectId == OBJID_WINDOW && childId == 0` 的 `EVENT_OBJECT_SHOW (0x8002)` / `EVENT_OBJECT_REORDER (0x8004)`；
  - 主窗 `WM_STYLECHANGED(-20)` 忽略悬停穿透引起的 `WS_EX_TRANSPARENT` 位变化，仅在 `WS_EX_TOPMOST` 位丢失或 `WM_WINDOWPOSCHANGED` 时置脏标记并合并于 `150ms` 定时器，杜绝悬停→重扫自激环。
- **严格短路双条件核查**：
  1. 先查自身 `WS_EX_TOPMOST` 标志是否丢失（`topmost-lost`）；
  2. 沿 `GetWindow(pet, GW_HWNDPREV)` 遍历时，先依次以零成本 Win32 检查短路过滤：`!IsWindowVisible` → `WS_EX_TOPMOST != 0` → `IsIconic` → `!Intersects(petRect, otherRect)` → 本进程/空矩形，**仅对通过前 5 步的极少数真正重叠候选窗最后调用 `DwmGetWindowAttribute(DWMWA_CLOAKED)`**，判定 `ordinary-window-above`。
- **无打扰自愈**：命中上述两类异常且未处于锁屏/挂起/全透明状态时，以 `SWP_NOACTIVATE` 重置置顶（`HWND_NOTOPMOST` → `HWND_TOPMOST`）并复核原生读回确认 `ok`（带 `repairPending` 锁及连续 3 次失败 10s 退避防死循环）；绝不与其他真正置顶窗抢层。

## 关键状态与取舍边界

- 其他真正的系统置顶窗口允许覆盖大肥鱼，本程序不与其他置顶窗口死循环抢层。
- 仅在用户主动调整「大小」设置时修改 `settings.size` 并调整物理/DIP 大小，不将物理回读反写污染用户请求值。

## 可观察验收口径

1. 普通应用窗口与桌宠相交时，实读 HWND Z-Order、双窗原生 `WS_EX_TOPMOST` 标志及前台 HWND，确认桌宠位于普通窗口前且未抢占前台。
2. 独立执行两次 `SetWindowPos(HWND_BOTTOM, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE)` 人为制造失层，每次均须读回桌宠自动回到普通窗口前，日志出现对应的 `native-window-order` 异常与 `trigger: "repair", state: "ok"`，且前台 HWND 不变。
3. 单独验证 `ordinary-window-above` 能触发纠正并读回成功，前台 HWND 不变。
4. 验证托盘「恢复显示和操作」或双击托盘能关闭穿透、恢复 `100%` 不透明度、将角色拉回屏内并触发层级读回。
5. 跨高 DPI / 分数缩放反复拖动后，日志无 `native-drag-size-change`，且窗口物理宽高维持不变、`requestedSize` 零漂移；拖动命令维持 `SWP_NOZORDER`。

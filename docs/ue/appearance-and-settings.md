# 外观与操作设置面板及菜单

## 来源与目的

大肥鱼主窗口保持纯净无装饰、不占任务栏，所有日常互动、动作点播、视觉尺寸/透明度/速度调节、点击穿透切换、可选登录启动与故障恢复均通过「Win32 原生右键/托盘菜单」与「按需创建、关窗即毁的 Edge WebView2 设置窗口」承载，提供即时预览、可靠保存、零白屏打开与常驻零浏览器进程开销体验。

## 模块职责与边界

- **负责**：原生右键与系统托盘菜单项布局与状态反馈；按需 WebView2 设置窗口生命周期、就绪门禁与关闭销毁释放策略；`LixingComponents 0.3.0` 控件映射、参数校验、即时预览、串行落盘、可选登录启动与恢复显示机制。
- **不负责**：底层 D3D11/光流渲染（见 [角色造型、任意刷新率渲染与播放节奏](character-rendering-and-motion.md)）、HTTP 状态接口（见 [本机 HTTP 接口、ChatGPT 局部观察与诊断](local-api-and-chatgpt.md)）。

## 界面结构、控件选型与交互路径

### 1. 系统托盘与原生右键菜单

- **托盘图标**：使用内嵌 [assets/app.ico](../../assets/app.ico) 小鲸鱼图标，提示文字「大肥鱼 · 右键喂鱼，双击找回」，监听 `TaskbarCreated` 消息在 Explorer 重启后自动重注册。单击或右键弹出完整菜单，双击直接执行「恢复显示和操作」。
- **菜单结构**（右键鱼身与点击托盘共用原生 `CreatePopupMenu()` + `TrackPopupMenuEx()`）：
  1. 身份标题（禁用）：`大肥鱼 · 蓝发鲸鱼娘`
  2. 常用互动：`喂一碗白饭`、`摸摸头`、`转一圈`（前 3 项睡眠时禁用）、`吐泡泡`、`睡一会儿` / `叫醒`
  3. `动作点播 · 105 段`（睡眠时禁用）：顶部可选展示 `最近播放`（最多 5 项，不改变原分组统计），下方按 [assets/manifest.json](../../assets/manifest.json) 顺序展开 12 个分类子菜单（排除「睡眠」「拖动」，保留含「余额动画演示」在内的其余 12 个分类）
  4. 当前播放状态行（禁用）：`动画：<clipId>`（加载中或错误时附 `· loading/error`）
  5. 外观与操作区：`外观与操作…`、`点击穿透`（复选）、`尺寸 · <size>`（单选预设 `小小鱼 320 / 大肥鱼 440 / 特大鱼 560 / 超大鱼 640` + `自定义尺寸…`）
  6. 声音区：`随系统播放声音进入说话动画`（复选）、声音状态行（禁用），以及声音不可用时动态显示的 `重新连接声音设备`
  7. 调试与状态区：`状态演示`（7 秒临时覆盖，支持 `发呆/聆听/思考/说话/睡觉/开心/疑惑`，会唤醒鱼且不触发自动余额动画）、当前状态行（禁用）、本机 HTTP 地址行（禁用）
  8. 维护区：`恢复显示和操作`、`复制接入配置`（复制 JSON 含 `url/token/authorization` 至剪贴板）、`打开接入说明`（调用 `ShellExecuteW` 打开根目录 [integration.md](../../integration.md)）、`退出`

### 2. 「外观与操作」设置窗口（按需 WebView2 宿主）

- **打开入口**：菜单「外观与操作…」、菜单「自定义尺寸…」、重复运行 `Start.vbs`（触发单实例唤起），或命令行带 `--settings` 启动。
- **窗口规格**：`480×640` DIP（最小 `360×500` DIP），标题「大肥鱼 · 外观与操作」，无菜单栏、`WS_EX_TOPMOST | WS_EX_TOOLWINDOW`、初始隐藏 `SW_HIDE`，且自身始终保持不透明（不受角色不透明度影响）。
- **离线组件映射与阻塞外网**：[tools/build_native.bat](../../tools/build_native.bat) 在构建期核验 [vendor/lixing-components/release.json](../../vendor/lixing-components/release.json) 的 5 个文件 SHA-256；运行时设置窗通过 `SetVirtualHostNameToFolderMapping(L"fatfish.local", repoRoot_, COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_ALLOW)` 离线加载 [settings.html](../../settings.html)、[settings.js](../../settings.js)、[settings.css](../../settings.css) 与 `vendor/lixing-components/`（`LixingComponents 0.3.0`），`add_NavigationStarting` 严格拦截并取消一切非 `https://fatfish.local/` 导航。
- **WebView2 零污染与零常驻回收**：`UserDataFolder` 固定设在 `%LOCALAPPDATA%\FatFishPet\WebView2`（严禁建在程序运行目录内）；关闭设置窗口完成保存后，立即调用 `ICoreWebView2Controller::Close()` 并释放 `ICoreWebView2Environment` 引用，确保 `msedgewebview2.exe` 在数秒内彻底退出归零。若极少数精简系统缺失 WebView2 Runtime，自动降级至原生 Win32 轻量设置窗保证功能可用。

| 控件项 | 范围与步进 | 交互与校验契约 |
| --- | --- | --- |
| 整鱼点击穿透 | C19 开关 | 立即生效并同步回读宿主确认值；等待期间保留键盘焦点并临时禁用重复切换 |
| 不透明度 | `0–100%` 整数，步进 `1` | C07 滑杆与 C05 数字框双向同步；`0%` 提示「桌宠不可见，可从托盘恢复」并触发渲染暂停 |
| 大小 | `96–2048 px` 整数，步进 `1`（默认 `440`） | C07/C05 桌宠画布逻辑宽度，等比例缩放并围绕全 109 段实测标定的规范舞台中心 `(0.50, 0.55)`（会话期内锁定基准中心锚点，贴边限位不破坏原锚点、缩小自动回弹；真实拖动、显示拓扑变更、恢复或重启后重置）重算安全位置 |
| 整体速度 | `0.50–2.00×`，步进 `0.05×`（默认 `1.00×`） | C07/C05 + 「标准节奏 1×」C02 一键复位按钮；调速不重播当前动作 |
| 随系统播放声音 | C19 开关（同步托盘开关） | 实时启停原生 WASAPI 监听线程 |
| 登录时启动 | C19 开关（初始关闭） | 按设置写入或清理 `HKCU\Software\Microsoft\Windows\CurrentVersion\Run\FatFishPet`（无黑框调用 `wscript.exe //B "<repo>\Start.vbs"`） |
| 底部操作栏 | 状态文字 + 「恢复可操作」+「完成」 | 「恢复可操作」一次性关闭穿透、还原 `100%` 不透明度并将桌宠拉回屏内 |

### 3. 就绪显示门禁、关闭保存与消息鉴权

- **零白屏就绪门禁**：设置窗口创建时隐藏，加载 `settings.html` 并读取初值渲染完成后，由页面通过桥接 `window.petSettings.ready()` 通知宿主后才 `ShowWindow` + `SetForegroundWindow`；加载失败、导航超时或脚本报错直接销毁窗口、记录 `settings-window-error` 日志并弹出明确提示。
- **关闭前保存**：页面就绪后点击关闭按钮被拦截并通知页面执行串行保存队列，完成后回发 `close()` 真正关闭并释放 WebView2 实例；未就绪窗口允许直接关闭不卡死。
- **严格桥接隔离**：宿主仅允许从 `https://fatfish.local/` 虚拟源执行 `postMessage` 桥接调用，拦截外部 `http/https/ws/wss` 请求；字段更新经白名单强类型与范围校验后 `250ms` 防抖异步落盘，退出前同步原子写 `.tmp` 替换 `settings.json`。

## 关键状态与取舍边界

- 菜单「尺寸」预设仅覆盖 `320/440/560/640` 四个常用档位，任意其他合法整数尺寸在菜单中自动勾选「自定义尺寸…」并可点击进入设置面板微调。
- 修改设置采用 `250ms` 节流延迟落盘，应用退出前强制同步原子落盘，避免损坏 `settings.json`。
- 贴边回弹锚点仅在当前运行会话内保持有效；退出重启、`recoverDisplayAndControls()`、显示拓扑变更或真正拖动后按最新位置重新锚定。

## 可观察验收口径

1. 打开「外观与操作…」时无空白闪烁，页面直接展示与 `settings.json` 一致的初值；关闭设置窗后重启应用参数一致，且 5 秒内系统无残留 `msedgewebview2.exe`。
2. 在设置面板将不透明度拉至 `0%` 并开启「整鱼点击穿透」，点击「恢复可操作」（或双击托盘）后立即恢复 `100%` 不透明、关闭穿透且角色位于可见工作区内。
3. 在数值框输入越界值（如大小 `10` 或 `9999`）时显示行内错误提示，不污染已保存配置。
4. 重复双击 `Start.vbs` 或带 `--settings` 启动不产生第二常驻进程，直接唤出设置窗口；验证「登录时启动」开启写入注册表与关闭清理生效。

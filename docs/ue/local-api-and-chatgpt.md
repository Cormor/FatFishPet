# 本机 HTTP 接口、ChatGPT 局部观察与诊断

## 来源与目的

在不读取外部隐私内容、不开放外网监听的前提下，为本机 AI 工具与自定义适配器提供标准、可鉴权的 HTTP 状态与动作接口，同时内置零内存泄漏、只读输入区停止按钮的原生 COM UIA 3.0 本机 ChatGPT 生成状态观察器，并维持统一的用户配置目录与有界边沿诊断日志。

## 模块职责与边界

- **负责**：`127.0.0.1` WinSock2 本地 HTTP 服务（`GET /health`、`POST /state`、`POST /action`）的鉴权、校验、端口回退与状态优先级；原生 C++ COM `IUIAutomation8` ChatGPT 局部观察器的延迟绑定策略与隐私红线；`%USERPROFILE%\.config\FatFishPet\settings.json` 与 `logs/YYYY-MM-DD.jsonl` 的落盘与清理契约。
- **不负责**：动作内部选片与环境信号阈值（见 [动作状态机、单槽队列与本机信号](behavior-and-local-signals.md)）、设置面板 UI（见 [外观与操作设置面板及菜单](appearance-and-settings.md)）。

## 本机 HTTP 接口契约

### 1. 网络与安全边界

- **监听地址**：严格绑定 `127.0.0.1`，首次优先端口 `47839`；若被占用（`WSAEADDRINUSE`），自动向系统申请随机空闲端口并保存至 `settings.json`。实际地址与 64 位十六进制随机 `token` 通过右键菜单「复制接入配置」获取。
- **请求拦截**：独立 WinSock2 线程运行，仅接受 `127.0.0.1` 环回连接、`Host` 为 `127.0.0.1:<port>` 或 `localhost:<port>`、且**不含 `Origin` 请求头**的请求（防止浏览器网页跨站控制），否则返回 `403`。
- **鉴权与格式**：`POST` 接口须带 `Authorization: Bearer <token>`（恒定时间比对，失败返回 `401`），`Content-Type` 须为 `application/json`（可选 `; charset=utf-8`，否则 `415`），正文上限 `4096` 字节（超限 `413`）。读取与头部超时均为 `10000ms`（防慢速连接阻塞主线程）。

### 2. 端点定义

| 端点 | 鉴权 | 请求与响应语义 |
| --- | --- | --- |
| `GET /health` | 无需 | 返回 `ok`、`app`、`pid`、`version`（`1.0.0-native`）、`backend`、`dataDir`、`uptimeSec`、`state`、`stateSource`、`agentThinking`、`audioStatus`、`queued`、`chatgpt`、`behavior`、`zOrder`、`zOrderFixCount`、`audio`（`available/active/status`）、外观/窗口配置快照（`audioEnabled/size/requestedSize/opacity/playbackRate/clickThrough/alwaysOnTop/topmostLevel`、`settings`）、`clip` / `currentClip`（含 `id/generation/source/phase/durationSec/effectiveRate/currentKeyframe/totalKeyframes/interpT/presentedFrames/refreshHz` 与平均阶段耗时）及 `recentEvents`；**永不返回 `token`** |
| `POST /state` | Bearer | 设置有时限外部持续状态：`state` 须属于 `idle \| listening \| thinking \| speaking \| sleeping \| happy \| error`；`level` 可选 `0..1`；`ttlMs` 可选整数 `250..60000`（默认 `10000`）。到期自动回退，不永久卡死 |
| `POST /action` | Bearer | 触发单次动作：`feed`、`pet`、`roll`、`sleep`、`wake`、`bubbles` 或白名单 `clip:<原始素材名>`（见 [assets/manifest.json](../../assets/manifest.json)）。进入单槽最新请求队列；睡眠中除 `wake`/`sleep` 外不执行 |

### 3. 状态来源优先级

状态机快照严格按以下顺序裁定当前持续环境状态：
1. **用户主动睡眠锁**（`userSleeping` → `stateSource: 'sleep'`）；
2. **未过期的 HTTP 外部状态**（`external` → `stateSource: 'external'`；有效期内不被系统音量改写为 `speaking`）；
3. **本机 ChatGPT 生成中**（`chatgpt.available && chatgpt.state !== 'idle'` → `stateSource: 'chatgpt'`）；
4. **系统播放声音活跃**（`settings.audioEnabled && soundActive` → `stateSource: 'audio'`）；
5. **本机环境待机**（`stateSource: 'environment'`）。

## ChatGPT 原生 COM UIA 3.0 局部观察契约

- 在本机 `FatFishPet.exe` 的专用 MTA 后台线程中以原生 C++ `CUIAutomation8` 运行，随主进程生命周期结束。
- **延迟绑定与零全机快照**：不注册全桌面 `FocusChanged` 钩子，也不枚举系统所有进程；仅当系统前台切入 `ChatGPT.exe`（或启动检测已有 `ChatGPT.exe` 前台窗口）时才唤醒初始化并绑定该单进程局部事件，未运行 `ChatGPT.exe` 时 CPU `0.000%`、内存 `0 KB`。
- **单次批量查询与零泄漏**：使用 `IUIAutomationCacheRequest` 一次读取局部输入区 `Group`（`<= 32` 子节点）内按钮的 `ControlType`/`Name`/`IsEnabled`，全链路使用 `ComPtr` 与 RAII `SysFreeString` 确定性释放。**绝不轮询整棵会话树、绝不读取窗口标题、输入框文本、聊天正文或会话令牌**。
- **状态语义边界**：观察器仅区分 `thinking`（生成中）与 `idle`（空闲），通过 `/health.chatgpt` 暴露 `{ available, state, source: 'input-controls', reason }`；停止按钮消失既可能是回答完成也可能是用户取消，绝不据此伪称任务成功。

## 配置存储与有界边沿诊断契约

- **统一配置目录**：`%USERPROFILE%\.config\FatFishPet\settings.json`（`.tmp` 原子替换），保存 `size`、`opacity`、`playbackRate`、`clickThrough`、`x`、`y`、`audioEnabled`、`launchOnStartup`、`visualBounds`、`port`、`token`。
- **有界边沿日志轮转**：`%USERPROFILE%\.config\FatFishPet\logs/YYYY-MM-DD.jsonl`：
  - 仅记录启动、退出、窗口生命周期、层级异常修复、手动/外部/事件边沿触发、看门狗自愈与错误；自动待机循环切片记录在内存环形缓冲（最近 200 条），避免无意义循环刷爆磁盘挤掉故障证据；绝不记录音频帧、聊天内容、剪贴板正文、每帧音量或 `token`；
  - 单行截断 `4000` 字节；当日文件超过 `1 MiB` 时原子保留尾部约 `512 KiB` 完整行并继续追加；
  - 每次跨天写首条日志时清理超过 `30` 天的日志文件，且总大小超过 `30 MiB` 时按最旧顺序裁剪至 `<= 20 MiB`。

## 关键状态与取舍边界

- `currentClip.phase === 'playing'` 仅表示媒体片段已进入渲染呈现，不等价于桌面最终可见画面的视觉验收通过。

## 可观察验收口径

1. 请求 `GET http://127.0.0.1:<port>/health` 返回 `200` 且包含 `dataDir`、`version`、`currentClip`、`chatgpt` 与全部既定字段，响应体不包含 `token` 字段。
2. 携带 `Origin: http://example.com` 访问任意接口返回 `403`；错误或缺失 Bearer Token 访问 `POST /state` 返回 `401`；非 JSON 返回 `415`；超 `4096` 字节正文返回 `413`；慢连接 `10s` 超时关闭且不卡顿渲染与拖动。
3. 使用正确 Token 发送 `{"state":"thinking","ttlMs":2000}` 后 `/health.stateSource` 为 `external` 且 `state` 为 `thinking`，`2` 秒到期后自动恢复为当前实际环境/ChatGPT/声音状态。
4. 核查 `%USERPROFILE%\.config\FatFishPet\logs\` 日志文件不包含明文 `token` 或敏感正文。

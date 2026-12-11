> [!IMPORTANT]
> **权威归口提示**：本项目的模块级需求、用户体验（UE）与对外接口契约已统一归口至 [docs/ue/README.md](docs/ue/README.md)，本页对应的权威契约见 [本机 HTTP 接口、ChatGPT 局部观察与诊断](docs/ue/local-api-and-chatgpt.md)。因程序右键菜单「打开接入说明」直接打开本文件，故保留本页路径并保持关键参数与代码同步。

# 大肥鱼接入说明

大肥鱼在桌面显示一个透明的鲸鱼娘动画窗口。创建时采用高置顶级别，之后遵循系统窗口顺序。拖动鱼身可以换位置，透明空白区域把鼠标交给下面的窗口。右键鱼身或托盘图标可喂食、摸摸、翻滚、睡觉、调尺寸和切换声音响应；托盘中的“恢复显示和操作”关闭穿透、恢复完全显示并将鱼找回屏幕内。常用操作见 [用户说明](README.md)。

## 系统播放声音

默认读取 Windows 当前默认多媒体播放设备的瞬时峰值，约每秒 20 次。该信息只用来触发原版说话动画，不打开麦克风，不保存声音，也不识别文字。默认播放设备变更会自动重新绑定。

声音监听由进程内原生 `WASAPI Loopback + IAudioMeterInformation`（`src/signals/wasapi_meter.cpp`）完成。启动失败、设备不可用或读取中断时，菜单显示具体状态并停止本次监听；可用「重新连接声音设备」重开，也可关闭再打开声音响应。无活跃音频会话时自动零轮询休眠，程序退出时确定性释放 COM 资源。

## 接入其它 AI 或程序

本机 ChatGPT 生成/空闲已通过输入区控件事件接入；可用性在 `/health.chatgpt`。停止按钮只代表生成中，不能细分真实语音聆听/说话。独立 HTTP 状态接口仍供其他程序发送更精确的聆听、思考、说话等状态。

在右键菜单中选择“复制接入配置”，可获得实际地址和随机 token。配置只复制到本机剪贴板。token 保存在 `%USERPROFILE%\.config\FatFishPet\settings.json`，请只交给你信任的本机适配器。

| 接口 | 用途 | 鉴权 |
| --- | --- | --- |
| `GET /health` | 当前状态、声音、硬件指标与片段播放状态 | 不需要，不返回 token |
| `POST /state` | 设置有时限的动作状态 | `Authorization: Bearer <token>` |
| `POST /action` | 喂食、摸摸、翻滚等交互 | 同上 |

POST 需要 `Content-Type: application/json`（可加 `charset=utf-8`），正文最多 4096 字节。服务只监听 `127.0.0.1`，校验本机地址与 Host，拒绝带 Origin 的请求。它供本机程序调用；浏览器网页不能直接控制鱼。首次优先使用 `47839`；若端口已被占用，由系统分配一个空闲端口并保存到配置。实际地址以菜单“复制接入配置”为准，下方示例需采用该地址。

状态正文示例：

```json
{"state":"thinking","ttlMs":10000}
```

```json
{"state":"speaking","level":0.65,"ttlMs":2500}
```

`state` 可为 `idle`、`listening`、`thinking`、`speaking`、`sleeping`、`happy`、`error`。`level` 可选，范围为 0 到 1；省略时使用系统播放峰值，关闭声音响应时为 0。`ttlMs` 为 250 到 60000 的整数，默认 10000；持续任务应在有效期内刷新。有效期结束后按本机 ChatGPT 生成状态、系统声音或环境恢复，不会永久卡在旧外部状态。

动作正文示例：

```json
{"action":"feed"}
```

`action` 可为 `feed`（吃白饭）、`pet`（互动回应）、`roll`（转一圈）、`sleep`（睡觉）、`wake`（唤醒）、`bubbles`（泡泡）。也可传 `clip:原始素材名`，例如 `{"action":"clip:原地专心玩魔方"}`；素材名白名单见 [assets/manifest.json](assets/manifest.json)。动作进入最新请求队列，当前及已加载片段完整播放后，只执行最后一个等待请求；音频、环境和普通手动请求均按新旧覆盖等待位置。睡觉期间先唤醒再点播。

状态来源优先级：用户通过菜单或动作接口要求睡觉时保持睡觉，直到唤醒；其次为未过期 HTTP 外部状态，再次为本机 ChatGPT 生成中，然后为系统声音与环境。“状态演示”持续 7 秒，会临时替换外部状态并唤醒鱼，用来查看各个造型状态。

PowerShell 适配器示例，从菜单复制本机地址与 token 后填入变量：

```powershell
$petBaseUrl = '<菜单复制的实际 http://127.0.0.1:端口>'
$petToken = '<菜单复制的 token>'
$petHeaders = @{ Authorization = "Bearer $petToken" }
Invoke-RestMethod -Method Post -Uri "$petBaseUrl/state" `
  -Headers $petHeaders -ContentType 'application/json' `
  -Body '{"state":"thinking","ttlMs":10000}'
```

## 文件位置与运行范围

位置、尺寸、声音响应开关和接入 token 保存在 `%USERPROFILE%\.config\FatFishPet\settings.json`。`/health.dataDir` 提供当前实际路径。运行诊断保存在当前用户数据目录下的 `logs`；每天一份，单份最多 1 MiB，超过 30 天删除，整体超过 30 MiB 时清至约 20 MiB。记录启动、退出和故障，不记录声音、token 或每帧音量。程序完全离线，没有向外部服务器上传的功能。

源码目录只存程序和说明，运行配置使用独立的用户目录。程序使用单实例；重复打开会打开当前实例的设置面板。关闭窗口或点“退出”会结束状态接口、监听线程与音频会话。

## 动画播放回报与本机行为

- `/health` 的 `currentClip`（同 `clip` 字段）返回当前片段 `id`、`generation`、`source`、`phase`、`durationSec`、`effectiveRate`、`currentKeyframe`、`totalKeyframes`、`interpT`、`presentedFrames`、`refreshHz` 及阶段耗时统计；`phase` 区分 `loading`/`playing`/`ended`/`error`。
- `/health` 同时返回 `queued`（含待播 `id/source/reason/sequence` 或 `null`）、`behavior`（最新系统信号、日期环境与最近触发）与 `chatgpt`（控件观察状态）。完整触发规则见 [动作状态机、单槽队列与本机信号](docs/ue/behavior-and-local-signals.md)（索引摘要 [behavior.md](behavior.md)）。

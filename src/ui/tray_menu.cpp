#include "tray_menu.h"
#include "../core/common.h"

#include <shellapi.h>
#include <algorithm>
#include <vector>

namespace ff {

namespace {

constexpr UINT kCmdEat = 30001;
constexpr UINT kCmdPet = 30002;
constexpr UINT kCmdSpin = 30003;
constexpr UINT kCmdBubble = 30004;
constexpr UINT kCmdToggleSleep = 30005;

constexpr UINT kCmdOpenSettings = 30010;
constexpr UINT kCmdClickThrough = 30011;
constexpr UINT kCmdSize320 = 30012;
constexpr UINT kCmdSize440 = 30013;
constexpr UINT kCmdSize560 = 30014;
constexpr UINT kCmdSize640 = 30015;
constexpr UINT kCmdSizeCustom = 30016;

constexpr UINT kCmdAudioToggle = 30020;
constexpr UINT kCmdAudioReconnect = 30021;

constexpr UINT kCmdDemoBase = 30030;  // 7 demo states

constexpr UINT kCmdRecover = 30050;
constexpr UINT kCmdCopyConfig = 30051;
constexpr UINT kCmdOpenDoc = 30052;
constexpr UINT kCmdQuit = 30053;

constexpr UINT kCmdClipStart = 31000;

struct DemoItem {
    const wchar_t* label;
    const char* state;
};
constexpr DemoItem kDemoItems[] = {
    {L"发呆 (idle)", "idle"},
    {L"聆听 (listening)", "listening"},
    {L"思考 (thinking)", "thinking"},
    {L"说话 (speaking)", "speaking"},
    {L"睡觉 (sleeping)", "sleeping"},
    {L"开心 (happy)", "happy"},
    {L"疑惑 (confused)", "confused"},
};

}  // namespace

TrayAndContextMenu::~TrayAndContextMenu() {
    detachTray();
}

bool TrayAndContextMenu::attachTray(HWND hwnd, HICON icon, const std::wstring& tooltip) {
    detachTray();
    hwnd_ = hwnd;
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = hwnd_;
    nid.uID = trayId_;
    nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    nid.uCallbackMessage = WM_APP + 10;
    nid.hIcon = icon ? icon : LoadIconW(nullptr, IDI_APPLICATION);
    wcsncpy_s(nid.szTip, tooltip.c_str(), _TRUNCATE);
    if (!Shell_NotifyIconW(NIM_ADD, &nid)) return false;
    nid.uVersion = NOTIFYICON_VERSION_4;
    Shell_NotifyIconW(NIM_SETVERSION, &nid);
    trayAdded_ = true;
    return true;
}

void TrayAndContextMenu::updateTrayTooltip(const std::wstring& tooltip) {
    if (!trayAdded_ || !hwnd_) return;
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = hwnd_;
    nid.uID = trayId_;
    nid.uFlags = NIF_TIP | NIF_SHOWTIP;
    wcsncpy_s(nid.szTip, tooltip.c_str(), _TRUNCATE);
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

void TrayAndContextMenu::detachTray() {
    if (!trayAdded_ || !hwnd_) return;
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = hwnd_;
    nid.uID = trayId_;
    Shell_NotifyIconW(NIM_DELETE, &nid);
    trayAdded_ = false;
    hwnd_ = nullptr;
}

void TrayAndContextMenu::showContextMenu(
    HWND hwnd, POINT screenPt, const PakArchive& pak,
    const AppSettings& settings, const BehaviorEngine& behavior,
    const CurrentClipStatus& currClip, bool audioAvailable, const std::string& audioStatusText,
    uint16_t httpPort, const TrayMenuCallbacks& cb) {
    HMENU root = CreatePopupMenu();
    if (!root) return;

    std::vector<std::string> cmdClipIds;
    std::vector<HMENU> subMenus;
    const bool sleeping = behavior.isUserSleeping();
    const int64_t nowMs = NowEpochMs();

    auto appendChecked = [&](HMENU m, UINT id, const wchar_t* label, bool checked, bool enabled = true) {
        UINT flags = MF_STRING | (checked ? MF_CHECKED : MF_UNCHECKED) | (enabled ? MF_ENABLED : MF_GRAYED);
        AppendMenuW(m, flags, id, label);
    };

    // 1. 身份标题
    AppendMenuW(root, MF_STRING | MF_GRAYED, 0, L"大肥鱼 · 蓝发鲸鱼娘");

    // 2. 常用互动
    AppendMenuW(root, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(root, MF_STRING | (sleeping ? MF_GRAYED : MF_ENABLED), kCmdEat, L"喂一碗白饭");
    AppendMenuW(root, MF_STRING | (sleeping ? MF_GRAYED : MF_ENABLED), kCmdPet, L"摸摸头");
    AppendMenuW(root, MF_STRING | (sleeping ? MF_GRAYED : MF_ENABLED), kCmdSpin, L"转一圈");
    AppendMenuW(root, MF_STRING, kCmdBubble, L"吐泡泡");
    AppendMenuW(root, MF_STRING, kCmdToggleSleep, sleeping ? L"叫醒" : L"睡一会儿");

    // 3. 动作点播 · N 段（睡眠时禁用；12个分类 + 最近播放）
    AppendMenuW(root, MF_SEPARATOR, 0, nullptr);
    {
        HMENU clipRoot = CreatePopupMenu();
        subMenus.push_back(clipRoot);
        const auto& recent = behavior.recentManualClips();
        if (!recent.empty()) {
            HMENU recSub = CreatePopupMenu();
            subMenus.push_back(recSub);
            for (const auto& cid : recent) {
                UINT cmd = kCmdClipStart + static_cast<UINT>(cmdClipIds.size());
                cmdClipIds.push_back(cid);
                appendChecked(recSub, cmd, Utf8ToWide(cid).c_str(), cid == currClip.id, !sleeping);
            }
            AppendMenuW(clipRoot, MF_POPUP | (sleeping ? MF_GRAYED : MF_ENABLED),
                        reinterpret_cast<UINT_PTR>(recSub), L"最近播放");
            AppendMenuW(clipRoot, MF_SEPARATOR, 0, nullptr);
        }

        const auto& cats = pak.menuCategories();
        const auto& catClips = pak.menuCategoryClips();
        for (size_t ci = 0; ci < cats.size(); ++ci) {
            HMENU sub = CreatePopupMenu();
            subMenus.push_back(sub);
            for (const auto& cid : catClips[ci]) {
                UINT cmd = kCmdClipStart + static_cast<UINT>(cmdClipIds.size());
                cmdClipIds.push_back(cid);
                appendChecked(sub, cmd, Utf8ToWide(cid).c_str(), cid == currClip.id, !sleeping);
            }
            std::wstring catTitle = Utf8ToWide(cats[ci]) + L" (" + std::to_wstring(catClips[ci].size()) + L")";
            AppendMenuW(clipRoot, MF_POPUP | (sleeping ? MF_GRAYED : MF_ENABLED),
                        reinterpret_cast<UINT_PTR>(sub), catTitle.c_str());
        }
        std::wstring demandTitle = L"动作点播 · " + std::to_wstring(pak.totalMenuActionCount()) + L" 段";
        AppendMenuW(root, MF_POPUP | (sleeping ? MF_GRAYED : MF_ENABLED),
                    reinterpret_cast<UINT_PTR>(clipRoot), demandTitle.c_str());
    }

    // 4. 当前播放状态行
    {
        std::wstring cLabel = L"动画：" + Utf8ToWide(currClip.id.empty() ? std::string("待机呼吸休闲") : currClip.id);
        if (currClip.phase == "loading" || currClip.phase == "error") {
            cLabel += L" · " + Utf8ToWide(currClip.phase);
        }
        AppendMenuW(root, MF_STRING | MF_GRAYED, 0, cLabel.c_str());
    }

    // 5. 外观与操作区
    AppendMenuW(root, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(root, MF_STRING, kCmdOpenSettings, L"外观与操作…");
    appendChecked(root, kCmdClickThrough, L"点击穿透", settings.clickThrough);
    {
        HMENU sizeSub = CreatePopupMenu();
        subMenus.push_back(sizeSub);
        bool isPreset = (settings.size == 320 || settings.size == 440 || settings.size == 560 || settings.size == 640);
        auto addRadio = [&](UINT id, const wchar_t* label, bool checked) {
            AppendMenuW(sizeSub, MF_STRING | (checked ? (MF_CHECKED | MFT_RADIOCHECK) : MF_UNCHECKED), id, label);
        };
        addRadio(kCmdSize320, L"小小鱼 (320)", settings.size == 320);
        addRadio(kCmdSize440, L"大肥鱼 (440)", settings.size == 440);
        addRadio(kCmdSize560, L"特大鱼 (560)", settings.size == 560);
        addRadio(kCmdSize640, L"超大鱼 (640)", settings.size == 640);
        AppendMenuW(sizeSub, MF_SEPARATOR, 0, nullptr);
        std::wstring customLabel = isPreset ? L"自定义尺寸…" : (L"自定义尺寸 (" + std::to_wstring(settings.size) + L")…");
        addRadio(kCmdSizeCustom, customLabel.c_str(), !isPreset);

        std::wstring sizeTitle = L"尺寸 · " + std::to_wstring(settings.size);
        AppendMenuW(root, MF_POPUP, reinterpret_cast<UINT_PTR>(sizeSub), sizeTitle.c_str());
    }

    // 6. 声音区
    AppendMenuW(root, MF_SEPARATOR, 0, nullptr);
    appendChecked(root, kCmdAudioToggle, L"随系统播放声音进入说话动画", settings.audioEnabled);
    {
        std::wstring st = L"声音：" + Utf8ToWide(audioStatusText.empty() ? std::string(audioAvailable ? "已连接" : "未连接") : audioStatusText);
        AppendMenuW(root, MF_STRING | MF_GRAYED, 0, st.c_str());
    }
    if (!audioAvailable) {
        AppendMenuW(root, MF_STRING, kCmdAudioReconnect, L"重新连接声音设备");
    }

    // 7. 调试与状态区
    AppendMenuW(root, MF_SEPARATOR, 0, nullptr);
    {
        HMENU demoSub = CreatePopupMenu();
        subMenus.push_back(demoSub);
        for (size_t di = 0; di < ARRAYSIZE(kDemoItems); ++di) {
            AppendMenuW(demoSub, MF_STRING, kCmdDemoBase + static_cast<UINT>(di), kDemoItems[di].label);
        }
        AppendMenuW(root, MF_POPUP, reinterpret_cast<UINT_PTR>(demoSub), L"状态演示 (7秒)");
    }
    {
        std::wstring stLine = L"状态：" + Utf8ToWide(behavior.currentState(nowMs)) +
                              L" (" + Utf8ToWide(behavior.currentStateSource(nowMs)) + L")";
        AppendMenuW(root, MF_STRING | MF_GRAYED, 0, stLine.c_str());
        std::wstring urlLine = L"接口：http://127.0.0.1:" + std::to_wstring(httpPort);
        AppendMenuW(root, MF_STRING | MF_GRAYED, 0, urlLine.c_str());
    }

    // 8. 维护区
    AppendMenuW(root, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(root, MF_STRING, kCmdRecover, L"恢复显示和操作");
    AppendMenuW(root, MF_STRING, kCmdCopyConfig, L"复制接入配置");
    AppendMenuW(root, MF_STRING, kCmdOpenDoc, L"打开接入说明");
    AppendMenuW(root, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(root, MF_STRING, kCmdQuit, L"退出");

    SetForegroundWindow(hwnd);
    UINT chosen = TrackPopupMenuEx(root, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, screenPt.x, screenPt.y, hwnd, nullptr);
    PostMessageW(hwnd, WM_NULL, 0, 0);

    DestroyMenu(root);

    if (chosen == 0) return;
    if (chosen == kCmdEat && cb.onPerformAction) cb.onPerformAction("eat");
    else if (chosen == kCmdPet && cb.onPerformAction) cb.onPerformAction("pet");
    else if (chosen == kCmdSpin && cb.onPerformAction) cb.onPerformAction("spin");
    else if (chosen == kCmdBubble && cb.onPerformAction) cb.onPerformAction("bubble");
    else if (chosen == kCmdToggleSleep && cb.onPerformAction) cb.onPerformAction("toggleSleep");
    else if (chosen == kCmdOpenSettings && cb.onOpenSettings) cb.onOpenSettings();
    else if (chosen == kCmdSizeCustom && cb.onOpenSettings) cb.onOpenSettings();
    else if (chosen == kCmdClickThrough && cb.onSetClickThrough) cb.onSetClickThrough(!settings.clickThrough);
    else if (chosen == kCmdSize320 && cb.onSetSize) cb.onSetSize(320);
    else if (chosen == kCmdSize440 && cb.onSetSize) cb.onSetSize(440);
    else if (chosen == kCmdSize560 && cb.onSetSize) cb.onSetSize(560);
    else if (chosen == kCmdSize640 && cb.onSetSize) cb.onSetSize(640);
    else if (chosen == kCmdAudioToggle && cb.onSetAudioEnabled) cb.onSetAudioEnabled(!settings.audioEnabled);
    else if (chosen == kCmdAudioReconnect && cb.onReconnectAudio) cb.onReconnectAudio();
    else if (chosen >= kCmdDemoBase && chosen < kCmdDemoBase + ARRAYSIZE(kDemoItems) && cb.onDemoState) {
        cb.onDemoState(kDemoItems[chosen - kCmdDemoBase].state);
    }
    else if (chosen == kCmdRecover && cb.onRecoverDisplay) cb.onRecoverDisplay();
    else if (chosen == kCmdCopyConfig && cb.onCopyApiConfig) cb.onCopyApiConfig();
    else if (chosen == kCmdOpenDoc && cb.onOpenIntegrationDoc) cb.onOpenIntegrationDoc();
    else if (chosen == kCmdQuit && cb.onQuit) cb.onQuit();
    else if (chosen >= kCmdClipStart && (chosen - kCmdClipStart) < cmdClipIds.size() && cb.onPlayClip) {
        cb.onPlayClip(cmdClipIds[chosen - kCmdClipStart]);
    }
}

}  // namespace ff

#include "chatgpt_uia.h"
#include "../core/common.h"

#include <UIAutomation.h>
#include <wrl/client.h>
#include <cwchar>
#include <vector>

namespace ff {

using Microsoft::WRL::ComPtr;

namespace {

bool IsStopButtonName(const wchar_t* name) {
    if (!name) return false;
    return wcscmp(name, L"停止") == 0 || wcscmp(name, L"停止生成") == 0 ||
           wcscmp(name, L"停止响应") == 0 || wcscmp(name, L"停止流式传输") == 0 ||
           wcscmp(name, L"停止运行") == 0 || wcscmp(name, L"Stop") == 0 ||
           wcscmp(name, L"Stop generating") == 0 || wcscmp(name, L"Stop streaming") == 0 ||
           wcscmp(name, L"Stop response") == 0 || wcscmp(name, L"Stop running") == 0;
}

bool IsAnchorButtonName(const wchar_t* name) {
    if (!name) return false;
    if (IsStopButtonName(name)) return true;
    return wcscmp(name, L"发送") == 0 || wcscmp(name, L"发送消息") == 0 ||
           wcscmp(name, L"Send") == 0 || wcscmp(name, L"发送提示") == 0 ||
           wcscmp(name, L"Send message") == 0 || wcscmp(name, L"Send prompt") == 0 ||
           wcscmp(name, L"语音") == 0 || wcscmp(name, L"开始语音") == 0 ||
           wcscmp(name, L"语音模式") == 0 || wcscmp(name, L"开始语音模式") == 0 ||
           wcscmp(name, L"Voice") == 0 || wcscmp(name, L"Start voice") == 0 ||
           wcscmp(name, L"Use voice mode") == 0;
}

class UiaEventBridge final : public IUIAutomationStructureChangedEventHandler,
                             public IUIAutomationPropertyChangedEventHandler,
                             public IUIAutomationFocusChangedEventHandler {
public:
    UiaEventBridge(HANDLE wake, std::atomic<bool>* queryFlag, std::atomic<int>* uiaCount, uint32_t targetPid)
        : ref_(1), wake_(wake), queryFlag_(queryFlag), uiaCount_(uiaCount), targetPid_(targetPid) {}

    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&ref_); }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG r = InterlockedDecrement(&ref_);
        if (r == 0) delete this;
        return r;
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (riid == __uuidof(IUnknown) || riid == __uuidof(IUIAutomationStructureChangedEventHandler)) {
            *ppv = static_cast<IUIAutomationStructureChangedEventHandler*>(this);
        } else if (riid == __uuidof(IUIAutomationPropertyChangedEventHandler)) {
            *ppv = static_cast<IUIAutomationPropertyChangedEventHandler*>(this);
        } else if (riid == __uuidof(IUIAutomationFocusChangedEventHandler)) {
            *ppv = static_cast<IUIAutomationFocusChangedEventHandler*>(this);
        } else {
            *ppv = nullptr;
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE HandleStructureChangedEvent(IUIAutomationElement*, StructureChangeType, SAFEARRAY*) override {
        if (uiaCount_) uiaCount_->fetch_add(1);
        if (queryFlag_) queryFlag_->store(true);
        if (wake_) SetEvent(wake_);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE HandlePropertyChangedEvent(IUIAutomationElement*, PROPERTYID, VARIANT) override {
        if (uiaCount_) uiaCount_->fetch_add(1);
        if (queryFlag_) queryFlag_->store(true);
        if (wake_) SetEvent(wake_);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE HandleFocusChangedEvent(IUIAutomationElement* sender) override {
        if (!sender) return S_OK;
        int pid = 0;
        if (SUCCEEDED(sender->get_CurrentProcessId(&pid)) && static_cast<uint32_t>(pid) == targetPid_) {
            if (queryFlag_) queryFlag_->store(true);
            if (wake_) SetEvent(wake_);
        }
        return S_OK;
    }

private:
    LONG ref_;
    HANDLE wake_;
    std::atomic<bool>* queryFlag_;
    std::atomic<int>* uiaCount_;
    uint32_t targetPid_;
};

}  // namespace

ChatGptUiaObserver::~ChatGptUiaObserver() {
    stop();
}

void ChatGptUiaObserver::start(StateCallback cb, void* ctx) {
    stop();
    cb_ = cb;
    ctx_ = ctx;
    wakeEvent_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    running_ = true;
    worker_ = std::thread([this]() { threadMain(); });
}

void ChatGptUiaObserver::stop() {
    if (running_.exchange(false)) {
        if (wakeEvent_) SetEvent(wakeEvent_);
        if (worker_.joinable()) worker_.join();
    }
    if (wakeEvent_) {
        CloseHandle(wakeEvent_);
        wakeEvent_ = nullptr;
    }
}

void ChatGptUiaObserver::onForegroundProcess(uint32_t pid, const std::string& procLower, HWND hwnd) {
    if (procLower != "chatgpt") return;
    {
        std::lock_guard<std::mutex> lk(mu_);
        targetPid_ = pid;
        targetHwnd_ = hwnd;
        bindRequested_ = true;
    }
    if (wakeEvent_) SetEvent(wakeEvent_);
}

ChatGptState ChatGptUiaObserver::snapshot() const {
    std::lock_guard<std::mutex> lk(mu_);
    return lastState_;
}

void ChatGptUiaObserver::threadMain() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    ComPtr<IUIAutomation> uia;
    ComPtr<IUIAutomationTreeWalker> walker;
    ComPtr<IUIAutomationCacheRequest> cacheReq;
    ComPtr<IUIAutomationCondition> btnCond;
    ComPtr<IUIAutomationElement> boundGroup;
    ComPtr<UiaEventBridge> bridge;

    std::atomic<bool> localQuery{false};
    std::atomic<int> uiaEvents{0};
    int bindings = 0, fullScans = 0, localQueries = 0, visitedNodes = 0;
    uint32_t boundPid = 0;
    HWND boundHwnd = nullptr;
    std::string lastEdge;

    auto publish = [&](bool available, bool thinking, const std::string& reason) {
        ChatGptState st;
        st.available = available;
        st.state = thinking ? "thinking" : "idle";
        st.source = "input-controls";
        st.reason = reason;
        Json stats = Json::object();
        stats["running"] = running_.load();
        stats["bindings"] = bindings;
        stats["fullScans"] = fullScans;
        stats["localQueries"] = localQueries;
        stats["uiaEvents"] = uiaEvents.load();
        stats["visitedNodes"] = visitedNodes;
        st.stats = std::move(stats);

        std::string edge = (available ? "1:" : "0:") + st.state + ":" + reason;
        if (edge != lastEdge) {
            lastEdge = edge;
            {
                std::lock_guard<std::mutex> lk(mu_);
                lastState_ = st;
            }
            if (cb_) cb_(ctx_, st);
        } else {
            std::lock_guard<std::mutex> lk(mu_);
            lastState_.stats = st.stats;
        }
    };

    auto unbind = [&]() {
        if (uia && boundGroup && bridge) {
            uia->RemoveStructureChangedEventHandler(boundGroup.Get(), bridge.Get());
            uia->RemovePropertyChangedEventHandler(boundGroup.Get(), bridge.Get());
        }
        if (uia && bridge) {
            uia->RemoveFocusChangedEventHandler(bridge.Get());
        }
        boundGroup.Reset();
        bridge.Reset();
        boundPid = 0;
        boundHwnd = nullptr;
    };

    auto ensureUia = [&]() -> bool {
        if (uia) return true;
        if (FAILED(CoCreateInstance(__uuidof(CUIAutomation8), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&uia))) || !uia) {
            return false;
        }
        uia->get_ControlViewWalker(&walker);
        uia->CreateCacheRequest(&cacheReq);
        if (cacheReq) {
            cacheReq->AddProperty(UIA_ControlTypePropertyId);
            cacheReq->AddProperty(UIA_NamePropertyId);
            cacheReq->AddProperty(UIA_IsEnabledPropertyId);
            cacheReq->put_TreeScope(TreeScope_Subtree);
        }
        VARIANT vBtn{};
        vBtn.vt = VT_I4;
        vBtn.lVal = UIA_ButtonControlTypeId;
        uia->CreatePropertyCondition(UIA_ControlTypePropertyId, vBtn, &btnCond);
        return walker && cacheReq && btnCond;
    };

    auto findAnchor = [&](IUIAutomationElement* root) -> ComPtr<IUIAutomationElement> {
        std::vector<ComPtr<IUIAutomationElement>> stack;
        stack.push_back(root);
        double t0 = NowMonotonicMs();
        int count = 0;
        while (!stack.empty() && count < 2048 && (NowMonotonicMs() - t0) < 300.0) {
            ComPtr<IUIAutomationElement> elem = std::move(stack.back());
            stack.pop_back();
            count++;
            CONTROLTYPEID ct = 0;
            if (SUCCEEDED(elem->get_CurrentControlType(&ct)) && ct == UIA_ButtonControlTypeId) {
                BSTR nm = nullptr;
                if (SUCCEEDED(elem->get_CurrentName(&nm)) && nm) {
                    bool hit = IsAnchorButtonName(nm);
                    SysFreeString(nm);
                    if (hit) {
                        visitedNodes += count;
                        return elem;
                    }
                }
            }
            ComPtr<IUIAutomationElement> child;
            if (SUCCEEDED(walker->GetFirstChildElement(elem.Get(), &child)) && child) {
                std::vector<ComPtr<IUIAutomationElement>> children;
                while (child && count + static_cast<int>(children.size()) < 2048 && (NowMonotonicMs() - t0) < 300.0) {
                    children.push_back(child);
                    ComPtr<IUIAutomationElement> nxt;
                    if (FAILED(walker->GetNextSiblingElement(child.Get(), &nxt))) break;
                    child = nxt;
                }
                for (auto& c : children) stack.push_back(std::move(c));
            }
        }
        visitedNodes += count;
        return nullptr;
    };

    auto readLocal = [&]() -> bool {
        if (!boundGroup || !cacheReq || !btnCond) return false;
        if (boundHwnd && !IsWindow(boundHwnd)) return false;
        localQueries++;
        ComPtr<IUIAutomationElementArray> btns;
        if (FAILED(boundGroup->FindAllBuildCache(TreeScope_Subtree, btnCond.Get(), cacheReq.Get(), &btns)) || !btns) {
            return false;
        }
        int len = 0;
        btns->get_Length(&len);
        if (len > 32) return false;
        bool thinking = false;
        for (int i = 0; i < len; ++i) {
            ComPtr<IUIAutomationElement> b;
            if (FAILED(btns->GetElement(i, &b)) || !b) continue;
            visitedNodes++;
            BSTR nm = nullptr;
            BOOL en = FALSE;
            if (SUCCEEDED(b->get_CachedName(&nm)) && nm) {
                if (IsStopButtonName(nm) && SUCCEEDED(b->get_CachedIsEnabled(&en)) && en) {
                    thinking = true;
                }
                SysFreeString(nm);
            }
        }
        publish(true, thinking, "");
        return true;
    };

    auto bindWindow = [&](HWND hwnd, uint32_t pid) {
        unbind();
        if (!hwnd || !IsWindow(hwnd) || !ensureUia()) {
            publish(false, false, "uia-unavailable");
            return;
        }
        ComPtr<IUIAutomationElement> root;
        if (FAILED(uia->ElementFromHandle(hwnd, &root)) || !root) {
            publish(false, false, "window-unavailable");
            return;
        }
        fullScans++;
        ComPtr<IUIAutomationElement> anchor = findAnchor(root.Get());
        if (!anchor) {
            publish(false, false, "input-controls-unavailable");
            return;
        }
        ComPtr<IUIAutomationElement> parent;
        if (FAILED(walker->GetParentElement(anchor.Get(), &parent)) || !parent) {
            publish(false, false, "input-group-unavailable");
            return;
        }
        CONTROLTYPEID pct = 0;
        if (FAILED(parent->get_CurrentControlType(&pct)) || pct != UIA_GroupControlTypeId) {
            publish(false, false, "input-group-unavailable");
            return;
        }
        boundGroup = parent;
        boundPid = pid;
        boundHwnd = hwnd;
        bindings++;
        bridge.Attach(new UiaEventBridge(wakeEvent_, &localQuery, &uiaEvents, pid));
        uia->AddStructureChangedEventHandler(boundGroup.Get(), TreeScope_Subtree, nullptr, bridge.Get());
        std::vector<PROPERTYID> props = { UIA_IsEnabledPropertyId, UIA_NamePropertyId };
        uia->AddPropertyChangedEventHandlerNativeArray(boundGroup.Get(), TreeScope_Subtree, nullptr, bridge.Get(),
                                                       props.data(), static_cast<int>(props.size()));
        uia->AddFocusChangedEventHandler(nullptr, bridge.Get());
        if (!readLocal()) {
            unbind();
            publish(false, false, "input-controls-unavailable");
        }
    };

    // Wait completely idle (0% CPU, 0 UIA COM objects) until foreground is ChatGPT.exe
    while (running_.load()) {
        DWORD timeout = boundGroup ? 3000 : INFINITE;
        DWORD w = WaitForSingleObject(wakeEvent_, timeout);
        if (!running_.load()) break;

        if (w == WAIT_OBJECT_0) {
            Sleep(100);  // 100ms event coalescing batch window
        }

        uint32_t reqPid = 0;
        HWND reqHwnd = nullptr;
        bool doBind = false;
        {
            std::lock_guard<std::mutex> lk(mu_);
            if (bindRequested_) {
                doBind = true;
                reqPid = targetPid_;
                reqHwnd = targetHwnd_;
                bindRequested_ = false;
            }
        }
        bool doQuery = localQuery.exchange(false);

        if (doBind) {
            if (!boundGroup || boundPid != reqPid || boundHwnd != reqHwnd) {
                bindWindow(reqHwnd, reqPid);
            } else if (!readLocal()) {
                bindWindow(reqHwnd, reqPid);
            }
        } else if (boundGroup) {
            if (!IsWindow(boundHwnd)) {
                unbind();
                publish(false, false, "window-closed");
            } else if (doQuery) {
                if (!readLocal()) {
                    HWND h = boundHwnd;
                    uint32_t p = boundPid;
                    bindWindow(h, p);
                }
            }
        }
    }

    unbind();
    btnCond.Reset();
    cacheReq.Reset();
    walker.Reset();
    uia.Reset();
    CoUninitialize();
}

}  // namespace ff

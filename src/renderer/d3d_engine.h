#pragma once
#include "../behavior/behavior_engine.h"
#include "../core/pak_loader.h"

#include <d3d11_1.h>
#include <dcomp.h>
#include <d2d1_1.h>
#include <dwrite.h>
#include <windows.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace ff {

struct RenderStatsSnapshot {
    std::string clipId;
    int clipIndex = -1;
    int generation = 0;
    std::string source = "automatic";
    std::string phase = "idle";
    double durationSec = 0.0;
    double effectiveRate = 1.0;
    uint32_t currentKeyframe = 0;
    uint32_t totalKeyframes = 0;
    double interpT = 0.0;
    uint64_t presentedFrames = 0;
    uint64_t droppedFrames = 0;
    uint32_t deviceLostCount = 0;
    double refreshHz = 60.0;
    uint64_t hwDecodeFrames = 0;
    uint64_t swFallbackFrames = 0;
    double avgDecodeUs = 0.0;
    double avgFlowUs = 0.0;
    double avgDrawUs = 0.0;
    double avgPresentUs = 0.0;
    double avgWaitUs = 0.0;
    uint32_t renderThreadTid = 0;
    int dirtyW = 0;
    int dirtyH = 0;
    int roiW = 0;
    int roiH = 0;
    uint64_t staticSkips = 0;
    std::string gpuAdapter;
    VisualBounds visualBounds;
    uint8_t hoverAlpha = 0;
    bool decodingOk = true;
    uint64_t targetGeomSeq = 0;
    uint64_t appliedGeomSeq = 0;
    uint64_t staleResizeAborts = 0;
    int ulwWidth = 0;
    int ulwHeight = 0;
};

struct UiCommitFrame {
    uint64_t seq = 0;
    int widthPx = 0;
    int heightPx = 0;
    bool hasPos = false;
    int dstX = 0;
    int dstY = 0;
    int opacityPct = 100;
    std::vector<uint32_t> bgra;
};

struct RenderCallbacks {
    // Called on render thread? Wait: dispatched cleanly when clip starts or finishes/loops
    std::function<void(const std::string& clipId, int generation, const std::string& source, bool isLoopEnd)> onClipEvent;
    std::function<void(const std::string& clipId, const std::string& err)> onClipFailed;
    std::function<void(uint8_t alphaByte)> onHoverAlphaReady;
    std::function<bool(uint64_t seq)> onResizeFrameReady;
    std::function<void(const std::string& eventName, const Json& details)> onEdgeLog;
};

class D3DEngine {
public:
    ~D3DEngine();

    bool start(HWND hwnd, const PakArchive* pak, RenderCallbacks cb, std::string& errOut);
    void stop();

    void setWindowCanvasSize(int widthPx, int heightPx, float dpiScale);
    void setWindowCanvasTarget(int widthPx, int heightPx, float dpiScale, bool hasTargetPos, int dstX, int dstY);
    void cancelPendingResizePosition();
    bool takePendingUiCommit(uint64_t seq, UiCommitFrame& outFrame);
    void ackUiGeomCommit(uint64_t seq, bool applied);
    void setOpacity(int opacityPct);          // 0..100
    void setPlaybackRate(double rate);        // 0.50..2.00
    void setPaused(bool paused);
    void setSessionLocked(bool locked);
    void setReducedMotion(bool reduced);
    void setCursorProbeNorm(bool inside, float canvasU, float canvasV, int probeW = 0, int probeH = 0);
    void showHint(const std::string& textUtf8, int durationMs = 1800);

    void requestClip(const std::string& clipId, const std::string& source, int generation, bool manualRestart);
    void refreshDisplayTopology();

    RenderStatsSnapshot snapshotStats() const;

    // Headless GPU shader + NVDEC verification: renders t={0.0, 0.25, 0.50, 0.75} of clip's mid interval to BMPs on dark/light backgrounds
    static bool renderClipSamplesToDisk(
        const PakArchive& pak, const std::string& clipId, const std::wstring& outDir,
        int outW, int outH, std::string& errOut, int targetKfOverride = -1);

private:
    struct Impl;
    Impl* impl_ = nullptr;
};

}  // namespace ff

#pragma once
#include "common.h"
#include "json.h"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace ff {

inline constexpr uint8_t kFlowStaticPair   = 1;
inline constexpr uint8_t kFlowHasRigidBox  = 2;
inline constexpr uint8_t kFlowSceneCutFuse = 4;

#pragma pack(push, 1)
struct PakHeader {
    char     magic[8];
    uint32_t version;
    uint32_t clipCount;
    uint32_t clipTableOffset;
    uint32_t keyframeTableOffset;
    uint32_t totalKeyframes;
    uint32_t transMatrixOffset;
    uint32_t stringPoolOffset;
    uint32_t stringPoolSize;
    uint32_t mp4BaseOffset;
    uint32_t manifestJsonOffset;
    uint32_t manifestJsonSize;
    uint8_t  reserved[12];
};

struct PakClipDisk {
    uint32_t idOffset;
    uint32_t idLen;
    uint32_t categoryOffset;
    uint32_t categoryLen;
    uint16_t roiX;
    uint16_t roiY;
    uint16_t roiW;
    uint16_t roiH;
    uint16_t rgbW;
    uint16_t rgbH;
    uint16_t alphaW;
    uint16_t alphaH;
    uint16_t sourceFrames;
    uint16_t keyframeCount;
    uint32_t firstKeyframeIdx;
    float    durationSec;
    float    clipCorrectionRate;
    uint32_t mp4RelOffset;
    uint32_t mp4Size;
};

struct PakKeyframeDisk {
    float    timestampSec;
    uint16_t visLeft;
    uint16_t visTop;
    uint16_t visRight;
    uint16_t visBottom;
    uint8_t  rigidX;
    uint8_t  rigidY;
    uint8_t  rigidW;
    uint8_t  rigidH;
    uint8_t  motionRadius;
    uint8_t  flowFlags;
    uint16_t srcFrameIndex;
};
#pragma pack(pop)

static_assert(sizeof(PakHeader) == 64, "PakHeader must be 64 bytes");
static_assert(sizeof(PakClipDisk) == 56, "PakClipDisk must be 56 bytes");
static_assert(sizeof(PakKeyframeDisk) == 20, "PakKeyframeDisk must be 20 bytes");

struct ClipInfo {
    uint32_t index = 0;
    std::string id;
    std::string category;
    uint16_t roiX = 0, roiY = 0, roiW = 1280, roiH = 720;
    uint16_t rgbW = 0, rgbH = 0, alphaW = 0, alphaH = 0;
    uint16_t sourceFrames = 0;
    uint16_t keyframeCount = 0;
    uint32_t firstKeyframeIdx = 0;
    float durationSec = 10.0f;
    float clipCorrectionRate = 1.0f;
    const uint8_t* mp4Data = nullptr;
    uint32_t mp4Size = 0;
};

struct VisualBounds {
    float left = 0.25f, top = 0.25f, right = 0.75f, bottom = 0.75f;
    bool valid = false;
};

class PakArchive {
public:
    PakArchive() = default;
    ~PakArchive();

    PakArchive(const PakArchive&) = delete;
    PakArchive& operator=(const PakArchive&) = delete;

    bool load(const std::wstring& pakPath, std::string& errorOut);
    void unload();

    bool isLoaded() const { return view_ != nullptr; }
    size_t clipCount() const { return clips_.size(); }
    const std::vector<ClipInfo>& clips() const { return clips_; }
    const ClipInfo* findClip(const std::string& id) const;
    int findClipIndex(const std::string& id) const;

    const PakKeyframeDisk* keyframe(uint32_t globalIndex) const;
    VisualBounds interpolateBounds(const ClipInfo& clip, uint16_t kfIdx, float t) const;
    uint8_t transitionMad(int fromClipIdx, int toClipIdx) const;

    const Json& manifest() const { return manifest_; }
    const std::vector<std::string>& clickPool() const { return clickPool_; }
    const std::vector<std::string>& balanceClips() const { return balanceClips_; }
    const std::vector<std::string>& menuCategories() const { return menuCategories_; }
    const std::vector<std::vector<std::string>>& menuCategoryClips() const { return menuCategoryClips_; }
    int totalMenuActionCount() const { return totalMenuActions_; }

private:
    HANDLE file_ = INVALID_HANDLE_VALUE;
    HANDLE mapping_ = nullptr;
    const uint8_t* view_ = nullptr;
    size_t fileSize_ = 0;

    std::vector<ClipInfo> clips_;
    std::unordered_map<std::string, uint32_t> idToIndex_;
    const PakKeyframeDisk* keyframes_ = nullptr;
    uint32_t totalKeyframes_ = 0;
    const uint8_t* transMatrix_ = nullptr;

    Json manifest_;
    std::vector<std::string> clickPool_;
    std::vector<std::string> balanceClips_;
    std::vector<std::string> menuCategories_;
    std::vector<std::vector<std::string>> menuCategoryClips_;
    int totalMenuActions_ = 0;
};

}  // namespace ff

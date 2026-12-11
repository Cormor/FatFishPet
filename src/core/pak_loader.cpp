#include "pak_loader.h"

#include <cstring>

namespace ff {

PakArchive::~PakArchive() {
    unload();
}

void PakArchive::unload() {
    clips_.clear();
    idToIndex_.clear();
    clickPool_.clear();
    balanceClips_.clear();
    menuCategories_.clear();
    menuCategoryClips_.clear();
    totalMenuActions_ = 0;
    keyframes_ = nullptr;
    totalKeyframes_ = 0;
    transMatrix_ = nullptr;
    if (view_) {
        UnmapViewOfFile(view_);
        view_ = nullptr;
    }
    if (mapping_) {
        CloseHandle(mapping_);
        mapping_ = nullptr;
    }
    if (file_ != INVALID_HANDLE_VALUE) {
        CloseHandle(file_);
        file_ = INVALID_HANDLE_VALUE;
    }
    fileSize_ = 0;
}

bool PakArchive::load(const std::wstring& pakPath, std::string& errorOut) {
    unload();
    file_ = CreateFileW(pakPath.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_RANDOM_ACCESS, nullptr);
    if (file_ == INVALID_HANDLE_VALUE) {
        errorOut = "cannot open fatfish.pak";
        return false;
    }
    LARGE_INTEGER sz{};
    if (!GetFileSizeEx(file_, &sz) || sz.QuadPart < static_cast<LONGLONG>(sizeof(PakHeader))) {
        errorOut = "fatfish.pak too small";
        unload();
        return false;
    }
    fileSize_ = static_cast<size_t>(sz.QuadPart);
    mapping_ = CreateFileMappingW(file_, nullptr, PAGE_READONLY, 0, 0, nullptr);
    if (!mapping_) {
        errorOut = "CreateFileMappingW failed";
        unload();
        return false;
    }
    view_ = static_cast<const uint8_t*>(MapViewOfFile(mapping_, FILE_MAP_READ, 0, 0, 0));
    if (!view_) {
        errorOut = "MapViewOfFile failed";
        unload();
        return false;
    }

    const PakHeader* hdr = reinterpret_cast<const PakHeader*>(view_);
    if (std::memcmp(hdr->magic, "FFPAK001", 8) != 0 || hdr->version != 1) {
        errorOut = "invalid fatfish.pak header";
        unload();
        return false;
    }

    auto inBounds = [&](uint64_t off, uint64_t len) -> bool {
        return off <= fileSize_ && len <= fileSize_ - off;
    };

    const uint32_t nClips = hdr->clipCount;
    if (nClips == 0 || nClips > 1000 ||
        !inBounds(hdr->clipTableOffset, static_cast<uint64_t>(nClips) * sizeof(PakClipDisk)) ||
        !inBounds(hdr->keyframeTableOffset, static_cast<uint64_t>(hdr->totalKeyframes) * sizeof(PakKeyframeDisk)) ||
        !inBounds(hdr->transMatrixOffset, static_cast<uint64_t>(nClips) * nClips) ||
        !inBounds(hdr->stringPoolOffset, hdr->stringPoolSize) ||
        !inBounds(hdr->manifestJsonOffset, hdr->manifestJsonSize)) {
        errorOut = "fatfish.pak section out of bounds";
        unload();
        return false;
    }

    keyframes_ = reinterpret_cast<const PakKeyframeDisk*>(view_ + hdr->keyframeTableOffset);
    totalKeyframes_ = hdr->totalKeyframes;
    transMatrix_ = view_ + hdr->transMatrixOffset;
    const char* strPool = reinterpret_cast<const char*>(view_ + hdr->stringPoolOffset);

    const PakClipDisk* diskClips = reinterpret_cast<const PakClipDisk*>(view_ + hdr->clipTableOffset);
    clips_.reserve(nClips);
    for (uint32_t i = 0; i < nClips; ++i) {
        const PakClipDisk& dc = diskClips[i];
        if (static_cast<uint64_t>(dc.idOffset) + dc.idLen > hdr->stringPoolSize ||
            static_cast<uint64_t>(dc.categoryOffset) + dc.categoryLen > hdr->stringPoolSize ||
            static_cast<uint64_t>(dc.firstKeyframeIdx) + dc.keyframeCount > totalKeyframes_ ||
            !inBounds(static_cast<uint64_t>(hdr->mp4BaseOffset) + dc.mp4RelOffset, dc.mp4Size)) {
            errorOut = "fatfish.pak clip entry out of bounds";
            unload();
            return false;
        }
        ClipInfo ci;
        ci.index = i;
        ci.id.assign(strPool + dc.idOffset, dc.idLen);
        ci.category.assign(strPool + dc.categoryOffset, dc.categoryLen);
        ci.roiX = dc.roiX;
        ci.roiY = dc.roiY;
        ci.roiW = dc.roiW;
        ci.roiH = dc.roiH;
        ci.rgbW = dc.rgbW;
        ci.rgbH = dc.rgbH;
        ci.alphaW = dc.alphaW;
        ci.alphaH = dc.alphaH;
        ci.sourceFrames = dc.sourceFrames;
        ci.keyframeCount = dc.keyframeCount;
        ci.firstKeyframeIdx = dc.firstKeyframeIdx;
        ci.durationSec = dc.durationSec;
        ci.clipCorrectionRate = dc.clipCorrectionRate;
        ci.mp4Data = view_ + hdr->mp4BaseOffset + dc.mp4RelOffset;
        ci.mp4Size = dc.mp4Size;
        idToIndex_[ci.id] = i;
        clips_.push_back(std::move(ci));
    }

    std::string manifestText(reinterpret_cast<const char*>(view_ + hdr->manifestJsonOffset), hdr->manifestJsonSize);
    if (!JsonParser::parse(manifestText, manifest_)) {
        errorOut = "fatfish.pak manifest JSON invalid";
        unload();
        return false;
    }

    // Build click pool, balance pool, and menu category ordering (matching main.cjs)
    const Json& pools = manifest_.get("pools");
    const Json& clicks = pools.get("clicks");
    if (clicks.isArray()) {
        for (const auto& item : clicks.a) {
            if (item.isString() && findClip(item.s)) clickPool_.push_back(item.s);
        }
    }
    const Json& events = pools.get("events");
    const Json& bal = events.get("balance");
    if (bal.isArray()) {
        for (const auto& item : bal.a) {
            if (item.isString() && findClip(item.s)) balanceClips_.push_back(item.s);
        }
    }

    std::unordered_map<std::string, size_t> catIndex;
    for (const auto& c : clips_) {
        if (c.category == "睡眠" || c.category == "拖动") continue;
        auto it = catIndex.find(c.category);
        if (it == catIndex.end()) {
            catIndex[c.category] = menuCategories_.size();
            menuCategories_.push_back(c.category);
            menuCategoryClips_.push_back({});
        }
        menuCategoryClips_[catIndex[c.category]].push_back(c.id);
        totalMenuActions_++;
    }

    return true;
}

const ClipInfo* PakArchive::findClip(const std::string& id) const {
    auto it = idToIndex_.find(id);
    return it == idToIndex_.end() ? nullptr : &clips_[it->second];
}

int PakArchive::findClipIndex(const std::string& id) const {
    auto it = idToIndex_.find(id);
    return it == idToIndex_.end() ? -1 : static_cast<int>(it->second);
}

const PakKeyframeDisk* PakArchive::keyframe(uint32_t globalIndex) const {
    if (!keyframes_ || globalIndex >= totalKeyframes_) return nullptr;
    return &keyframes_[globalIndex];
}

VisualBounds PakArchive::interpolateBounds(const ClipInfo& clip, uint16_t kfIdx, float t) const {
    VisualBounds vb{};
    if (!keyframes_ || clip.keyframeCount == 0) return vb;
    uint32_t i0 = clip.firstKeyframeIdx + std::min<uint32_t>(kfIdx, clip.keyframeCount - 1);
    uint32_t i1 = clip.firstKeyframeIdx + std::min<uint32_t>(kfIdx + 1, clip.keyframeCount - 1);
    const PakKeyframeDisk& k0 = keyframes_[i0];
    const PakKeyframeDisk& k1 = keyframes_[i1];
    const float inv = 1.0f / 65535.0f;
    // Conservative outer hull between k0 and k1 so edges never clip during motion
    float l0 = k0.visLeft * inv, t0 = k0.visTop * inv, r0 = k0.visRight * inv, b0 = k0.visBottom * inv;
    float l1 = k1.visLeft * inv, t1 = k1.visTop * inv, r1 = k1.visRight * inv, b1 = k1.visBottom * inv;
    float cl = l0 + (l1 - l0) * t;
    float ct = t0 + (t1 - t0) * t;
    float cr = r0 + (r1 - r0) * t;
    float cb = b0 + (b1 - b0) * t;
    vb.left = std::clamp(std::min(cl, std::min(l0, l1)), 0.0f, 1.0f);
    vb.top = std::clamp(std::min(ct, std::min(t0, t1)), 0.0f, 1.0f);
    vb.right = std::clamp(std::max(cr, std::max(r0, r1)), 0.0f, 1.0f);
    vb.bottom = std::clamp(std::max(cb, std::max(b0, b1)), 0.0f, 1.0f);
    vb.valid = vb.right > vb.left && vb.bottom > vb.top;
    return vb;
}

uint8_t PakArchive::transitionMad(int fromClipIdx, int toClipIdx) const {
    if (!transMatrix_ || fromClipIdx < 0 || toClipIdx < 0 ||
        fromClipIdx >= static_cast<int>(clips_.size()) || toClipIdx >= static_cast<int>(clips_.size())) {
        return 255;
    }
    return transMatrix_[static_cast<size_t>(fromClipIdx) * clips_.size() + static_cast<size_t>(toClipIdx)];
}

}  // namespace ff

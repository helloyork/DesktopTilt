// Small platform-independent policies used by the renderer, worker and installer.
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cmath>
#include <utility>
#include <vector>

namespace stability {
inline constexpr std::size_t kSessionSamples = 16384;
inline constexpr std::size_t kArchivedSessions = 64;

// Collect a bounded prefix: early opening/animation samples must not be evicted.
template<class T>
bool Sample(std::vector<T>& v, T item, std::size_t limit = kSessionSamples) {
    if (v.size() >= limit) return false;
    v.push_back(std::move(item));
    return true;
}

// Retry failed capture hosts with a capped exponential backoff, not a restart storm.
struct Retry {
    double next = 0;
    unsigned failures = 0;
    bool Due(double now) const { return now >= next; }
    void Success() { next = 0; failures = 0; }
    void Failure(double now) {
        const unsigned shift = std::min(failures, 4u);
        next = now + 500.0 * (1u << shift);
        if (failures < 4) ++failures;
    }
};

// Estimate WGC's two buffers, the shared surface and the renderer's mip chain conservatively
// as five full-size surfaces, plus 2 MiB overhead per window. This is a planning budget, not
// a driver-enforced allocation limit; the desktop/swap chain and driver allocations are separate.
struct CaptureBudget {
    std::uint64_t bytes = 0, used = 0;
    explicit CaptureBudget(unsigned mib) : bytes(std::uint64_t(mib) * 1024 * 1024) {}
    bool Reserve(std::int64_t width, std::int64_t height, bool hdr) {
        if (width <= 0 || height <= 0 || width > 16384 || height > 16384) return false;
        const std::uint64_t cost = std::uint64_t(width) * height * (hdr ? 8 : 4) * 5 + 2 * 1024 * 1024;
        if (bytes && (cost > bytes || used > bytes - cost)) return false;
        if (used > UINT64_MAX - cost) return false;
        used += cost; return true;
    }
};

// Keep on-screen capture latency unchanged; background desktop tiles need fewer frames.
inline int CaptureInterval(int active, int inactive, bool visible) {
    return visible ? std::max(0, active) : std::max({0, active, inactive});
}
// While settled, don't poll more frequently than needed on 60 Hz screens. Keep the existing
// 8 ms response ceiling on high refresh screens, and never exceed 16 ms.
inline unsigned IdlePoll(double refreshPeriod) {
    if (!(refreshPeriod >= 0)) return 8;
    return static_cast<unsigned>(std::clamp(refreshPeriod, 8.0, 16.0));
}
inline double TrimDeadline(double hiddenAt, int seconds) {
    return seconds > 0 ? hiddenAt + 1000.0 * seconds : -1;
}

// Visit a cyclic list, advancing past every successful expensive operation. A busy
// item early in the list must not monopolize the per-frame texture/compose budget.
// A full scan with no work leaves the cursor intact; changed list sizes are safe.
struct FairCursor {
    std::size_t next = 0;
    template<class Attempt>
    std::size_t Visit(std::size_t count, std::size_t budget, Attempt attempt) {
        if (!count || !budget) return 0;
        const std::size_t start = next % count;
        std::size_t used = 0;
        for (std::size_t i = 0; i < count; ++i) {
            const std::size_t at = (start + i) % count;
            if (attempt(at)) {
                next = (at + 1) % count;
                if (++used == budget) break;
            }
        }
        return used;
    }
};

// DWM applies SDR white scaling to its own UINT8 surfaces. Only scale
// the application's UI when its actual swap/capture surface is linear HDR,
// not merely because HDR happens to be enabled on the attached monitor.
struct ColorPolicy {
    bool valid = false, hdr = false, gammaTest = false;
    float white = 1.f;
};
inline ColorPolicy CaptureColor(bool displayHdr, bool fp16, bool bgra8, bool allowGammaTest, float white) {
    if (fp16 == bgra8 || (fp16 && !displayHdr && !allowGammaTest)) return {};
    const bool hdr = displayHdr && fp16;
    return {true, hdr, fp16 && !displayHdr, hdr && std::isfinite(white) && white > 0 ? white : 1.f};
}

// A reversible file replacement. Callers retain the backup until all other install steps succeed.
// The operation callbacks use bool success and must not throw.
template<class Path, class Exists, class Move, class Drop>
class FileSwap {
    struct Entry { Path path; Path backup; bool existed; };
    Exists exists_; Move move_; Drop drop_;
    std::vector<Entry> entries_;
public:
    FileSwap(Exists exists, Move move, Drop drop)
        : exists_(std::move(exists)), move_(std::move(move)), drop_(std::move(drop)) {}
    bool Replace(const Path& path, const Path& staged, const Path& backup) {
        if (!exists_(staged)) return false;
        // Never overwrite the only recovery copy left by an interrupted install.
        if (exists_(backup)) return false;
        const bool existed = exists_(path);
        entries_.push_back({path, backup, existed});
        if (existed && !move_(path, backup)) { entries_.pop_back(); return false; }
        return move_(staged, path);
    }
    bool Remove(const Path& path, const Path& backup) {
        if (!exists_(path)) return true;
        if (exists_(backup)) return false;
        entries_.push_back({path, backup, true});
        if (!move_(path, backup)) { entries_.pop_back(); return false; }
        return true;
    }
    bool Rollback() {
        bool ok = true;
        for (auto i = entries_.rbegin(); i != entries_.rend(); ++i)
            ok = (i->existed ? move_(i->backup, i->path) : drop_(i->path)) && ok;
        entries_.clear();
        return ok;
    }
    bool Finish() {
        bool ok = true;
        for (auto& e : entries_) if (e.existed) ok = drop_(e.backup) && ok;
        entries_.clear();
        return ok;
    }
};
} // namespace stability

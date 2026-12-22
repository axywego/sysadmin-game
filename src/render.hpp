#pragma once

#include <cstdint>

// Per-frame work for the shaded-box & cable helpers only; not a GPU draw-call counter.
struct RenderWork {
    std::uint64_t boxes = 0;
    std::uint64_t cables = 0;
    std::uint64_t baselineTriangles = 0;
    std::uint64_t submittedTriangles = 0;
};
inline RenderWork gRenderWork{};
inline bool gRenderLegacyGeometry = false;
inline void renderStatsReset() { gRenderWork = {}; }
inline RenderWork renderStats() { return gRenderWork; }
inline void renderSetLegacyGeometry(bool enabled) { gRenderLegacyGeometry = enabled; }

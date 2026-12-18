#pragma once

#include <cstdint>

#include "renut_engine/gpu/render/render_scale.h"

namespace renut::gpu::sm_gfx {

enum class DrawAction : uint8_t {
  Keep = 0,
  Skip,
  ClearBlack,
  ClearWhite,
};

// Refreshes cached draw-hook flags from CVars. Safe to call after menu Apply.
void Refresh();

// Called once a frame under State().mutex in LatchGraphicsOptionsLocked.
// Returns true if shadow map resolution scale changed ("Full" <-> "Medium").
bool Latch();

// True when any draw-time option differs from its default (Full/High/On).
// When false, FastDrawLocked and DrawStateLocked execute zero extra work.
bool AnyDrawHookActive();

// Returns true ONLY for the specific depth-only / post-process / shader-remap draws
// affected by active toggles, allowing all other draws to stay in FastDrawLocked.
bool DrawNeedsFullPath(uint64_t ps_hash, bool is_depth_only);

// Latched at startup (true when sm_texture_quality == "Half").
bool HalfTextureMipsOn();

// Shadow map resolution scale on deko3d for square shadow surfaces.
RenderScale ShadowScaleForSize(uint32_t width);

// Remaps deferredshadowing PS hashes when sm_shadow_quality != "High", else 0.
uint64_t RemapShadowPs(uint64_t ps_hash);

// Evaluates whether the current draw should be kept, skipped, or replaced with
// a neutral black/white clear of target 0.
DrawAction EvaluateDraw(uint64_t ps_hash, bool is_depth_only_shadow, uint32_t target_w, uint32_t target_h,
                        bool has_color, bool has_depth, bool depth_test_on, bool is_skinned,
                        uint32_t prim_count);

}  // namespace renut::gpu::sm_gfx

extern "C" bool SmClothEnabled(void);

#include "renut_engine/gpu/sm_graphics_options.h"

#include <atomic>
#include <string>

#include <rex/cvar.h>

// World / Char Shadow Map Resolution & Shadow Casters + Motion Blur + 14 Hidden Settings.
// Every default preserves 100% original Xbox 360 720p visual quality.

REXCVAR_DEFINE_STRING(sm_world_shadow_res, "Full", "SpaceMarine/Graphics",
                      "Sun/world shadow cascade resolution (800x800 Full, 533x533 Medium, Off).")
    .allowed({"Full", "Medium", "Off"});

REXCVAR_DEFINE_STRING(sm_local_shadow_res, "Full", "SpaceMarine/Graphics",
                      "Character/local shadow map resolution (512x512 Full, 341x341 Medium, Off).")
    .allowed({"Full", "Medium", "Off"});

REXCVAR_DEFINE_STRING(sm_shadow_casters, "All", "SpaceMarine/Graphics",
                      "Which geometry casts dynamic shadows: All, World, Characters, NoProps, or Off.")
    .allowed({"All", "World", "Characters", "NoProps", "Off"});

REXCVAR_DEFINE_STRING(sm_motion_blur, "Full", "SpaceMarine/Graphics",
                      "Camera & object motion blur: Full, Reduced (object blur off), or Off.")
    .allowed({"Full", "Reduced", "Off"});

REXCVAR_DEFINE_BOOL(sm_ssao, true, "SpaceMarine/Graphics",
                    "Screen-space ambient occlusion pass (#1).");

REXCVAR_DEFINE_STRING(sm_shadow_quality, "High", "SpaceMarine/Graphics",
                      "Shadow PCF filter quality shader LOD (#2): High, Medium, or Low.")
    .allowed({"High", "Medium", "Low"});

REXCVAR_DEFINE_STRING(sm_bloom, "Full", "SpaceMarine/Graphics",
                      "HDR bloom & glare pass (#4): Full, Reduced, or Off.")
    .allowed({"Full", "Reduced", "Off"});

REXCVAR_DEFINE_BOOL(sm_distortion, true, "SpaceMarine/Graphics",
                    "Screen-space heat haze / weapon distortion effects (#5).");

REXCVAR_DEFINE_BOOL(sm_dof, true, "SpaceMarine/Graphics",
                    "Depth of field post-processing pass (#6).");

REXCVAR_DEFINE_BOOL(sm_skin_blur, true, "SpaceMarine/Graphics",
                    "Character skin subsurface scattering blur pass (#7).");

REXCVAR_DEFINE_BOOL(sm_wocc_blur, true, "SpaceMarine/Graphics",
                    "World occlusion shadow blur pass (#9).");

REXCVAR_DEFINE_BOOL(sm_decals, true, "SpaceMarine/Graphics",
                    "Screen-space projected blood/scorch decals (#10).");

REXCVAR_DEFINE_STRING(sm_particles, "Full", "SpaceMarine/Graphics",
                      "Soft particle & FX complexity (#11): Full, Reduced, or Off.")
    .allowed({"Full", "Reduced", "Off"});

REXCVAR_DEFINE_STRING(sm_mesh_lod, "High", "SpaceMarine/Graphics",
                      "Static background detail culling threshold (#12): High, Medium, or Low.")
    .allowed({"High", "Medium", "Low"});

REXCVAR_DEFINE_BOOL(sm_cloth, true, "SpaceMarine/Graphics",
                    "Havok cloth simulation jobs (#13, CPU).");

REXCVAR_DEFINE_STRING(sm_texture_quality, "Full", "SpaceMarine/Graphics",
                      "Texture mip level quality (#14, restart required): Full or Half.")
    .allowed({"Full", "Half"});

namespace renut::gpu::sm_gfx {
namespace {

enum class ResMode : uint8_t { Full = 0, Medium = 1, Off = 2 };
enum class CasterMode : uint8_t { All = 0, World = 1, Characters = 2, NoProps = 3, Off = 4 };
enum class TriMode : uint8_t { Full = 0, Reduced = 1, Off = 2 };
enum class QualityMode : uint8_t { High = 0, Medium = 1, Low = 2 };

struct CachedState {
  ResMode world_shadow_res = ResMode::Full;
  ResMode local_shadow_res = ResMode::Full;
  CasterMode shadow_casters = CasterMode::All;
  TriMode motion_blur = TriMode::Full;
  QualityMode shadow_quality = QualityMode::High;
  TriMode bloom = TriMode::Full;
  TriMode particles = TriMode::Full;
  QualityMode mesh_lod = QualityMode::High;
  bool ssao = true;
  bool distortion = true;
  bool dof = true;
  bool skin_blur = true;
  bool wocc_blur = true;
  bool decals = true;
};

CachedState g_state;
std::atomic<bool> g_any_draw_hook{false};
std::atomic<bool> g_cloth_enabled{true};
std::atomic<bool> g_dirty{true};

ResMode ParseRes(const std::string &v) {
  if (v == "Medium") return ResMode::Medium;
  if (v == "Off") return ResMode::Off;
  return ResMode::Full;
}

CasterMode ParseCasters(const std::string &v) {
  if (v == "World") return CasterMode::World;
  if (v == "Characters") return CasterMode::Characters;
  if (v == "NoProps") return CasterMode::NoProps;
  if (v == "Off") return CasterMode::Off;
  return CasterMode::All;
}

TriMode ParseTri(const std::string &v) {
  if (v == "Reduced") return TriMode::Reduced;
  if (v == "Off") return TriMode::Off;
  return TriMode::Full;
}

QualityMode ParseQuality(const std::string &v) {
  if (v == "Medium") return QualityMode::Medium;
  if (v == "Low") return QualityMode::Low;
  return QualityMode::High;
}

void UpdateFromCvars(CachedState &dst) {
  dst.world_shadow_res = ParseRes(REXCVAR_GET(sm_world_shadow_res));
  dst.local_shadow_res = ParseRes(REXCVAR_GET(sm_local_shadow_res));
  dst.shadow_casters = ParseCasters(REXCVAR_GET(sm_shadow_casters));
  dst.motion_blur = ParseTri(REXCVAR_GET(sm_motion_blur));
  dst.shadow_quality = ParseQuality(REXCVAR_GET(sm_shadow_quality));
  dst.bloom = ParseTri(REXCVAR_GET(sm_bloom));
  dst.particles = ParseTri(REXCVAR_GET(sm_particles));
  dst.mesh_lod = ParseQuality(REXCVAR_GET(sm_mesh_lod));
  dst.ssao = REXCVAR_GET(sm_ssao);
  dst.distortion = REXCVAR_GET(sm_distortion);
  dst.dof = REXCVAR_GET(sm_dof);
  dst.skin_blur = REXCVAR_GET(sm_skin_blur);
  dst.wocc_blur = REXCVAR_GET(sm_wocc_blur);
  dst.decals = REXCVAR_GET(sm_decals);

  const bool any_draw =
      dst.world_shadow_res == ResMode::Off || dst.local_shadow_res == ResMode::Off ||
      dst.shadow_casters != CasterMode::All || dst.motion_blur != TriMode::Full ||
      dst.shadow_quality != QualityMode::High || dst.bloom != TriMode::Full ||
      dst.particles != TriMode::Full || dst.mesh_lod != QualityMode::High ||
      !dst.ssao || !dst.distortion || !dst.dof || !dst.skin_blur || !dst.wocc_blur || !dst.decals;
  g_any_draw_hook.store(any_draw, std::memory_order_relaxed);
  g_cloth_enabled.store(REXCVAR_GET(sm_cloth), std::memory_order_relaxed);
  g_dirty.store(false, std::memory_order_relaxed);
}

bool IsDecalPs(uint64_t h) {
  switch (h) {
    case 0x02B594A878B18A8Eull:
    case 0x090DBDF954AE3302ull:
    case 0x13E68D08844866BAull:
    case 0x194FAE183E0632F9ull:
    case 0x2298904B830954F5ull:
    case 0x2734A4F39B2CAC11ull:
    case 0x3D15493A09F0F628ull:
    case 0x6ED616B1CC1586DEull:
    case 0x779C3224E0231E26ull:
    case 0x80FE92A835C6238Full:
    case 0x8B2BBD89D57BDD99ull:
    case 0xBA9CF729499F9A05ull:
    case 0xE5FAFE58B6645649ull:
    case 0xEC009D57BA1DB446ull:
    case 0xF39FE906869BB82Full:
    case 0xF8FE140B30A987B3ull:
      return true;
    default:
      return false;
  }
}

}  // namespace

void Refresh() {
  g_cloth_enabled.store(REXCVAR_GET(sm_cloth), std::memory_order_relaxed);
  g_dirty.store(true, std::memory_order_release);
}

bool Latch() {
  const ResMode prev_world = g_state.world_shadow_res;
  const ResMode prev_local = g_state.local_shadow_res;
  UpdateFromCvars(g_state);
  const bool prev_world_med = (prev_world == ResMode::Medium);
  const bool now_world_med = (g_state.world_shadow_res == ResMode::Medium);
  const bool prev_local_med = (prev_local == ResMode::Medium);
  const bool now_local_med = (g_state.local_shadow_res == ResMode::Medium);
  return prev_world_med != now_world_med || prev_local_med != now_local_med;
}

bool AnyDrawHookActive() {
  if (g_dirty.load(std::memory_order_acquire))
    return true;
  return g_any_draw_hook.load(std::memory_order_relaxed);
}

bool DrawNeedsFullPath(uint64_t ps_hash, bool is_depth_only) {
  if (g_dirty.load(std::memory_order_acquire))
    UpdateFromCvars(g_state);
  if (is_depth_only) {
    return g_state.world_shadow_res == ResMode::Off || g_state.local_shadow_res == ResMode::Off ||
           g_state.shadow_casters != CasterMode::All;
  }
  if (g_state.mesh_lod != QualityMode::High)
    return true;
  if (!ps_hash)
    return false;
  if (g_state.shadow_quality != QualityMode::High && RemapShadowPs(ps_hash) != 0)
    return true;
  if (!g_state.ssao && (ps_hash == 0xE26F0CF4818FF658ull || ps_hash == 0xC60534C420A4D1C2ull))
    return true;
  if (g_state.bloom != TriMode::Full &&
      ((g_state.bloom == TriMode::Off && ps_hash == 0xDB2D817C82435030ull) ||
       ps_hash == 0xC86C4F4AEFFAFE93ull))
    return true;
  if (!g_state.distortion && (ps_hash == 0x180F99C722E5F52Eull || ps_hash == 0x44AA72156F4F48F9ull))
    return true;
  if (!g_state.dof && (ps_hash == 0xB5272682D2A341A1ull || ps_hash == 0x07CA30BE60C0C277ull))
    return true;
  if (g_state.motion_blur != TriMode::Full &&
      (ps_hash == 0x3F9DB6EEF26E2AC9ull || ps_hash == 0x59CC2FE64E75439Full ||
       (g_state.motion_blur == TriMode::Off && ps_hash == 0xD0D37E64933EE61Aull)))
    return true;
  if (!g_state.skin_blur && ps_hash == 0xABE2F0851FA6C6CCull)
    return true;
  if (!g_state.wocc_blur && ps_hash == 0xC9D7E4ADFC44718Cull)
    return true;
  if (!g_state.decals && IsDecalPs(ps_hash))
    return true;
  if (g_state.particles != TriMode::Full) {
    if (ps_hash == 0x11788828785E3FE7ull || ps_hash == 0xE64C6CDD1B0FA87Aull ||
        ps_hash == 0x0AD63664D2257D76ull)
      return true;
    if (g_state.particles == TriMode::Off &&
        (ps_hash == 0x52037CD7E0123E4Eull || ps_hash == 0x21C3C6A21F916AEDull))
      return true;
  }
  return false;
}

bool HalfTextureMipsOn() {
  static const bool half = (REXCVAR_GET(sm_texture_quality) == "Half");
  return half;
}

RenderScale ShadowScaleForSize(uint32_t width) {
  const ResMode mode = (width >= 768) ? g_state.world_shadow_res : g_state.local_shadow_res;
  return mode == ResMode::Medium ? RenderScale{1} : RenderScale{0};
}

uint64_t RemapShadowPs(uint64_t ps_hash) {
  if (g_state.shadow_quality == QualityMode::High)
    return 0;
  if (g_state.shadow_quality == QualityMode::Medium) {
    return (ps_hash == 0x3C0571C8E43E0CB5ull) ? 0x2B74AF9F2FBEE4A0ull : 0;
  }
  switch (ps_hash) {
    case 0x3C0571C8E43E0CB5ull:
    case 0x2B74AF9F2FBEE4A0ull:
    case 0xCEBE25D47EFF64E8ull:
    case 0xAFA78C16E9CEDB79ull:
      return 0xF0139AC4EECC5B64ull;
    default:
      return 0;
  }
}

DrawAction EvaluateDraw(uint64_t ps_hash, bool is_depth_only_shadow, uint32_t target_w, uint32_t target_h,
                        bool has_color, bool has_depth, bool depth_test_on, bool is_skinned,
                        uint32_t prim_count) {
  if (g_dirty.load(std::memory_order_acquire))
    UpdateFromCvars(g_state);

  if (is_depth_only_shadow && target_w == target_h) {
    if (target_w >= 768 && g_state.world_shadow_res == ResMode::Off)
      return DrawAction::Skip;
    if (target_w < 768 && g_state.local_shadow_res == ResMode::Off)
      return DrawAction::Skip;
    switch (g_state.shadow_casters) {
      case CasterMode::Off:
        return DrawAction::Skip;
      case CasterMode::World:
        if (is_skinned) return DrawAction::Skip;
        break;
      case CasterMode::Characters:
        if (!is_skinned) return DrawAction::Skip;
        break;
      case CasterMode::NoProps:
        if (!is_skinned && prim_count < 200) return DrawAction::Skip;
        break;
      case CasterMode::All:
        break;
    }
  }

  if (ps_hash) {
    if (!g_state.ssao && (ps_hash == 0xE26F0CF4818FF658ull || ps_hash == 0xC60534C420A4D1C2ull))
      return DrawAction::ClearWhite;

    if (g_state.bloom == TriMode::Off) {
      if (ps_hash == 0xDB2D817C82435030ull || ps_hash == 0xC86C4F4AEFFAFE93ull)
        return DrawAction::ClearBlack;
    } else if (g_state.bloom == TriMode::Reduced) {
      if (ps_hash == 0xC86C4F4AEFFAFE93ull)
        return DrawAction::Skip;
    }

    if (!g_state.distortion && (ps_hash == 0x180F99C722E5F52Eull || ps_hash == 0x44AA72156F4F48F9ull))
      return DrawAction::Skip;

    if (!g_state.dof && (ps_hash == 0xB5272682D2A341A1ull || ps_hash == 0x07CA30BE60C0C277ull))
      return DrawAction::ClearBlack;

    if (g_state.motion_blur == TriMode::Off) {
      if (ps_hash == 0x3F9DB6EEF26E2AC9ull)
        return DrawAction::Skip;
      if (ps_hash == 0xD0D37E64933EE61Aull || ps_hash == 0x59CC2FE64E75439Full)
        return DrawAction::ClearBlack;
    } else if (g_state.motion_blur == TriMode::Reduced) {
      if (ps_hash == 0x3F9DB6EEF26E2AC9ull || ps_hash == 0x59CC2FE64E75439Full)
        return DrawAction::Skip;
    }

    if (!g_state.skin_blur && ps_hash == 0xABE2F0851FA6C6CCull)
      return DrawAction::Skip;

    if (!g_state.wocc_blur && ps_hash == 0xC9D7E4ADFC44718Cull)
      return DrawAction::ClearWhite;

    if (!g_state.decals && IsDecalPs(ps_hash))
      return DrawAction::Skip;

    if (g_state.particles != TriMode::Full) {
      if (ps_hash == 0x11788828785E3FE7ull || ps_hash == 0xE64C6CDD1B0FA87Aull ||
          ps_hash == 0x0AD63664D2257D76ull)
        return DrawAction::Skip;
      if (g_state.particles == TriMode::Off &&
          (ps_hash == 0x52037CD7E0123E4Eull || ps_hash == 0x21C3C6A21F916AEDull))
        return DrawAction::Skip;
    }
  }

  if (g_state.mesh_lod != QualityMode::High && has_color && has_depth && depth_test_on && !is_skinned &&
      prim_count > 4 && ps_hash != 0x6778C044744E2F27ull) {
    const uint32_t cutoff = (g_state.mesh_lod == QualityMode::Low) ? 160u : 64u;
    if (prim_count < cutoff)
      return DrawAction::Skip;
  }

  return DrawAction::Keep;
}

}  // namespace renut::gpu::sm_gfx

extern "C" bool SmClothEnabled(void) {
  return renut::gpu::sm_gfx::g_cloth_enabled.load(std::memory_order_relaxed);
}

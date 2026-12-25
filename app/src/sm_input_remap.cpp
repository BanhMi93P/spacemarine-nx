#include "sm_input_remap.h"

#include <algorithm>
#include <cstdint>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/platform.h>

REXCVAR_DEFINE_BOOL(sm_remap_gameplay_buttons, true, "Input",
                    "Remap Space Marine gameplay actions for Switch layout: Y=Strike, X=Stun/Alt Strike, "
                    "A=Use/Execute, B=Evade/Jump Pack (menus keep Switch A=Confirm, B=Back).");

#if REX_PLATFORM_SWITCH
REXCVAR_DECLARE(bool, input_xbox_layout);
#endif

namespace {

inline uint32_t ReadBE32(const uint8_t* p) {
  return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | uint32_t(p[3]);
}

inline void WriteBE32(uint8_t* p, uint32_t v) {
  p[0] = uint8_t((v >> 24) & 0xFF);
  p[1] = uint8_t((v >> 16) & 0xFF);
  p[2] = uint8_t((v >> 8) & 0xFF);
  p[3] = uint8_t(v & 0xFF);
}

// Space Marine Action IDs (verified from sub_826C8BE0) & Physical Pad IDs (sub_823DB3F8 / sub_82F2C2D0):
//   Actions:
//     48 = BUTTON_ABILITY_MELEE (Strike)
//     49 = BUTTON_ABILITY_MELEE_HEAVY (Stun / Alt Strike)
//     58 = BUTTON_ABILITY_CONTEXTINTERACT (Use / Execute)
//     59 = BUTTON_ABILITY_CONTEXTMOTION (Evade / Jump Pack)
//     60 = BUTTON_ABILITY_CONTEXTMOTIONATTACK (Jump Pack / Motion Attack)
//   Physical Xbox 360 Pad Button IDs in KeyCombo (3 x be_u32 + be_u32 count at +12):
//     20 = A, 21 = B, 22 = X, 23 = Y
//   Note: Menus do NOT go through ActionBinding combat actions and keep input_xbox_layout = false
//   so Switch A stays Confirm and Switch B stays Back!
bool IsRemappedCombatAction(uint32_t action_idx) {
  return action_idx == 48 || action_idx == 49 || action_idx == 58 || action_idx == 59 || action_idx == 60;
}

}  // namespace

extern "C" void SmRemapActionCombo(uint8_t* base, uint32_t action_idx, uint32_t combo_va) {
  if (!base || !combo_va || !IsRemappedCombatAction(action_idx))
    return;
  if (!REXCVAR_GET(sm_remap_gameplay_buttons))
    return;
#if REX_PLATFORM_SWITCH
  if (REXCVAR_GET(input_xbox_layout))
    return;
#endif

  uint8_t* combo = base + combo_va;
  const uint32_t count = std::min<uint32_t>(ReadBE32(combo + 12), 3u);
  for (uint32_t i = 0; i < count; ++i) {
    uint8_t* slot = combo + i * 4;
    const uint32_t btn = ReadBE32(slot);
    if (btn == 20u) {
      WriteBE32(slot, 21u);  // Xbox A <-> Xbox B -> Switch A = Use/Execute, Switch B = Evade
    } else if (btn == 21u) {
      WriteBE32(slot, 20u);
    } else if (btn == 22u) {
      WriteBE32(slot, 23u);  // Xbox X <-> Xbox Y -> Switch Y = Strike, Switch X = Stun
    } else if (btn == 23u) {
      WriteBE32(slot, 22u);
    }
  }
}

// Permanent hook for sub_82620E28 (CopyInputLayoutToActionMap):
//   r3 = layout_idx
//   r4 = layouts_vec (be_u32 l_begin at +0, be_u32 l_end at +4; stride 20 B;
//                     each layout entry has be_u32 s_begin at +0, s_end at +4)
//   r5 = dst_map     (be_u32 dst_base at +0)
// Called by sub_82621118-path and sub_82620F00 (patched to call sub_82620E28).
REX_EXTERN(__imp__sub_82620E28);
REX_HOOK_RAW(sub_82620E28) {
  const uint32_t layout_idx = ctx.r3.u32;
  const uint32_t layouts_vec = ctx.r4.u32;
  const uint32_t dst_map = ctx.r5.u32;

  __imp__sub_82620E28(ctx, base);

  if (!base || !layouts_vec || !dst_map)
    return;

  const uint32_t l_begin = ReadBE32(base + layouts_vec);
  const uint32_t l_end = ReadBE32(base + layouts_vec + 4u);
  if (l_end <= l_begin)
    return;
  const uint32_t layout_count = (l_end - l_begin) / 20u;
  if (layout_idx >= layout_count)
    return;

  const uint32_t layout_va = l_begin + layout_idx * 20u;
  const uint32_t s_begin = ReadBE32(base + layout_va);
  const uint32_t s_end = ReadBE32(base + layout_va + 4u);
  if (s_end <= s_begin)
    return;
  const uint32_t num_actions = (s_end - s_begin) / 80u;

  const uint32_t dst_base = ReadBE32(base + dst_map);
  if (!dst_base || dst_base == s_begin)
    return;

  static constexpr uint32_t kRemappedActions[] = {48u, 49u, 58u, 59u, 60u};
  for (uint32_t act : kRemappedActions) {
    if (act >= num_actions)
      continue;
    const uint32_t entry_va = dst_base + act * 80u;
    const uint32_t slot_count = std::min<uint32_t>(ReadBE32(base + entry_va + 64u), 2u);
    for (uint32_t slot = 0; slot < slot_count; ++slot) {
      SmRemapActionCombo(base, act, entry_va + slot * 32u);
    }
  }
}

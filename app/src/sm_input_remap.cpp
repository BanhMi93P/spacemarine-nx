#include "sm_input_remap.h"

#include <algorithm>
#include <cstdint>

#include <rex/cvar.h>

REXCVAR_DEFINE_BOOL(sm_remap_gameplay_buttons, true, "Input",
                    "Remap Space Marine gameplay actions for Switch layout: Y=Strike, X=Stun/Alt Strike, "
                    "A=Use/Execute, B=Evade/Jump Pack (menus keep Switch A=Confirm, B=Back).");

REXCVAR_DECLARE(bool, input_xbox_layout);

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
  if (!REXCVAR_GET(sm_remap_gameplay_buttons) || REXCVAR_GET(input_xbox_layout))
    return;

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

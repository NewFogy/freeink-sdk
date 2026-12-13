#pragma once

#include <cstdint>

namespace freeink {

// The e-paper panel is 960x540 landscape. Its run-time turn is 0 (as built) or 2 (half a turn);
// a quarter turn would make the driver treat it as portrait and misdraw. Anything else is
// ignored by the driver. Source: our choice, from the panel size (SPEC-draft.md, Constraints).
constexpr bool panelRotationIsSupported(uint8_t quarterTurns) { return quarterTurns == 0 || quarterTurns == 2; }

}  // namespace freeink

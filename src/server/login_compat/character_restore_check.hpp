#pragma once
#include "eternity/game/vertical_persistence.hpp"

namespace ep45::world {
// Diagnostic only. Rejects any lost/relocated raw item, incomplete cache or
// divergent core on a clean test character; never alters original load rules.
void check_restored_character(const eternity::game::VerticalPersistenceSelection&);
}

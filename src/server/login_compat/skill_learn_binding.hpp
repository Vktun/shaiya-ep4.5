#pragma once
#include "live_world_binding.hpp"
#include "eternity/game/user_skill_runtime_learn.hpp"

namespace ep45::world {
// Invoke on the world strand inside the retained admitted session's gameplay
// dispatch. All passed owners (including the mutable PlayerCore and actual
// passive/log/clock services) must survive synchronous callbacks. No packet
// parsing or alternate skill rules here. A partial failure is not retryable.
void learn_retained_skill(Root::Strand,const std::shared_ptr<SessionOwner>&,
    const std::shared_ptr<eternity::game::VerticalWorldSession>&,
    eternity::game::UserSkillRuntime&,eternity::game::PlayerCore&,
    std::int32_t skill_id,std::int32_t level,eternity::game::UserSkillLearnWorld&);
}

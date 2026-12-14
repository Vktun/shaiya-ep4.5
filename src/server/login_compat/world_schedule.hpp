#pragma once
#include "combat_zone_binding.hpp"
#include "mob_phase_binding.hpp"
#include "rebirth_binding.hpp"
#include "eternity/game/world_send_composition.hpp"
#include <memory>

namespace ep45::world {
namespace game = eternity::game;
using SendComposition = game::WorldSendComposition<Root,game::VerticalWorldSession>;

// All providers operate on the actual retained world. No skipped gameplay
// phases, synthetic packet success, or second scheduler are installed.
struct WorldScheduleInputs {
    std::shared_ptr<game::PrimaryFramePrefixServices> frame;
    ResolveCombatWorld user_attack; // Equipment-aware route only.
    std::shared_ptr<NativeMobPhase> mobs;
    ResolveRebirthTimeout rebirth;
    std::shared_ptr<game::PrimaryNpcIdleServices> npcs;
    std::shared_ptr<game::PrimaryQuestPhaseServices> quests;
    std::shared_ptr<game::PrimaryWeatherServices> weather;
    std::shared_ptr<game::WorldRankServices> rank;
    std::shared_ptr<game::WorldMarketServices> market;
    std::shared_ptr<game::WorldKillCountServices> kill_count;
    std::shared_ptr<game::WorldKillCountTimerServices> kill_timer;
    std::shared_ptr<game::WorldSendServices> zone_send;
    std::shared_ptr<game::PrimaryLogoutServices> logout;
    std::shared_ptr<game::WorldDbUpdateServices> database;
    std::shared_ptr<game::WorldSendGuildServices> guild;

    SendComposition::Global::RetainUnreserved retain_unreserved;
    SendComposition::Global::Flush send_now, send_priority_and_reset;
    SendComposition::Lost::ConnectedTick connected_tick;

    std::shared_ptr<std::atomic<std::uint32_t>> db_heartbeat;
    game::WorldFrameDriver::OverrunCounter db_overruns, send_overruns;
    // Must come from the verified original service configuration.
    std::uint32_t send_period_ms = 0;
};

// Validates every provider before root construction and installs the three
// original drivers on the same world strand. Returns an unstarted root so
// callers retain it even if start() fails and cleanup must be retried.
// Do not pass a separate RootInputs.update: this composition owns that path.
std::shared_ptr<Root> compose_scheduled_root(
    Root::Strand strand, const std::shared_ptr<SessionOwner>& owner,
    RootInputs inputs, WorldScheduleInputs schedule);
}

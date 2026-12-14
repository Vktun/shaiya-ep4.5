#include "world_schedule.hpp"
#include <stdexcept>
#include <utility>

namespace ep45::world {
namespace {
void validate(const WorldScheduleInputs& s) {
    if (!s.frame || !s.user_attack || !s.mobs || !s.npcs || !s.quests ||
        !s.weather || !s.rank || !s.market || !s.kill_count || !s.kill_timer ||
        !s.zone_send || !s.logout || !s.database || !s.guild ||
        !s.retain_unreserved || !s.send_now || !s.send_priority_and_reset ||
        !s.connected_tick || !s.db_heartbeat || !s.db_overruns || !s.send_overruns ||
        !s.send_period_ms || s.send_period_ms > 0x7fffffffU)
        throw std::invalid_argument("Incomplete live world schedule");
}
}

std::shared_ptr<Root> compose_scheduled_root(
    Root::Strand strand, const std::shared_ptr<SessionOwner>& owner,
    RootInputs inputs, WorldScheduleInputs s) {
    if (!strand.running_in_this_thread() || !owner || !inputs.failure ||
        !inputs.overruns || inputs.update)
        throw std::invalid_argument("Scheduled root requires its real strand and failure owner");
    validate(s);
    // The frame driver samples this same steady-clock epoch internally.
    const std::function<std::uint32_t()> tick = game::world_frame_tick_ms;
    const auto failure = inputs.failure;
    inputs.update = [tick](Root& root, std::uint32_t now) {
        const auto result = root.update_active_frame(now, tick);
        if (!result.completed && root.world_send_running())
            throw std::runtime_error("Live world frame interrupted before shutdown");
        return result.completed && root.world_send_running();
    };
    auto root = compose_root(strand, owner, std::move(inputs));

    // Same packet provider for the active packet pass and frame prefix;
    // upstream selects exactly one active-list path per frame.
    root->bind_active_packet_phase(s.frame);
    root->bind_primary_frame_prefix(std::move(s.frame));
    root->bind_primary_user_attack_phase(std::move(s.user_attack));
    root->bind_primary_mob_phase(std::move(s.mobs));
    root->bind_primary_npc_idle_phase(std::move(s.npcs));
    root->bind_primary_quest_phase(std::move(s.quests));
    root->bind_primary_weather_phase(std::move(s.weather));
    root->bind_rank_phase(std::move(s.rank));
    root->bind_market_phase(std::move(s.market));
    root->bind_kill_count_phase(std::move(s.kill_count));
    root->bind_world_kill_count_timer(std::move(s.kill_timer));
    root->bind_send_phase(std::move(s.zone_send));

    // DB loop owns logout deadlines and the original experience-event pass.
    root->bind_primary_logout_phase(std::move(s.logout));
    root->bind_world_db_driver(std::move(s.database), std::move(s.db_heartbeat),
                               std::move(s.db_overruns), tick, failure);

    // World send loop uses the actual admission list through the canonical
    // retained composition. Do not invoke update_admission again in a zone frame.
    auto remaining = std::make_shared<game::WorldSendRetainedRemaining<Root>>(
        root, std::move(s.guild));
    SendComposition::Inputs send{
        std::move(s.retain_unreserved), std::move(s.send_now),
        std::move(s.send_priority_and_reset), std::move(s.connected_tick),
        std::move(remaining), tick, s.send_period_ms, std::move(s.send_overruns), failure
    };
    SendComposition::bind(root, std::move(send));
    return root;
}
}

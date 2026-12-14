#include "world_schedule.hpp"
#include "zone_selector.hpp"
#include "world_frame_order.hpp"
#include <stdexcept>
#include <utility>

namespace ep45::world {
namespace {
using runtime::FramePhase;
using runtime::FrameStep;
FrameStep status(bool complete,bool ran=true){
    return !complete?FrameStep::interrupted:ran?FrameStep::ran:FrameStep::skipped;
}
template<class R> FrameStep timed(R value){
    return status(value!=R::interrupted,value==R::completed);
}
FrameStep run_phase(Root& root,const Root::Strand& strand,
    const std::shared_ptr<SessionOwner>& owner,const ResolveCombatWorld& attack,
    std::uint32_t now,const std::function<std::uint32_t()>& tick,FramePhase phase,bool dirty){
    if(!root.world_send_running())return FrameStep::interrupted;
    switch(phase){
        case FramePhase::packets:return status(root.update_active_packet_phase());
        case FramePhase::player_attack:
            return status(root.visit_active_zones([&](game::RuntimeZone& zone){
                if(root.world_send_running())poll_equipment_attack_zone(strand,owner,zone,now,attack);
            })&&root.world_send_running());
        case FramePhase::effects:{
            const auto r=root.update_active_effect_phases(now);return status(r.completed,r.ran);}
        case FramePhase::mob_npc_attack:{
            const auto r=root.update_active_mob_npc_attack(now);return status(r.completed,r.ran);}
        case FramePhase::mob_idle:return timed(root.update_active_mob_phase(now));
        case FramePhase::npc_idle:return timed(root.update_active_npc_idle_phase(now));
        case FramePhase::items:return timed(root.update_active_item_phase(now));
        case FramePhase::quests:return timed(root.update_active_quest_phase(now));
        case FramePhase::weather:return timed(root.update_active_weather_phase(now));
        case FramePhase::rank:return timed(root.update_rank_phase(now));
        case FramePhase::market:return status(root.update_market_phase(now)!=game::WorldMarketResult::interrupted);
        case FramePhase::kill_count:return status(root.update_kill_count()!=game::WorldKillCountResult::interrupted);
        case FramePhase::obelisk:return status(root.update_obelisk_reset(tick)!=game::WorldObeliskResetResult::interrupted);
        case FramePhase::send:return status(root.update_send_phase(dirty));
        case FramePhase::instance_cleanup:return status(root.update_instance_cleanup(now)!=game::InstanceCleanupResult::interrupted);
    }
    throw std::logic_error("Unknown live frame phase");
}
void validate(const WorldScheduleInputs& s) {
    if (!s.frame || !s.user_attack || !s.mobs || !s.rebirth || !s.npcs || !s.quests ||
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
        !inputs.overruns || !inputs.selector || inputs.update)
        throw std::invalid_argument("Scheduled root requires its real strand and failure owner");
    validate(s);
    if(!inputs.mob_pool||!s.mobs->uses_pool(*inputs.mob_pool))
        throw std::invalid_argument("Mob frame and root must share actual pool");
    s.frame=bind_native_mob_frame(std::move(s.frame),s.mobs,
        bind_rebirth_timeout(strand,owner,std::move(s.rebirth)));
    // The frame driver samples this same steady-clock epoch internally.
    const std::function<std::uint32_t()> tick = game::world_frame_tick_ms;
    const auto failure = inputs.failure;
    const auto selector=inputs.selector;
    std::weak_ptr<SessionOwner> weak=owner;
    inputs.update = [tick,strand,selector,weak,attack=std::move(s.user_attack),
                     order=runtime::WorldFrameOrder{}](Root& root,std::uint32_t now) mutable {
        auto retained=weak.lock();
        if(!retained||&root.sessions()!=&retained->registry())
            throw std::logic_error("Frame lost actual session owner");
        const bool promoted=selector->observe_promotions(root);
        const bool completed=order.update(now,promoted,[&](FramePhase phase,bool dirty){
            return run_phase(root,strand,retained,attack,now,tick,phase,dirty);
        });
        if(!completed&&root.world_send_running())
            throw std::runtime_error("Live world frame interrupted before shutdown");
        return completed&&root.world_send_running();
    };
    auto root = compose_root(strand, owner, std::move(inputs));

    // Same packet provider for the active packet pass and frame prefix;
    // upstream selects exactly one active-list path per frame.
    root->bind_active_packet_phase(s.frame);
    root->bind_primary_frame_prefix(std::move(s.frame));
    // Do not bind the legacy phase: old combined frame API cannot run it.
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

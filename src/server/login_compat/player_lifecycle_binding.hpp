#pragma once
#include "live_world_binding.hpp"
#include "zone_object_services.hpp"
#include "actor_scene_binding.hpp"
#include "eternity/game/mob_targeting_lifecycle_ordinary.hpp"
#include "eternity/game/mob_targeting_lifecycle.hpp"
#include <memory>

namespace ep45::world {
// Per-session bridge for the recovered ordinary Death and Rebirth paths.
// The caller retains the exact session/Actor, scene and zone dependencies
// across synchronous callbacks, including transfer. Remaining movement,
// logging, social and original request-selection operations are real ports.
class RetainedDeathLifecycle : public game::MobTargetingOrdinaryDeathWorld,
                              public game::MobTargetingLifecycleWorld {
public:
    RetainedDeathLifecycle(Root::Strand,game::VerticalWorldSession&,
        std::shared_ptr<ZoneObjectPools>,std::shared_ptr<const game::WorldAssets>,
        std::shared_ptr<game::WorldNativeSendPorts>);
    bool matches(game::VerticalWorldSession&)const noexcept;
    bool uses_assets(const game::WorldAssets& assets)const noexcept{return assets_.get()==&assets;}
    game::GameLogSubject subject(const game::Actor&)const final;
    bool map_present(std::int32_t) final;
    void send_cell_view(game::Actor&,const eternity::net::Packet&) final;
    std::int32_t& death_penalty(game::Actor&) noexcept final;
    std::uint32_t& soul_state(game::Actor&) noexcept final;
    std::uint32_t& rebirth_deadline(game::Actor&) noexcept final;
    std::uint32_t& rebirth_code(game::Actor&) noexcept final;
    void replace_resources(game::Actor&,game::PlayerResources) final;
    void reset_damage(game::Actor&) final;
    std::uint8_t presentation_motion(const game::Actor&)const final;
    void presentation_motion(game::Actor&,std::uint8_t) final;
    void enter_dead(game::Actor&) final;
    std::optional<std::uint32_t> find_dead(game::Actor&,std::uint32_t) final;
    void leave_dead(game::Actor&,std::uint32_t) final;
    void send_recover_change(game::Actor&,game::PlayerResources) final;

    // Called only by an evidence-backed rebirth selection/timeout owner.
    // Never interpret an unverified opcode or infer a destination here.
    void rebirth(const game::UserPosition&,std::int32_t kind,std::int32_t map,bool restore);
private:
    void require_actor(const game::Actor&)const;
    game::ActorDeathMetadata& metadata(game::Actor&) noexcept;
    Root::Strand strand_;
    game::VerticalWorldSession& session_;
    game::Actor& actor_;
    std::shared_ptr<ZoneObjectPools> pools_;
    std::shared_ptr<const game::WorldAssets> assets_;
    std::shared_ptr<game::WorldNativeSendPorts> send_;
    bool rebirthing_=false;
};
}

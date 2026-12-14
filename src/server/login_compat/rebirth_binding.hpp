#pragma once
#include "player_lifecycle_binding.hpp"
#include "eternity/game/vertical_combat_scheduler_zone.hpp"
#include <functional>
#include <memory>

namespace ep45::world {
struct SoulInputs {
    std::shared_ptr<void> lifetime;
    std::shared_ptr<game::PlayerCore> player;
    std::shared_ptr<const game::WorldAssets> assets;
    std::shared_ptr<game::RandomSource> random;
    std::shared_ptr<RetainedDeathLifecycle> lifecycle;
    // Same real party registry/lock/leader provider, not another party list.
    std::shared_ptr<game::VerticalCombatPartySoulWorld> party;
    std::function<std::int32_t(const game::Actor&)> blessing_reduction;
    std::function<std::pair<game::UserPosition,std::int32_t>(const game::Actor&)> bind_scratch;
    // Original ultimate-mode item/logout continuation, NOT ordinary rebirth.
    std::function<void(game::Actor&)> ultimate_item_soul;
};

class RetainedSoulWorld final:public game::VerticalCombatUltimateSoulWorld {
public:
    RetainedSoulWorld(Root::Strand,std::weak_ptr<SessionOwner>,
                      game::VerticalWorldSession&,SoulInputs);
    bool matches(game::VerticalWorldSession&)const noexcept;
    const game::WorldAssets& assets()const noexcept{return *p_.assets;}
    RetainedDeathLifecycle& lifecycle()const noexcept{return *p_.lifecycle;}
    std::shared_ptr<game::PartyRegistryParty> retain_party(game::PartyNormalMembership&)override;
    game::VerticalCombatSoulLeader retain_leader(game::PartyMembershipUser&)override;
    game::PartyMembershipWorld& membership_world()override;
    game::UserPosition leader_position(const game::Actor&)override;
    void drop_experience(game::Actor&,std::int32_t)override;
    game::MobTargetingLifecycleWorld& rebirth_world(game::Actor&)override;
    std::pair<game::UserPosition,std::int32_t> bind_scratch(const game::Actor&)override;
    void bind_from_zone(game::Actor&,game::UserPosition&,std::int32_t&)override;
    void bind_from_map(game::Actor&,std::uint16_t,game::UserPosition&)override;
    game::UserPosition actor_position(const game::Actor&)override;
    void ultimate_item_soul(game::Actor&)override;
private:
    void check(const game::Actor&)const;
    Root::Strand strand_;std::weak_ptr<SessionOwner> owner_;
    game::VerticalWorldSession& session_;game::Actor& actor_;
    SoulInputs p_;game::VerticalCombatLiveMapBindings map_;
};

struct RebirthTimeoutInputs {
    std::shared_ptr<void> lifetime;
    std::shared_ptr<RetainedSoulWorld> soul;
    std::shared_ptr<game::VerticalCombatRecoveryZoneServices> recovery;
    std::shared_ptr<game::VerticalCombatVehicleItemRecords> vehicle;
    std::function<std::array<std::uint8_t,101>(const game::Actor&)> log_scratch;
};
using ResolveRebirthTimeout=std::function<RebirthTimeoutInputs(game::VerticalWorldSession&)>;
using RebirthFrame=std::function<void(game::RuntimeZone&,game::Actor&,std::uint32_t)>;
RebirthFrame bind_rebirth_timeout(Root::Strand,std::weak_ptr<SessionOwner>,ResolveRebirthTimeout);
}

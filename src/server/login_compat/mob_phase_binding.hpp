#pragma once
#include "live_world_binding.hpp"
#include "mob_attack_binding.hpp"
#include "rebirth_binding.hpp"
#include "eternity/game/vertical_mobs.hpp"
#include "eternity/game/world_primary_frame_prefix.hpp"
#include "eternity/game/world_assets.hpp"
#include <memory>
#include <functional>

namespace ep45::world {
namespace game=eternity::game;
// Real initialized zone owners. Retain a single instance for the zone's entire
// active lifetime; destroy before the paired grids/map are released or reused.
// All per-subject AI/attack/return state comes from the supplied actual owners.
struct NativeMobZoneInputs {
    std::shared_ptr<void> lifetime;
    std::shared_ptr<const game::WorldAssets> assets;
    std::shared_ptr<const game::MobTargetingBindingCatalog> catalog;
    std::shared_ptr<game::MicrosoftRandom> random;
    std::shared_ptr<game::MobInitPorts> init;
    std::shared_ptr<game::MobAiStateServices> stack;
    std::shared_ptr<game::VerticalMobsAiStateOwners> ai;
    std::shared_ptr<game::VerticalMobsReturnDependencies> returns;
    std::shared_ptr<game::VerticalMobsActorCombatWorld> combat;
    std::shared_ptr<RetainedMobAttacks> attacks;
    std::shared_ptr<game::LinkedMobWorld> linked;
    std::function<void(game::RuntimeZone&,std::uint32_t)> traps;
};

class NativeMobZone final {
public:
    NativeMobZone(game::RuntimeZone&,NativeMobZoneInputs);
    game::PrimaryMobBindings idle_bindings(game::RuntimeZone&);
    void attack(game::RuntimeZone&,game::MobRuntime&,std::uint32_t);
    void traps(game::RuntimeZone&,std::uint32_t);
    bool uses_init(const game::MobInitPorts& init)const noexcept{return inputs_.init.get()==&init;}
private:
    void check(const game::RuntimeZone&)const;
    game::RuntimeZone& zone_;
    const game::ConfiguredMap* map_;
    game::ZoneMobs* mobs_;
    game::ZoneUsers* users_;
    NativeMobZoneInputs inputs_;
    std::unique_ptr<game::VerticalMobsNativeZoneIdle> idle_;
};

// The real world owner retains zone graphs and pins mob allocations against
// recycle. MobPool::is_prepared alone is not a pin. Resolve must not mutate
// membership and must return the same graph for every phase of that zone.
class NativeMobPhase final:public game::PrimaryMobPhaseServices,
                           public game::ZoneMobAttackServices {
public:
    using Resolve=std::function<NativeMobZone&(game::RuntimeZone&)>;
    using Retain=std::function<std::shared_ptr<void>(game::MobRuntime&)>;
    NativeMobPhase(Root::Strand,game::MobPool&,std::shared_ptr<game::MobInitPorts>,
                   std::shared_ptr<void> lifetime,Resolve,Retain);
    bool uses_pool(const game::MobPool& pool)const noexcept{return &pool_==&pool;}
    game::PrimaryMobBindings bindings(game::RuntimeZone&) override;
    std::shared_ptr<void> retain_idle_mob(game::MobRuntime&) override;
    std::shared_ptr<void> retain_attack_mob(game::MobRuntime&) override;
    void update_attack_mob(game::RuntimeZone&,game::MobRuntime&,std::uint32_t) override;
    void update_traps(game::RuntimeZone&,std::uint32_t) override;
private:
    void require_strand()const;
    NativeMobZone& resolve(game::RuntimeZone&);
    std::shared_ptr<void> retain(game::MobRuntime&);
    Root::Strand strand_;game::MobPool& pool_;
    std::shared_ptr<game::MobInitPorts> init_;
    std::shared_ptr<void> lifetime_;Resolve resolve_;Retain retain_;
};

// The packet/effect prefix still delegates to real services; only the mob
// attack slot is bound here. No alternate attack scheduler can run.
std::shared_ptr<game::PrimaryFramePrefixServices> bind_native_mob_frame(
    std::shared_ptr<game::PrimaryFramePrefixServices>,std::shared_ptr<NativeMobPhase>,RebirthFrame);
}

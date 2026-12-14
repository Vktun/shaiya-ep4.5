#pragma once
#include "combat_zone_binding.hpp"
#include "eternity/game/vertical_combat_retarget.hpp"
#include "eternity/game/vertical_combat_item_option_bound.hpp"
#include "eternity/game/vertical_combat_scheduler_target.hpp"
#include "eternity/game/vertical_combat_ranged_passive.hpp"
#include "eternity/game/world_assets.hpp"
#include "eternity/game/user_priority_area.hpp"
#include "eternity/game/vertical_world_session.hpp"
#include "eternity/game/user_skill_runtime_equipment.hpp"
#include "eternity/game/vertical_combat_skill_view.hpp"
#include <algorithm>
#include "eternity/game/mob_drops_delivery.hpp"
#include "eternity/game/item_ids.hpp"
#include "eternity/game/mob_drops_catalog.hpp"
#include "eternity/game/mob_drops_sequence.hpp"
#include <optional>
#include <stdexcept>
#include <utility>
#include <array>
#include <functional>
#include <memory>

namespace ep45::world {

// A read-only, canonical weapon/shield borrow. A value-only mirror is not
// absence: fail closed rather than accepting or denying a skill incorrectly.
// Caller holds the Actor/pool/catalog and forbids destructive reentry while
// the upstream eligibility function consumes this synchronous pointer.
inline const game::GroundItem* retained_skill_equipment(game::Actor& actor,
    std::uint16_t slot,const game::ItemDefinitions& definitions,game::GroundItemPool& pool) {
    if(slot!=5&&slot!=6) throw std::out_of_range("Original skill equipment slot");
    auto held=actor.retained_inventory_item(0,slot);
    if(!held) {
        if(!actor.inventory_slot_empty(0,slot))
            throw std::logic_error("Skill equipment has only a value mirror");
        return nullptr;
    }
    auto* item=held->item;
    if(!item||held->pool!=&pool||!pool.is_allocated(*item)||item->zone||item->cell||
       item->item.bag!=0||item->item.slot!=slot||!item->definition||
       definitions.find(item->item.type,item->item.type_id)!=item->definition||
       item->item.id!=item->definition->id)
        throw std::logic_error("Foreign or detached skill equipment");
    const auto& inventory=actor.inventory();
    const auto matches=[&](const game::PlayerItem& row){return row.bag==0&&row.slot==slot;};
    const auto mirror=std::find_if(inventory.begin(),inventory.end(),matches);
    if(mirror==inventory.end()||std::count_if(inventory.begin(),inventory.end(),matches)!=1||
       mirror->uid!=item->item.uid||mirror->id!=item->item.id||
       mirror->type!=item->item.type||mirror->type_id!=item->item.type_id)
        throw std::logic_error("Skill equipment mirror identity mismatch");
    return item;
}

// Reuse upstream final resource/equipment/readiness ordering, including the
// original rejection packet and weapon permission table. Other effect/use
// and range services remain mandatory. Never construct a second Actor.
class RetainedSkillEligibilityServices:public game::UserSkillRuntimeEligibilityServices {
public:
    RetainedSkillEligibilityServices(game::Actor& actor,
        std::shared_ptr<const game::WorldAssets> assets,std::shared_ptr<game::GroundItemPool> pool)
        :actor_(actor),assets_(std::move(assets)),pool_(std::move(pool)) {
        if(!assets_||!pool_) throw std::invalid_argument("Missing skill equipment owners");
    }
    bool matches(const game::Actor& actor,const game::WorldAssets& assets,
                 const game::GroundItemPool& pool) const noexcept {
        return &actor_==&actor&&assets_.get()==&assets&&pool_.get()==&pool;
    }
    const game::GroundItem* equipped(game::Actor& actor,std::uint16_t slot) final {
        if(&actor!=&actor_) throw std::logic_error("Foreign skill equipment actor");
        return retained_skill_equipment(actor,slot,assets_->items,*pool_);
    }
private:
    game::Actor& actor_;
    std::shared_ptr<const game::WorldAssets> assets_;
    std::shared_ptr<game::GroundItemPool> pool_;
};

// Factories bind the existing learned-skill runtime and item-option guard.
// They borrow this poll's actual hit/range/view services, not copied combat
// state. Neither construction nor the lookup may execute gameplay.
struct SkillCombatInputs {
    game::VerticalWorldSession& session;
    game::RuntimeZone& zone;
    game::UserSkillRuntime& runtime;
    game::VerticalCombatHitServices& hits;
    game::VerticalCombatRange& range;
    game::VerticalCombatView& view;
    game::MobTargetingZone& targeting;
    game::VerticalCombatRangedPassive& passive;
    const std::shared_ptr<const game::WorldAssets>& assets;
    const std::shared_ptr<game::GroundItemPool>& inventory_pool;
    const std::shared_ptr<const game::MobTargetingBindingCatalog>& catalog;
    const std::shared_ptr<game::RandomSource>& random;
    const std::shared_ptr<const std::array<float,81>>& elements;
    const std::shared_ptr<game::VerticalCombatClock>& clock;
    const std::function<game::MobAppliedSkillEffectServices&(game::MobRuntime&)>& sleep_effects;
};
// Complete the retained eligibility adapter by forwarding the action/range/
// cast ports to the pinned upstream composition. Keep our stricter canonical
// equipment borrow; do not call the delegate's eligibility a second time.
// The action owner borrows this poll's actual hit/view/targeting graph.
class RetainedSkillCastServices final:public RetainedSkillEligibilityServices {
public:
    RetainedSkillCastServices(const SkillCombatInputs& args,
        std::shared_ptr<game::VerticalCombatViewSkillServices> actions)
        :RetainedSkillEligibilityServices(args.runtime.actor(),args.assets,args.inventory_pool),
         runtime_(args.runtime),range_(args.range),view_(args.view),
         actions_(require_actions(std::move(actions))),
         delegate_(runtime_,*actions_,range_,view_) {}
    bool matches_graph(const SkillCombatInputs& args) const noexcept {
        return args.assets&&args.inventory_pool&&
            matches(args.runtime.actor(),*args.assets,*args.inventory_pool)&&
            &runtime_==&args.runtime&& &range_==&args.range&& &view_==&args.view&&
            actions_->bound_to_runtime(runtime_);
    }
    void user_effect(game::UserSkillAction action,game::Actor& actor,game::Actor* target,
                     const game::UserSkillDefinition& def) override {
        delegate_.user_effect(action,actor,target,def);
    }
    void mob_effect(game::UserSkillAction action,game::Actor& actor,game::MobRuntime* target,
                    const game::UserSkillDefinition& def) override {
        delegate_.mob_effect(action,actor,target,def);
    }
    void spend(game::Actor& actor,std::uint16_t sp,std::uint16_t mp) override {
        delegate_.spend(actor,sp,mp);
    }
    std::uint32_t tick_ms() override {return delegate_.tick_ms();}
    bool in_user_range(game::Actor& actor,game::Actor& target,std::uint8_t extra) override {
        return delegate_.in_user_range(actor,target,extra);
    }
    bool in_mob_range(game::Actor& actor,game::MobRuntime& target,std::uint8_t extra) override {
        return delegate_.in_mob_range(actor,target,extra);
    }
    void cast_user(game::Actor& actor,game::Actor& target,const game::UserSkillDefinition& def,
                   const eternity::net::Packet& packet) override {
        delegate_.cast_user(actor,target,def,packet);
    }
    void cast_mob(game::Actor& actor,game::MobRuntime& target,const game::UserSkillDefinition& def,
                  const eternity::net::Packet& packet) override {
        delegate_.cast_mob(actor,target,def,packet);
    }
private:
    static std::shared_ptr<game::VerticalCombatViewSkillServices> require_actions(
        std::shared_ptr<game::VerticalCombatViewSkillServices> actions) {
        if(!actions)throw std::invalid_argument("Missing retained skill actions");
        return actions;
    }
    game::UserSkillRuntime& runtime_;
    game::VerticalCombatRange& range_;
    game::VerticalCombatView& view_;
    std::shared_ptr<game::VerticalCombatViewSkillServices> actions_;
    game::VerticalCombatCastEligibilityServices delegate_;
};

// Only the remaining authoritative ports are supplied by the world. The
// damage/hit/option graph below is composed once per retained combat poll.
// All pointers must refer to the same world; no reload/destructive reentry.
struct SkillEffectPorts {
    std::shared_ptr<void> lifetime;
    std::shared_ptr<game::VerticalCombatSkillSlotServices> slots;
    std::shared_ptr<game::UserSkillSpendGroupWorld> group;
    std::shared_ptr<const game::VerticalCombatUserSkillRecordSource> records;
    // Remaining user-strike continuations only. Multi-hit announcement
    // and self-damage use the pinned same-graph upstream implementations.
    std::function<void(game::Actor&,game::Actor&,const game::UserSkillDefinition&,bool,bool)> strike_hit;
    std::function<void(game::Actor&,game::Actor*,const game::UserSkillDefinition&)> strike_range;
    std::function<void(game::Actor&,game::Actor*,const game::UserSkillDefinition&)> strike_range_select;
    std::function<void(game::Actor&,bool)> strike_death;
    std::shared_ptr<game::VerticalCombatMobStopWorld> stop;
    // Alias the actual actor's retained recursion guard, never a new byte.
    std::shared_ptr<std::uint8_t> option_guard;
    std::function<std::span<const std::byte>(std::uint8_t)> jewel;
    std::function<const game::UserSkillDefinition*(std::uint8_t)> mob_skill;
    std::function<void(game::UserSkillAction,game::Actor&,game::Actor*,const game::UserSkillDefinition&)> remaining_user_effect;
    std::function<void(game::UserSkillAction,game::Actor&,game::MobRuntime*,const game::UserSkillDefinition&)> remaining_mob_effect;
    std::function<void(game::Actor&)> self_death;
};
struct SkillCombatOwners {
    std::shared_ptr<void> lifetime;
    std::shared_ptr<RetainedSkillCastServices> use;
    std::shared_ptr<game::VerticalCombatItemOptionWorld> item_options;
};

SkillCombatOwners make_retained_skill_effects(const SkillCombatInputs&,SkillEffectPorts);

// The real death-user projection and its mutable player core must come from
// the same retained live owner. Never use the immutable login snapshot.
struct MobRewardUser {
    std::shared_ptr<game::VerticalWorldSession> session;
    game::MobDeathUser* projection=nullptr;
    std::shared_ptr<game::PlayerCore> core;
    std::shared_ptr<game::ExperienceAwardPorts> experience_ports;
    std::function<game::ExperienceAwardOptions()> experience_options;
};

// Load original usp_Read_MobItems_R rows once from retained WorldAssets.
// The native definition owner supplies MobMaxID_R + 1, not the row count.
class MobLootTables final {
public:
    static std::shared_ptr<const MobLootTables> load(
        std::shared_ptr<const game::WorldAssets> assets,std::size_t mob_count) {
        if(!assets||!mob_count||mob_count>65536)
            throw std::invalid_argument("Invalid original mob catalog size");
        auto rows=game::MobDropDefinitions::load_sql(
            mob_count,assets->definitions.catalogs.at("MobItems"));
        if(!rows.rejected_rows.empty())
            throw std::invalid_argument("Original MobItems contains rejected rows");
        return std::shared_ptr<const MobLootTables>(
            new MobLootTables(std::move(assets),std::move(rows)));
    }
    const game::WorldAssets& assets() const noexcept {return *assets_;}
    const game::MobDropDefinition& slots(std::uint16_t id) const {return rows_.mobs.at(id);}
private:
    MobLootTables(std::shared_ptr<const game::WorldAssets> assets,game::MobDropDefinitions rows)
        :assets_(std::move(assets)),rows_(std::move(rows)) {}
    std::shared_ptr<const game::WorldAssets> assets_;
    game::MobDropDefinitions rows_;
};

// One catalog per world, with stable upstream record storage. Initialize
// while the world executor is stopped; never reset limits per mob/death.
class MobLootCatalogOwner final {
public:
    static std::shared_ptr<MobLootCatalogOwner> load(
        std::shared_ptr<const game::WorldAssets> assets,
        game::MobDropSequenceSource& sequence_source,
        game::MobDropSequenceDiagnostics& diagnostics) {
        if(!assets) throw std::invalid_argument("Missing retained item catalog");
        auto owner=std::shared_ptr<MobLootCatalogOwner>(new MobLootCatalogOwner(std::move(assets)));
        owner->sequence_.initialize(sequence_source,diagnostics);
        owner->sequence_.publish(owner->catalog_);
        return owner;
    }
    const game::WorldAssets& assets() const noexcept {return *assets_;}
    // All calls to select/sequence retain the same catalog and original lock.
    game::MobDropCatalog& catalog() noexcept {return catalog_;}
    const game::MobLootItem* item(std::uint8_t type,std::uint8_t id) const noexcept {
        return items_[static_cast<std::size_t>(type)*256+id];
    }
    MobLootCatalogOwner(const MobLootCatalogOwner&)=delete;
    MobLootCatalogOwner& operator=(const MobLootCatalogOwner&)=delete;
private:
    explicit MobLootCatalogOwner(std::shared_ptr<const game::WorldAssets> assets)
        :assets_(std::move(assets)),definitions_(game::MobDropCatalogDefinitions::load_sql(
            assets_->definitions.catalogs.at("Items"))) {
        for(auto& record:definitions_.records) {
            if(!record.entry) throw std::logic_error("Missing retained drop catalog entry");
            auto& item=record.entry->item;
            const auto index=static_cast<std::size_t>(record.table_type)*256+record.table_id;
            const auto* canonical=assets_->items.find(record.table_type,record.table_id);
            // Last SQL table coordinate wins. Invalid/noncanonical entries
            // may not be silently substituted with another item definition.
            items_[index]=nullptr;
            if(!canonical) {
                if(item.type&&item.type_id) throw std::logic_error("Drop item lacks canonical definition");
                continue;
            }
            if(canonical->id==item.id && canonical->type==item.type && canonical->type_id==item.type_id) {
                item.quest_start=canonical->quest_start;
                items_[index]=&item;
            }
        }
        // Check final table winners before the original grade/limit pass.
        for(const auto& record:definitions_.records) {
            const auto& item=record.entry->item;
            const auto* winner=items_[static_cast<std::size_t>(record.table_type)*256+record.table_id];
            if(item.type&&item.type_id&&!winner)
                throw std::logic_error("Drop catalog coordinate lacks canonical item");
        }
        game::initialize_mob_drop_catalog(catalog_,definitions_.records);
    }
    std::shared_ptr<const game::WorldAssets> assets_;
    game::MobDropCatalogDefinitions definitions_;
    std::array<const game::MobLootItem*,65536> items_{};
    game::MobDropSequenceConfiguration sequence_;
    game::MobDropCatalog catalog_;
};

// Required remaining live services; no substitute loot algorithm or wallet.
class MobLootPorts {
public:
    virtual ~MobLootPorts()=default;
    virtual bool has_quest(game::MobLootUser&,std::uint16_t)=0;
    virtual void guild_ranking(game::MobLootUser&,std::uint16_t)=0;
    virtual void log_money(std::int32_t)=0;
    virtual void give_money(game::MobLootUser&,std::int32_t)=0;
};
// Bind the canonical item identity and UID generation before any drop is
// allocated. The real world must share the same ItemIds and pool with
// inventory, trade, quest rewards and restoration. No per-death generator.
class MobDropIdentityServices : public game::MobDropDeliveryServices {
public:
    MobDropIdentityServices(std::shared_ptr<void> lifetime,
        std::shared_ptr<const game::WorldAssets> assets,
        std::shared_ptr<game::GroundItemPool> pool,
        std::shared_ptr<game::ItemIds> ids,
        std::uint8_t server_id,std::function<std::uint32_t()> make_time)
        :lifetime_(std::move(lifetime)),assets_(std::move(assets)),
         pool_(std::move(pool)),ids_(std::move(ids)),server_id_(server_id),
         make_time_(std::move(make_time)) {
        if(!lifetime_||!assets_||!pool_||!ids_||!server_id_||!make_time_)
            throw std::invalid_argument("Incomplete retained item identity owners");
    }
    const game::ItemDefinition& definition(const game::MobLootItem& item) final {
        const auto* canonical=assets_->items.find(item.type,item.type_id);
        if(!canonical||canonical->id!=item.id||canonical->type!=item.type||
           canonical->type_id!=item.type_id)
            throw std::logic_error("Foreign drop item definition");
        return *canonical;
    }
    std::uint32_t make_time() final {return make_time_();}
    // Upstream create_mob_drop_item adds server_id exactly once.
    std::uint64_t raw_unique_id() final {return ids_->raw_next();}
    bool matches(const game::WorldAssets& assets,const game::GroundItemPool& pool,
                 std::uint8_t server) const noexcept {
        return assets_.get()==&assets&&pool_.get()==&pool&&server_id_==server;
    }
private:
    // Retain the real ItemIdClock through ItemIds destruction.
    std::shared_ptr<void> lifetime_;
    std::shared_ptr<const game::WorldAssets> assets_;
    std::shared_ptr<game::GroundItemPool> pool_;
    std::shared_ptr<game::ItemIds> ids_;
    std::uint8_t server_id_;
    std::function<std::uint32_t()> make_time_;
};

struct MobLootRuntimeInputs {
    // Lifetime pins the actual zone, mob, party and its original lock/projections.
    // Catalog limits, party cursor, item pool and UID generator remain shared.
    std::shared_ptr<void> lifetime;
    game::RuntimeZone* zone=nullptr;
    std::shared_ptr<const MobLootTables> tables;
    std::shared_ptr<MobLootCatalogOwner> catalog;
    std::shared_ptr<game::MobDropCatalogWorld> catalog_world;
    std::shared_ptr<game::RandomSource> random;
    std::shared_ptr<game::GroundItemPool> pool;
    std::shared_ptr<MobDropIdentityServices> delivery;
    std::shared_ptr<MobLootPorts> ports;
    game::MobLootUser* credited=nullptr;
    game::MobLootParty* party=nullptr;
    // Explicit original definition, server ID and unique zone identity.
    // Zone identity projects CZone identity, NOT its map number.
    struct Fields {
        std::uint16_t money_base,money_random;
        std::int32_t zone_type;
        std::uint8_t quest_type,quest_type_id,server_id;
        std::uint32_t zone_identity;
        bool logged;
    };
    std::optional<Fields> fields;
};

// Call under the world strand and existing death party lock. No gameplay state
// is invented here; the fixed upstream coordinators retain ordering and RNG.
inline void run_mob_loot(game::MobRuntime& mob,game::MobDeathUser* user,
                         game::MobDeathParty* party,MobLootRuntimeInputs p) {
    if(!p.lifetime||!p.zone||!p.zone->mobs||!p.zone->items||!p.tables||
       !p.catalog||!p.catalog_world||!p.random||!p.pool||!p.delivery||!p.ports||!p.fields)
        throw std::invalid_argument("Incomplete live mob loot providers");
    if(!mob.definition||mob.zone!=p.zone->mobs.get()||p.zone->mobs->find(mob.id)!=&mob||
       mob.definition->id!=mob.type||
       p.tables->assets().mob_runtime.find(mob.type)!=mob.definition||
       &p.catalog->assets()!=&p.tables->assets())
        throw std::logic_error("Foreign mob loot zone or template");
    if(bool(user)!=bool(p.credited)||bool(party)!=bool(p.party)||
       (party&&!user)||(user&&user->id!=p.credited->id))
        throw std::logic_error("Mob death and loot credit mismatch");
    if(party) {
        if(party->type!=p.party->type||party->members.size()!=p.party->members.size())
            throw std::logic_error("Mob loot party projection mismatch");
        for(std::size_t i=0;i<party->members.size();++i)
            if(!party->members[i]||!p.party->members[i]||
               party->members[i]->id!=p.party->members[i]->id)
                throw std::logic_error("Mob loot party member order mismatch");
    }
    const auto& fields=*p.fields;
    if(!p.delivery->matches(p.tables->assets(),*p.pool,fields.server_id))
        throw std::logic_error("Foreign drop identity, pool or server");
    game::MobLootContext context;
    context.mob_id=mob.type;context.level=mob.definition->level;
    context.object_id=mob.id;context.money_base=fields.money_base;
    context.money_random=fields.money_random;context.zone_type=fields.zone_type;
    context.quest_type=fields.quest_type;context.quest_type_id=fields.quest_type_id;
    context.logged=fields.logged;context.live_slots=&p.tables->slots(mob.type);
    game::MobDropDeliveryContext delivery{{mob.type,fields.server_id,mob.position.x,mob.position.z},
                                          fields.zone_identity};
    class Bound final:public game::MobLootWorld {
    public:
        Bound(MobLootRuntimeInputs& p,const game::MobDropDeliveryContext& d)
            :p_(p),d_(d) {}
        const game::MobLootItem* item(std::uint8_t t,std::uint8_t i) override {
            return p_.catalog->item(t,i);
        }
        std::span<const std::uint16_t> end_quests(const game::MobLootItem& i) override {
            const auto* links=p_.tables->assets().item_quests.find(i.type,i.type_id);
            return links?std::span<const std::uint16_t>(links->end):std::span<const std::uint16_t>{};
        }
        bool has_quest(game::MobLootUser& u,std::uint16_t q) override {
            return p_.ports->has_quest(u,q);
        }
        const game::MobLootItem* grade_item(std::uint16_t g) override {
            return p_.catalog->catalog().select(g,*p_.random,*p_.catalog_world);
        }
        const game::MobLootItem* sequence_item(std::uint16_t l,std::uint32_t o) override {
            return p_.catalog->catalog().sequence(l,o,*p_.random,*p_.catalog_world);
        }
        void deliver(const game::MobLootItem& i,game::MobLootUser* u,
                     game::MobLootParty* party,bool sequence) override {
            check(game::deliver_mob_drop(&i,u,party,sequence,p_.fields->logged,
                d_,*p_.pool,*p_.zone->items,*p_.random,*p_.delivery));
        }
        void guild_ranking(game::MobLootUser& u,std::uint16_t n) override {
            p_.ports->guild_ranking(u,n);
        }
        void log_money(std::int32_t n) override {p_.ports->log_money(n);}
        void ground_money(std::uint32_t u,std::int32_t n) override {
            if(n<=0) throw std::logic_error("Invalid ground money amount");
            check(game::place_mob_drop_money(d_.creation,u,static_cast<std::uint32_t>(n),
                *p_.pool,*p_.zone->items,*p_.random));
        }
        void give_money(game::MobLootUser& u,std::int32_t n) override {p_.ports->give_money(u,n);}
        bool zone_item(game::MobLootUser& u,game::MobLootUser* v) override {
            return v&&game::mob_drop_zone_enabled(d_.zone_identity,u,*v);
        }
    private:
        void check(const game::MobDropDeliveryResult& r) {
            if(r.destination==game::MobDropDestination::unlinked) {
                // The bridge leaves the rejected allocation in caller ownership.
                if(r.item) p_.pool->release(*r.item);
                throw std::logic_error("Mob drop rejected by live zone geometry");
            }
        }
        MobLootRuntimeInputs& p_;const game::MobDropDeliveryContext& d_;
    } world(p,delivery);
    game::mob_loot(context,p.credited,p.party,*p.random,mob.drop_random,world);
}

// Partial concrete death services: the remaining abstract methods are the
// actual death broadcast, party lock/range, loot providers, obelisk, log and effect
// owners. Upstream mob_death retains sole reward ordering and calculations.
// Resolver only acquires leases; it must not dispatch gameplay or substitute
// a different projection with the same ID. Retain the mob, party and session
// character through the full synchronous death pass; no destructive reentry.
class MobRewardWorld : public game::MobDeathWorld {
public:
    using Resolve=std::function<MobRewardUser(game::MobDeathUser&)>;
    MobRewardWorld(Root::Strand strand,
                   std::shared_ptr<game::VerticalWorldSession::Registry> registry,
                   std::shared_ptr<const game::StatusRules> statuses,
                   std::shared_ptr<const game::Experience> curve,
                   std::shared_ptr<const game::MobQuestLinks> quests,
                   Resolve resolve)
        :strand_(std::move(strand)),registry_(std::move(registry)),
         statuses_(std::move(statuses)),curve_(std::move(curve)),
         quests_(std::move(quests)),resolve_(std::move(resolve)) {
        if(!registry_||!statuses_||!curve_||!quests_||!resolve_)
            throw std::invalid_argument("Incomplete live mob reward dependencies");
    }

    void add_experience(game::MobDeathUser& user,std::uint32_t source,
                        std::int32_t amount) final {
        auto binding=resolve_user(user);
        auto& actor=binding.session->world_user()->actor;
        if(!binding.core||!binding.experience_ports||!binding.experience_options)
            throw std::logic_error("Missing live experience owner");
        auto check_core=[&] {
            if(binding.core->character.id!=actor.id()||
               binding.core->user_id!=actor.account_id())
                throw std::logic_error("Foreign mob reward player core");
        };
        check_core();
        if(binding.core->character.level!=user.level)
            throw std::logic_error("Stale mob reward level projection");
        auto options=binding.experience_options();
        options.skip_modifiers=false;
        validate_user(user,binding);
        check_core();
        if(binding.core->character.level!=user.level)
            throw std::logic_error("Mob reward level changed during option lookup");
        actor.gain_experience(*binding.core,*statuses_,*curve_,source,amount,
                              options,*binding.experience_ports);
        // The mutable core, not a parallel experience counter, is authoritative.
        validate_user(user,binding);
        check_core();
        user.level=binding.core->character.level;
    }

    void drop_items(game::MobRuntime& mob,game::MobDeathUser* user,
                    game::MobDeathParty* party) final {
        if(!strand_.running_in_this_thread())
            throw std::logic_error("Mob loot outside world strand");
        // Retain credited session across the full synchronous drop pass.
        auto credited=user?resolve_user(*user):MobRewardUser{};
        auto loot=resolve_loot(mob,user,party);
        if(user) validate_user(*user,credited);
        run_mob_loot(mob,user,party,std::move(loot));
    }

    void quest_kill(game::MobDeathUser& user,game::MobRuntime& mob) final {
        auto binding=resolve_user(user);
        auto& actor=binding.session->world_user()->actor;
        auto quests=binding.session->quests_lease();
        if(!quests||!quests->quests().owns_actor(actor))
            throw std::logic_error("Missing matching live mob quest session");
        // Reuse the original QuestUpdateKillMOB adapter including its DB and
        // client transport. Do not increment a second quest counter.
        quests->quests().kill_mob(mob.type,*quests_);
    }

protected:
    // Must resolve the canonical party projection and physical item services,
    // inside the upstream death party lock where applicable.
    virtual MobLootRuntimeInputs resolve_loot(game::MobRuntime&,game::MobDeathUser*,
                                              game::MobDeathParty*)=0;
private:
    MobRewardUser resolve_user(game::MobDeathUser& user) {
        if(!strand_.running_in_this_thread())
            throw std::logic_error("Mob reward outside world strand");
        auto binding=resolve_(user);
        validate_user(user,binding);
        return binding;
    }
    void validate_user(game::MobDeathUser& user,const MobRewardUser& binding) const {
        auto& session=binding.session;
        if(binding.projection!=&user||!session||session->closing()||
           session->dispatch_failed()||!session->world_user()||
           session->admission().location!=4||!session->admission().zone)
            throw std::logic_error("Mob reward lost live session");
        auto& actor=session->world_user()->actor;
        const auto* zone=session->admission().zone;
        if(!zone->users||zone->users->find_actor(actor.id())!=&actor||
           actor.id()!=user.id||actor.account_id()!=session->account_id()||
           !actor.status().in_zone||session->party_user().id!=user.id||
           session->party_requests().country!=user.country||
           registry_->retain_actor(actor)!=session||
           registry_->find_account(session->account_id())!=session)
            throw std::logic_error("Mob reward user ownership mismatch");
    }

    Root::Strand strand_;
    std::shared_ptr<game::VerticalWorldSession::Registry> registry_;
    std::shared_ptr<const game::StatusRules> statuses_;
    std::shared_ptr<const game::Experience> curve_;
    std::shared_ptr<const game::MobQuestLinks> quests_;
    Resolve resolve_;
};

// Borrow the actual world/session dependencies. No fallback RNG, default
// element matrix, damage ledger, skill catalog, death/drop or PvP services.
// The caller retains the actual zone and all target/party owners through each
// synchronous poll, and must supply the same original shared catalogs.
struct CombatRuntimeInputs {
    std::shared_ptr<void> lifetime;
    std::shared_ptr<const game::WorldAssets> assets;
    std::shared_ptr<const game::MobTargetingBindingCatalog> catalog;
    std::shared_ptr<game::RandomSource> random;
    std::shared_ptr<const std::array<float,81>> elements;
    std::shared_ptr<const std::array<float,5>> range_factors;
    std::shared_ptr<const game::MobDeathExperience> death_rules;
    std::shared_ptr<MobRewardWorld> death;
    std::shared_ptr<game::MobAiStateServices> fsm;
    std::shared_ptr<game::VerticalCombatClock> clock;
    std::shared_ptr<game::MobTargetingZoneWorld> targeting;
    std::shared_ptr<game::UserPriorityAreaServices> priority;
    std::shared_ptr<game::UserSkillRuntime> skills;
    // Same world pool used by Actor restoration, pickup and mob drops.
    std::shared_ptr<game::GroundItemPool> inventory_pool;
    std::shared_ptr<game::ActorActionWorld> actions;
    std::function<game::MobAppliedSkillEffectServices&(game::MobRuntime&)> sleep_effects;
    std::function<void(game::MobRuntime&,std::uint32_t)> log_damage;
    std::function<game::Actor*(game::Actor&,std::uint32_t,std::uint16_t)> enable_skill_user;
    std::function<void(game::Actor&,game::Actor&)> attack_user;
    std::function<SkillEffectPorts(const SkillCombatInputs&)> bind_skills;
};

// Construct a transient graph for the current session and zone. The returned
// alias retains every adapter until the complete equipment-aware poll returns.
// Do not cache across map transfer, logout or replacement.
RetainedCombatWorld make_combat_runtime(const Root::Strand&,
    game::VerticalWorldSession&,game::RuntimeZone&,CombatRuntimeInputs);
using ResolveCombatInputs=std::function<CombatRuntimeInputs(game::VerticalWorldSession&,game::RuntimeZone&)>;
ResolveCombatWorld make_combat_resolver(Root::Strand,ResolveCombatInputs);
}

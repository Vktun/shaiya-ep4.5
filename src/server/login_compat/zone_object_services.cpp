#include "zone_object_services.hpp"
#include <exception>
#include <stdexcept>
#include <utility>

namespace ep45::world {
namespace {
void validate(const ZoneObjectPorts& p) {
    if (!p.npc_id || !p.tick || !p.cell_send || !p.npc_broadcast ||
        !p.invalid_guard || !p.corpse_diagnostic || !p.mob_services)
        throw std::invalid_argument("Incomplete actual zone object providers");
}

struct BoundZone {
    game::RuntimeZone& zone;
    std::shared_ptr<ZoneObjectPools> pools;
    ZoneObjectPorts ports;
};

class Npcs final : public game::ZoneNpcServices {
public:
    explicit Npcs(std::shared_ptr<BoundZone> state) : state_(std::move(state)) {}
    game::Npc* allocate() override {
        auto* npc = state_->pools->npcs.allocate();
        if (npc && npc->id == 0) {
            // Reserve the real ID before handing the allocation to ZoneNpcs.
            // If ID allocation throws, return the still-detached object.
            try { npc->id = next_id(); }
            catch (...) { state_->pools->npcs.release(*npc); throw; }
        }
        return npc;
    }
    std::uint32_t next_id() override {
        const auto id = state_->ports.npc_id();
        if (!id) throw std::runtime_error("NPC ID authority returned zero");
        return id;
    }
    std::uint32_t tick_ms() const noexcept override {
        // The upstream clock interface is noexcept; a broken clock must not
        // silently fabricate a tick and alter the original scheduling rules.
        return state_->ports.tick();
    }
    void invalid_guard_position(const game::MapNpc& npc) override {
        state_->ports.invalid_guard(state_->zone, npc);
    }
    void send_cell_view(game::CellCoordinates cell, const net::Packet& packet) override {
        state_->ports.cell_send(state_->zone, cell, packet);
    }
    std::unique_ptr<game::NpcBroadcast> allocate_broadcast(const net::Packet& packet,
                    std::optional<std::uint8_t> priority) override {
        return state_->ports.npc_broadcast(state_->zone, packet, priority);
    }
private:
    std::shared_ptr<BoundZone> state_;
};

class Corpses final : public game::ZoneCorpseServices {
public:
    explicit Corpses(std::shared_ptr<BoundZone> state) : state_(std::move(state)) {}
    game::Corpse* allocate() override { return state_->pools->corpses.allocate(); }
    void release(game::Corpse& corpse) override { state_->pools->corpses.release(corpse); }
    void diagnostic(game::CorpseIssue issue, std::uint32_t id) override {
        state_->ports.corpse_diagnostic(state_->zone, issue, id);
    }
    void send_cell_view(game::CellCoordinates cell, const net::Packet& packet) override {
        state_->ports.cell_send(state_->zone, cell, packet);
    }
private:
    std::shared_ptr<BoundZone> state_;
};

class Items final : public game::ZoneItemServices {
public:
    explicit Items(std::shared_ptr<BoundZone> state) : state_(std::move(state)) {}
    std::uint32_t tick_ms() override { return state_->ports.tick(); }
    void send_cell_view(game::CellCoordinates cell, const net::Packet& packet) override {
        state_->ports.cell_send(state_->zone, cell, packet);
    }
    void release(game::GroundItem& item) override { state_->pools->items.release(item); }
private:
    std::shared_ptr<BoundZone> state_;
};
}

game::MobZoneServicesPorts bind_zone_objects(game::RuntimeZone& zone,
        std::shared_ptr<ZoneObjectPools> pools, ZoneObjectPorts ports) {
    if (!pools || !zone.map) throw std::invalid_argument("Missing retained pools or zone map");
    validate(ports);
    auto state = std::make_shared<BoundZone>(BoundZone{zone, std::move(pools), std::move(ports)});
    auto mobs = state->ports.mob_services(zone);
    if (!mobs) throw std::runtime_error("Actual zone mob service unavailable");
    return {std::move(mobs), std::make_shared<Npcs>(state),
            std::make_shared<Corpses>(state), std::make_shared<Items>(state)};
}

game::MobZoneServicesInputs make_zone_inputs(game::MobPool& pool, ZoneInputs inputs) {
    if (!inputs.assets || !inputs.pools || !inputs.mob_dependencies || !inputs.mob_init ||
        !inputs.mob_init->tick || !inputs.mob_init->compiled_ai || !inputs.mob_init->lua_ai ||
        !inputs.unix_time || !inputs.local_time || !inputs.enqueue_wait ||
        !pool.has_applied_skills_runtime())
        throw std::invalid_argument("Incomplete original assets or live mob/zone dependencies");
    validate(inputs.objects);
    auto owner = std::make_shared<ZoneInputs>(std::move(inputs));
    return {owner, pool, owner->assets->mob_runtime, owner->assets->npcs,
        *owner->mob_init, owner->pools->corpse_index,
        [owner](game::RuntimeZone& zone) {
            return bind_zone_objects(zone, owner->pools, owner->objects);
        },
        [owner](const game::ConfiguredMap& map) {
            const auto id = map.settings.id;
            if (id < 0 || id > 65535 ||
                owner->assets->maps.find(static_cast<std::uint16_t>(id)) != &map)
                throw std::logic_error("Foreign map passed to linked mob catalog");
            return owner->assets->linked_mobs.for_map(static_cast<std::uint16_t>(id));
        },
        owner->unix_time,
        [owner](game::Npc& npc) { owner->pools->npcs.release(npc); },
        owner->enqueue_wait, owner->local_time};
}
}

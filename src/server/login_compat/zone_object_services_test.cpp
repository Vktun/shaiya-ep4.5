#include "zone_object_services.hpp"
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {
using namespace ep45::world;
void require(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}
template<class F> void rejects(F f) {
    try { f(); } catch (const std::exception&) { return; }
    throw std::runtime_error("Expected rejection");
}
// Fixture only: the production bridge requires a real mob backend.
class FixtureMobs final : public game::ZoneMobServices {
public:
    std::uint32_t tick_ms() override { return 77; }
    void send_cell_view(game::CellCoordinates, const net::Packet&) override {
        throw std::logic_error("Unexpected fixture mob send");
    }
    std::unique_ptr<game::MobBroadcast> allocate_broadcast(const net::Packet&,
        std::optional<std::uint8_t>) override { throw std::logic_error("Unexpected fixture broadcast"); }
    void lua_init(game::MobRuntime&) override { throw std::logic_error("Unexpected fixture AI"); }
};
}
int main() {
    try {
        game::ConfiguredMap map{};
        game::RuntimeZone zone;
        zone.map = &map;
        auto pools = std::make_shared<ZoneObjectPools>();
        auto mobs = std::make_shared<FixtureMobs>();
        unsigned next = 100, sends = 0, warnings = 0, broadcasts = 0;
        ZoneObjectPorts ports;
        ports.npc_id = [&] { return ++next; };
        ports.tick = [] { return 77U; };
        ports.cell_send = [&](game::RuntimeZone& owner, game::CellCoordinates cell, const net::Packet& packet) {
            require(&owner == &zone && cell.x == 2 && packet == net::Packet{1, 2}, "Cell transport mismatch");
            ++sends;
        };
        ports.npc_broadcast = [&](game::RuntimeZone& owner, const net::Packet&, std::optional<std::uint8_t> p)
                -> std::unique_ptr<game::NpcBroadcast> {
            require(&owner == &zone && p == 6, "Priority mismatch");
            ++broadcasts; return {};
        };
        ports.invalid_guard = [&](game::RuntimeZone& owner, const game::MapNpc&) {
            require(&owner == &zone, "Guard diagnostic zone mismatch"); ++warnings;
        };
        ports.corpse_diagnostic = [&](game::RuntimeZone& owner, game::CorpseIssue issue, std::uint32_t id) {
            require(&owner == &zone && issue == game::CorpseIssue::duplicate && id == 9,
                    "Corpse diagnostic mismatch"); ++warnings;
        };
        ports.mob_services = [&](game::RuntimeZone& owner) {
            require(&owner == &zone, "Mob provider zone mismatch"); return mobs;
        };
        rejects([&] { bind_zone_objects(zone, pools, {}); });
        auto bound = bind_zone_objects(zone, pools, ports);
        require(bound.mobs == mobs && bound.npcs->tick_ms() == 77 && bound.items->tick_ms() == 77,
                "Shared backend mismatch");
        auto* first = bound.npcs->allocate();
        require(first && first->id == 101, "NPC ID");
        pools->npcs.release(*first);
        require(bound.npcs->allocate() == first && next == 101, "NPC ID must survive reuse");
        pools->npcs.release(*first);
        // Exercise an ID failure on a fresh allocation, not the recycled NPC.
        auto new_pools = std::make_shared<ZoneObjectPools>();
        auto broken = ports; broken.npc_id = [] { return 0U; };
        auto invalid = bind_zone_objects(zone, new_pools, broken);
        rejects([&] { invalid.npcs->allocate(); });
        auto recovered = bind_zone_objects(zone, new_pools, ports);
        auto* restored = recovered.npcs->allocate();
        require(restored && restored->id == 102, "Failed ID assignment must be recyclable");
        new_pools->npcs.release(*restored);
        auto* corpse = bound.corpses->allocate();
        bound.corpses->release(*corpse);
        require(bound.corpses->allocate() == corpse, "Corpse pool reuse");
        bound.corpses->release(*corpse);
        auto* item = pools->items.allocate();
        require(item && pools->items.is_allocated(*item), "Ground item allocated");
        bound.items->release(*item);
        require(!pools->items.is_allocated(*item), "Ground item released to shared pool");
        const net::Packet packet{1, 2};
        bound.npcs->send_cell_view({2, 3}, packet);
        bound.corpses->send_cell_view({2, 3}, packet);
        bound.items->send_cell_view({2, 3}, packet);
        (void)bound.npcs->allocate_broadcast(packet, 6);
        bound.npcs->invalid_guard_position(game::MapNpc{});
        bound.corpses->diagnostic(game::CorpseIssue::duplicate, 9);
        require(sends == 3 && warnings == 2 && broadcasts == 1, "Callbacks must be forwarded");
        auto missing = ports; missing.mob_services = [](game::RuntimeZone&) {
            return std::shared_ptr<game::ZoneMobServices>{};
        };
        rejects([&] { bind_zone_objects(zone, pools, missing); });
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n'; return 1;
    }
}

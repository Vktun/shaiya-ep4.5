#include "map_bootstrap.hpp"
#include <iostream>
#include <string_view>
#include <stdexcept>

namespace {
// A numeric-only projection of the already loaded reference objects.
// No second binary parser and no inferred MobID or map filename mapping.
void references_json(const eternity::game::ServerMaps& maps, std::ostream& out) {
    out << "{\"format\":\"ep45-reference-map-refs-v1\",\"nativeBehaviorVerified\":false,\"maps\":[";
    bool first_map = true;
    for (const auto& map : maps.all()) {
        if (!first_map) out << ',';
        first_map = false;
        const auto& def = map.definition;
        out << "{\"id\":" << map.settings.id << ",\"mapSize\":" << def.size
            << ",\"maskBytes\":" << def.tiles.size() << ",\"consumedBytes\":" << def.consumed
            << ",\"doors\":" << def.doors.size() << ",\"bindGroups\":" << def.binds.size()
            << ",\"otherAreas\":" << def.others.size() << ",\"npcs\":[";
        bool first = true;
        for (const auto& npc : def.npcs) {
            if (!first) out << ',';
            first = false;
            out << "{\"npcType\":" << npc.type << ",\"npcId\":" << npc.type_id << '}';
        }
        out << "],\"monsterAreas\":[";
        first = true;
        for (const auto& area : def.mobs) {
            if (!first) out << ',';
            first = false;
            out << "{\"monsters\":[";
            bool first_spawn = true;
            for (const auto& spawn : area.spawns) {
                if (!first_spawn) out << ',';
                first_spawn = false;
                out << "{\"mobId\":" << spawn.mob_id << ",\"count\":" << spawn.count << '}';
            }
            out << "]}";
        }
        out << "],\"portals\":[";
        first = true;
        for (const auto& portal : def.portals) {
            if (!first) out << ',';
            first = false;
            out << "{\"targetMapId\":" << portal.map_id << '}';
        }
        out << "]}";
    }
    out << "]}\n";
    if (!out) throw std::runtime_error("Map reference output failed");
}
}

int main(int argc, char** argv) {
    const bool json = argc == 3 && std::string_view(argv[1]) == "--references-json";
    if (argc != 2 && !json) {
        std::cerr << "Usage: ep45-map-check [--references-json] <Map.ini>\n";
        return 2;
    }
    try {
        const std::filesystem::path path(argv[json ? 2 : 1]);
        auto config = ep45::world::checked_map_configuration(path);
        auto maps = eternity::game::ServerMaps::load(config, path.parent_path() / "Map");
        if (json) references_json(maps, std::cout);
        else (void)ep45::world::prepare_map_environments(maps, std::cout);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Map check failed: " << error.what() << '\n';
        return 1;
    }
}

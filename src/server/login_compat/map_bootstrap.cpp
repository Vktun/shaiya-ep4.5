#include "map_bootstrap.hpp"
#include "eternity/game/zone_environment.hpp"
#include <ostream>
#include <stdexcept>

namespace ep45::world {
namespace fs = std::filesystem;
namespace game = eternity::game;

game::MapConfiguration checked_map_configuration(const fs::path& map_ini) {
    if (!fs::is_regular_file(map_ini)) throw std::runtime_error("Map.ini missing");
    auto configuration = game::MapConfiguration::load(map_ini);
    if (configuration.maps.empty()) throw std::runtime_error("No configured maps");
    const auto root = fs::canonical(map_ini.parent_path() / "Map");
    if (!fs::is_directory(root)) throw std::runtime_error("Map directory missing");
    for (const auto& settings : configuration.maps) {
        const fs::path relative(settings.filename);
        if (relative.empty() || relative.is_absolute() || relative.has_root_name() ||
            settings.filename.find('\\') != std::string::npos)
            throw std::runtime_error("Invalid configured map filename");
        for (const auto& part : relative)
            if (part == "..") throw std::runtime_error("Map path escapes resource directory");
        const auto file = fs::canonical(root / relative);
        const auto within = file.lexically_relative(root);
        if (within.empty() || within.is_absolute() || *within.begin() == ".." ||
            !fs::is_regular_file(file) || fs::file_size(file) == 0)
            throw std::runtime_error("Missing, empty or external configured map");
    }
    return configuration;
}

MapSummary prepare_map_environments(const game::ServerMaps& maps, std::ostream& report) {
    if (maps.size() == 0) throw std::runtime_error("No loaded maps");
    MapSummary result;
    for (const auto& map : maps.all()) {
        // Build the actual environment templates via the pinned component.
        // These local values are NOT live zones, and never accept players.
        const auto environment = game::ZoneEnvironment::prepare(map);
        ++result.maps;
        if (map.settings.create_type == 0) ++result.primary;
        else ++result.instance_definitions;
        result.doors += environment.doors().size();
        result.regions += environment.regions().size();
        result.portals += map.definition.portals.size();
        result.npc_groups += map.definition.npcs.size();
        result.mob_areas += map.definition.mobs.size();
        report << "map=" << map.settings.id << " type=" << map.settings.create_type
               << " doors=" << environment.doors().size()
               << " regions=" << environment.regions().size() << '\n';
    }
    report << "map_templates=" << result.maps << " primary=" << result.primary
           << " instance_definitions=" << result.instance_definitions
           << " doors=" << result.doors << " regions=" << result.regions
           << " portals=" << result.portals << " npc_groups=" << result.npc_groups
           << " mob_areas=" << result.mob_areas
           << " (templates only; no live zones or gameplay)\n";
    return result;
}
}

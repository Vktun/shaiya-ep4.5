#pragma once
#include "eternity/game/map_config.hpp"
#include <cstddef>
#include <filesystem>
#include <iosfwd>

namespace ep45::world {
struct MapSummary {
    std::size_t maps = 0, primary = 0, instance_definitions = 0;
    std::size_t doors = 0, regions = 0, portals = 0, npc_groups = 0, mob_areas = 0;
};
// Validate filenames before the upstream loader opens them. Aliases are allowed;
// references escaping the supplied Map directory are not.
eternity::game::MapConfiguration checked_map_configuration(const std::filesystem::path& map_ini);
MapSummary prepare_map_environments(const eternity::game::ServerMaps& maps, std::ostream& report);
}

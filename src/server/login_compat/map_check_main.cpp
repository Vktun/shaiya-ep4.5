#include "map_bootstrap.hpp"
#include <iostream>

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "Usage: ep45-map-check <Map.ini>\n";
        return 2;
    }
    try {
        const std::filesystem::path path(argv[1]);
        auto config = ep45::world::checked_map_configuration(path);
        auto maps = eternity::game::ServerMaps::load(config, path.parent_path() / "Map");
        (void)ep45::world::prepare_map_environments(maps, std::cout);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Map check failed: " << error.what() << '\n';
        return 1;
    }
}

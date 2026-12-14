#include "eternity/game/cell_entry_view.hpp"
#include <iostream>
#include <stdexcept>
#include <vector>
using eternity::game::CellCoordinates;
using eternity::game::visit_cell_entry_view;
int main() {
    try {
        std::vector<CellCoordinates> cells;
        auto collect = [&](CellCoordinates cell) { cells.push_back(cell); };
        visit_cell_entry_view(9,9,{4,4},collect);
        if (cells.size()!=25 || cells.front().x!=2 || cells.front().z!=2 ||
            cells.back().x!=6 || cells.back().z!=6 || cells[5].x!=2 || cells[5].z!=3)
            throw std::runtime_error("Original entry view order differs");
        cells.clear();
        visit_cell_entry_view(9,9,{0,0},collect);
        if (cells.size()!=9 || cells.back().x!=2 || cells.back().z!=2)
            throw std::runtime_error("Entry view edge clipping differs");
        cells.clear();
        bool rejected=false;
        try { visit_cell_entry_view(9,9,{9,0},collect); }
        catch (const std::invalid_argument&) { rejected=true; }
        if (!rejected || !cells.empty()) throw std::runtime_error("Invalid entry cell accepted");
        return 0;
    } catch (const std::exception& error) { std::cerr<<error.what()<<'\n'; return 1; }
}

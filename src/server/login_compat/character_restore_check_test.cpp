#include "character_restore_check.hpp"
#include <iostream>
#include <stdexcept>
namespace game=eternity::game;
namespace storage=eternity::storage;
namespace {
void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
template<class F> void rejects(F f) {
    bool denied=false;
    try {f();} catch(const std::exception&) {denied=true;}
    require(denied,"Corrupt fixture passed");
}
storage::Row item() {
    // 22 ordered fields of the public detail procedure contract; synthetic.
    return {"101","1","1","12345","1","0","20","0","0","0","0","0","0",
            "","2","A","2024","1","1","0","0","0"};
}
}
int main() {
    try {
        game::InventoryReplicaPool pool;
        game::VerticalPersistenceSelection selection;
        auto& s=selection.snapshot;
        s.core.user_id=42;s.core.character.id=73;s.core.character.level=1;
        s.catalogs["Items"].rows.push_back(item());
        s.catalogs["Bank"].rows={};
        auto value=game::decode_player_item(item(),false);
        s.items.push_back(value);
        selection.replica=std::make_unique<game::CharacterReplica>(s.core,pool);
        require(selection.replica->inventory().load(value),"Fixture inventory load failed");
        ep45::world::check_restored_character(selection);
        // Same restored snapshot and cache can both be missing a raw SQL row.
        s.catalogs["Items"].rows.push_back(item());
        s.catalogs["Items"].rows.back()[3]="12346";
        rejects([&]{ep45::world::check_restored_character(selection);});
        s.catalogs["Items"].rows.pop_back();
        s.items[0].count=3;
        rejects([&]{ep45::world::check_restored_character(selection);});
        s.items[0]=value;
        s.quests.push_back({1,0,{0,0,0}});
        rejects([&]{ep45::world::check_restored_character(selection);});
        s.quests.clear();
        ep45::world::check_restored_character(selection);
        std::cout<<"Raw item / restored cache diagnostic fixtures passed.\n";
        return 0;
    } catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}

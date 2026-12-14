#include "character_restore_check.hpp"
#include <algorithm>
#include <set>
#include <stdexcept>
#include <tuple>

namespace ep45::world {
namespace {
namespace game=eternity::game;
void require(bool value,const char* error) {
    if(!value) throw std::runtime_error(error);
}
auto item_key(const game::PlayerItem& p) {
    return std::make_tuple(p.uid,p.id,p.type,p.type_id,p.bag,p.slot,p.quality,p.gems,
                           p.craft,p.count,p.make_type,p.made_at);
}
auto character_key(const game::CharacterSummary& c) {
    return std::make_tuple(c.id,c.name,c.slot,c.family,c.grow,c.hair,c.face,c.size,c.job,c.sex,
                           c.level,c.map,c.strength,c.dexterity,c.recovery,c.intelligence,c.wisdom,c.luck,
                           c.hp,c.mp,c.sp);
}
auto core_key(const game::PlayerCore& p) {
    return std::make_tuple(p.user_id,character_key(p.character),p.stat_points,p.skill_points,
                           p.direction,p.hunger,p.vigor,p.cg,p.og,p.ig,p.guild_id,p.guild_rank,
                           p.kill_level,p.dead_level,p.experience,p.money,p.stored_money,p.x,p.y,p.z,
                           p.kills,p.reset_stats,p.reset_skills,p.last_left);
}
template<class Range,class Project> auto keys(const Range& rows,Project project) {
    using Key=decltype(project(*rows.begin()));
    std::multiset<Key> result;
    for(const auto& row:rows) result.insert(project(row));
    return result;
}
void check_items(const game::PlayerSnapshot& s,const game::InventoryReplica& inventory,
                 bool bank,std::set<std::uint64_t>& ids) {
    const auto& raw=s.catalogs.at(bank?"Bank":"Items").rows;
    const auto& visible=bank?s.bank:s.items;
    const auto cached=bank?inventory.bank():inventory.inventory();
    // The upstream restoration overwrites visible rows from its cache. Compare
    // against retained raw procedure results, not just that derived copy.
    // Deliberately require clean test data: relocation/overflow/invalid slots
    // must be investigated separately, not normalized into a false pass.
    std::vector<game::PlayerItem> decoded;
    for(const auto& row:raw) {
        auto item=game::decode_player_item(row,bank);
        require(item.uid!=0 && ids.insert(item.uid).second,"Duplicate/zero persisted item UID");
        require(bank?item.slot<240:(item.bag<6 && item.slot<24),"Invalid persisted item slot");
        decoded.push_back(std::move(item));
    }
    require((bank?s.overflow_bank:s.overflow_items).empty(),"Overflow item remains");
    require(std::none_of(visible.begin(),visible.end(),[](const auto& p){return p.relocated;}),
            "Relocated item requires separate diagnostic");
    const auto expected=keys(decoded,item_key);
    require(expected==keys(visible,item_key),"Raw item rows differ from loaded snapshot");
    require(expected==keys(cached,[](const auto& c){return item_key(c.item);}),
            "Raw item rows differ from replica");
}
}
void check_restored_character(const game::VerticalPersistenceSelection& selection) {
    require(bool(selection.replica),"Missing character replica");
    const auto& s=selection.snapshot;
    const auto& r=*selection.replica;
    require(core_key(s.core)==core_key(r.core()),"Core replica mismatch");
    require(r.inventory().account_id()==s.core.user_id,"Inventory owner mismatch");
    std::set<std::uint64_t> ids;
    check_items(s,r.inventory(),false,ids);
    check_items(s,r.inventory(),true,ids);
    const auto learned=r.skills().learned();
    require(learned.size()==s.skills.size() && r.skills().saved_count()==s.skills.size(),
            "Learned skill count mismatch");
    for(std::size_t i=0;i<learned.size();++i) {
        const auto& a=learned[i];const auto& b=s.skills[i];
        require(a.id==b.id && a.level==b.level && a.delay==b.delay && a.number==i,
                "Learned skill projection mismatch");
    }
    require(keys(r.skills().effects(),[](const auto& a){return std::make_tuple(a.id,a.level,a.delay);})==
            keys(s.effects,[](const auto& a){return std::make_tuple(a.skill_id,a.level,a.remaining);}),
            "Persisted effect mismatch");
    require(keys(r.quests().active(),[](const auto& a){return std::make_tuple(a.id,a.delay,a.counters);})==
            keys(s.quests,[](const auto& a){return std::make_tuple(a.id,a.delay,a.counters);}),
            "Active quest mismatch");
    require(keys(r.quests().finished(),[](const auto& a){return std::make_tuple(a.id,a.success);})==
            keys(s.finished_quests,[](const auto& a){return std::make_tuple(a.id,a.success);}),
            "Finished quest mismatch");
}
}

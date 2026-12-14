// Explicitly destructive acceptance test for an authorized disposable SQL restore.
#include "map_bootstrap.hpp"
#include "eternity/game/character_commands.hpp"
#include "eternity/game/players.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string_view>
#include <tuple>
#include <vector>

namespace {
namespace game=eternity::game;
namespace storage=eternity::storage;
namespace net=eternity::net;
void require(bool ok,const char* message) {
    if(!ok) throw std::runtime_error(message);
}
unsigned parse(std::string_view value,unsigned minimum,unsigned maximum) {
    unsigned out=0;
    const auto r=std::from_chars(value.data(),value.data()+value.size(),out);
    if(r.ec!=std::errc{} || r.ptr!=value.data()+value.size() ||
       out<minimum || out>maximum) throw std::invalid_argument("Invalid numeric option");
    return out;
}
struct Options {
    std::uint32_t uid;
    std::string name;
    std::filesystem::path map;
    std::uint8_t family,job,grow,country,server;
};
Options options(int argc,char** argv) {
    if((argc!=9 && argc!=10) || std::string_view(argv[1])!="--disposable-sql-test")
        throw std::invalid_argument("Explicit disposable SQL write test required");
    const std::string name=argv[3];
    if(name.size()<2 || name.size()>20 || !std::all_of(name.begin(),name.end(),[](unsigned char c){
        return (c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9');
    })) throw std::invalid_argument("Use a unique ASCII alphanumeric test character name");
    return {parse(argv[2],1,2147483647),name,argv[4],
        static_cast<std::uint8_t>(parse(argv[5],0,3)),
        static_cast<std::uint8_t>(parse(argv[6],0,5)),
        static_cast<std::uint8_t>(parse(argv[7],0,3)),
        static_cast<std::uint8_t>(parse(argv[8],0,1)),
        static_cast<std::uint8_t>(argc==10?parse(argv[9],1,255):1)};
}
const storage::ResultSet& one(const std::vector<storage::ResultSet>& sets,std::size_t width) {
    require(sets.size()==1 && sets[0].columns.size()==width,"Unexpected SQL result shape");
    for(const auto& row:sets[0].rows) require(row.size()==width,"Unexpected SQL row width");
    return sets[0];
}
bool equal_position(const storage::Cell& cell,float expected) {
    if(!cell || !std::isfinite(expected)) return false;
    std::size_t used=0;
    const auto number=std::stod(*cell,&used);
    return used==cell->size() && std::isfinite(number) && std::abs(number-expected)<=0.01;
}
auto core(const game::CharacterSummary& c) {
    return std::make_tuple(c.slot,c.name,c.family,c.job,c.grow,c.hair,c.face,c.size,c.sex,
        c.level,c.map,c.strength,c.dexterity,c.recovery,c.intelligence,c.wisdom,c.luck,c.hp,c.mp,c.sp);
}
using Item=std::tuple<std::uint32_t,unsigned,unsigned,unsigned,unsigned,unsigned,unsigned>;
void run(const Options& o) {
    auto config=storage::SqlServerConfig::from_environment();
    require((config.server=="127.0.0.1" || config.server=="localhost") &&
            config.database=="PS_GameDefs","Only isolated local definition catalog allowed");
    const auto map_config=ep45::world::checked_map_configuration(o.map);
    auto maps=game::ServerMaps::load(map_config,o.map.parent_path()/"Map");
    storage::SqlServer db(config);
    const std::array<storage::Parameter,1> uid{std::int64_t{o.uid}};
    const auto owners=db.query("SELECT UserID FROM PS_UserData.dbo.Users_Master WHERE UserUID=?;",uid);
    const auto& owner=one(owners,1);
    require(owner.rows.size()==1 && owner.rows[0][0],"Expected existing unique test account");
    const auto username=*owner.rows[0][0];
    require(!username.empty() && username.size()<=12,"Invalid test username");
    const auto existing=db.query("SELECT CharID FROM PS_GameData.dbo.Chars WHERE UserUID=?;",uid);
    require(one(existing,1).rows.empty(),"Test account must have no character rows on any server, including deleted rows");
    auto rules=std::make_shared<game::CreationRules>(game::CreationRules::load(
        game::Definitions::load(db),game::read_start_positions(o.map)));
    net::Packet packet(31,0);
    packet[0]=2;packet[1]=1;packet[3]=o.family;packet[4]=o.grow;packet[8]=o.job;
    std::copy(o.name.begin(),o.name.end(),packet.begin()+10);
    // Validate the requested race/job through the original parser, before
    // any potential world calendar or country write.
    game::CharacterRoster candidate;candidate.country=o.country;candidate.max_grow=3;
    const auto checked=game::check_create(packet,candidate);
    require(checked.request.has_value() && !checked.close,"Original creation request rejected");
    const auto expected=rules->prepare(*checked.request,0);
    const auto* map=maps.find(expected.position.map);
    require(map && std::isfinite(expected.position.y) &&
            map->definition.geometry().safe_position(expected.position.x,expected.position.z),
            "Original start position not available in loaded map");
    // This may initialize the world calendar. Country and character commands
    // write and commit separately. NO rollback promise and NO automatic delete.
    const auto base=game::load_world_base(db);
    game::Characters characters(db,o.server,base);
    auto roster=characters.load(o.uid);
    require(std::none_of(roster.slots.begin(),roster.slots.end(),[](const auto& s){return bool(s);}) &&
            o.grow<=roster.max_grow,"Test roster not empty or growth unavailable");
    auto ids=std::make_shared<game::ItemIds>(0);
    game::CharacterCommands commands(config,{o.server,base,"PS_GameData"},rules,ids,
        game::creation_time,[](std::size_t count){require(count>0,"Missing start position");return std::size_t{0};});
    std::cout<<"Executing real country/create commands on disposable SQL; committed changes will remain.\n"<<std::flush;
    const auto country=commands.execute(o.uid,username,roster,{9,1,o.country});
    require(!country.close && country.packets.empty() && roster.country==o.country,"Country command failed");
    auto reply=commands.execute(o.uid,username,roster,packet);
    require(!reply.close && !reply.packets.empty() && reply.packets.front()==net::Packet({2,1,0}) &&
            roster.slots[0].has_value(),"Character create failed");
    const auto created=*roster.slots[0];
    require(created.id>0 && core(created)==core(expected.character),"Created character differs from original draft");
    const auto listed=game::character_list(roster,false);
    require(reply.packets.size()==listed.size()+1 &&
            std::equal(listed.begin(),listed.end(),reply.packets.begin()+1),"Create reply roster differs");
    // A separate connection checks committed database data, not the cached reply.
    storage::SqlServer fresh(config);
    game::Characters reloaded(fresh,o.server,base);
    const auto saved=reloaded.load(o.uid);
    require(saved.country==o.country && saved.slots[0] && saved.slots[0]->id==created.id &&
            core(*saved.slots[0])==core(expected.character),"Fresh roster differs from original draft");
    for(std::size_t i=1;i<saved.slots.size();++i) require(!saved.slots[i],"Unexpected character slot");
    const std::array<storage::Parameter,2> identity{std::int64_t{o.uid},std::int64_t{created.id}};
    const auto positions=fresh.query("SELECT PosX,PosY,PosZ FROM PS_GameData.dbo.Chars WHERE UserUID=? AND CharID=?;",identity);
    const auto& position=one(positions,3);
    require(position.rows.size()==1 && equal_position(position.rows[0][0],expected.position.x) &&
            equal_position(position.rows[0][1],expected.position.y) &&
            equal_position(position.rows[0][2],expected.position.z),"Persisted start position differs");
    // Decode the actual item read procedure rows, before any inventory relocation.
    const std::array<storage::Parameter,1> cid{std::int64_t{created.id}};
    const auto items=fresh.query("EXEC PS_GameData.dbo.usp_Read_Char_Items_Detail_R ?;",cid);
    const auto& rows=one(items,22).rows;
    std::multiset<Item> actual,planned;
    std::set<std::uint64_t> unique;
    for(const auto& row:rows) {
        const auto item=game::decode_player_item(row,false);
        require(item.uid && unique.insert(item.uid).second,"Missing or duplicate starter item UID");
        actual.emplace(item.id,item.type,item.type_id,item.bag,item.slot,item.count,item.quality);
    }
    for(const auto& item:expected.items) {
        planned.emplace(item.item_id,item.type,item.type_id,item.bag,item.slot,item.count,item.quality);
        if(item.bag==0 && item.slot<saved.slots[0]->equipment_type.size())
            require(saved.slots[0]->equipment_type[item.slot]==item.type &&
                    saved.slots[0]->equipment_id[item.slot]==item.type_id,"Roster starter equipment differs");
    }
    require(actual==planned,"Persisted starter items differ from original draft");
    require(commands.execute(o.uid,username,roster,packet).close,"Occupied slot duplicate was accepted");
    const auto final_rows=fresh.query("SELECT CharID FROM PS_GameData.dbo.Chars WHERE UserUID=?;",uid);
    require(one(final_rows,1).rows.size()==1,"Duplicate command changed character row count");
    std::cout<<"Creation SQL round trip passed; CharID="<<created.id<<" starter_items="<<actual.size()
             <<" (committed fixture retained; no TCP or live world).\n";
}
}
int main(int argc,char** argv) {
    try {
        const auto o=options(argc,argv);
        try {run(o);return 0;}
        catch(...) {
            std::cerr<<"Creation acceptance failed; inspect disposable SQL for committed changes. No automatic cleanup.\n";
            return 1;
        }
    } catch(const std::invalid_argument&) {
        std::cerr<<"Usage: ep45-creation-check --disposable-sql-test <UserUID> <unique-name> <Map.ini> <family> <job> <grow> <country> [database-id]\n";
        return 2;
    }
}

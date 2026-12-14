#include "world_resources.hpp"
#include "eternity/game/creation.hpp"
#include <iostream>
#include <stdexcept>

namespace ep45::world {
namespace {
class Clock final:public game::ItemIdClock {
public:
    std::uint32_t ticks_ms()override{return game::world_frame_tick_ms();}
    std::uint32_t packed_local_calendar()override{return game::pack_item_id_time(game::creation_time().local_calendar);}
};
class SequenceDiagnostics final:public game::MobDropSequenceDiagnostics{
public:
    explicit SequenceDiagnostics(std::ostream& out):out_(out){}
    void problem(bool reload,game::MobDropSequenceProblem p)override{
        out_<<"SequenceItemCreate diagnostic "<<static_cast<int>(p)<<" reload="<<reload<<'\n';
        // Strict native startup check. Do not silently disable/clamp sequences
        // when the authorized deployment supplies malformed configuration.
        throw std::runtime_error("Original sequence configuration requires review");
    }
private:std::ostream& out_;
};
void local_sql(const eternity::storage::SqlServerConfig& sql){
    if((sql.server!="127.0.0.1"&&sql.server!="localhost")||
       sql.database!="PS_GameDefs"||!sql.port)
        throw std::invalid_argument("Resource bootstrap requires isolated PS_GameDefs");
}
}
std::shared_ptr<game::ItemIdClock> make_world_item_clock(){return std::make_shared<Clock>();}
std::shared_ptr<WorldResources> WorldResources::load(const eternity::storage::SqlServerConfig& sql,
    const WorldResourceOptions& p,std::shared_ptr<game::ItemIdClock> clock,std::ostream& out){
    local_sql(sql);
    if(!clock||!p.item_server_id||!p.mob_max_id||!p.mob_skill_max_id)
        throw std::invalid_argument("Missing original resource allocation values");
    (void)checked_map_configuration(p.map_ini);
    const auto sequence_path=p.map_ini.parent_path()/"SequenceItemCreate.ini";
    auto sequence=game::MobDropSequenceFile::read(sequence_path);
    SequenceDiagnostics diagnostic(out);
    eternity::storage::SqlServer db(sql);
    auto r=std::shared_ptr<WorldResources>(new WorldResources);
    r->assets=game::WorldAssets::load(db,p.map_ini);
    r->maps=game::WorldAssets::retain_maps(r->assets);
    (void)prepare_map_environments(*r->maps,out);
    const auto& catalogs=r->assets->definitions.catalogs;
    r->targeting=std::make_shared<const game::MobTargetingBindingCatalog>(
        game::MobTargetingBindingCatalog::load(p.mob_max_id,p.mob_skill_max_id,
            catalogs.at("Mobs"),catalogs.at("MobSkills")));
    r->drops=MobLootTables::load(r->assets,static_cast<std::size_t>(p.mob_max_id)+1);
    r->loot=MobLootCatalogOwner::load(r->assets,sequence,diagnostic);
    r->objects=std::make_shared<ZoneObjectPools>(p.item_object_serial);
    r->items=std::shared_ptr<game::GroundItemPool>(r->objects,&r->objects->items);
    r->random=std::make_shared<game::MicrosoftRandom>(p.random_seed);
    // Custom deleter retains the injected clock for any independent UID alias.
    auto* ids=new game::ItemIds(p.item_server_id,*clock);
    r->ids=std::shared_ptr<game::ItemIds>(ids,[clock=std::move(clock)](game::ItemIds* value){delete value;});
    r->ids->set_start_id(p.item_start_id);
    r->item_server_id=p.item_server_id;
    r->creation=std::make_shared<const game::CreationRules>(
        game::CreationRules::load(r->assets->definitions,game::read_start_positions(p.map_ini)));
    r->inventory_=std::make_shared<game::InventoryReplicaPool>();
    r->skills_=std::make_shared<game::SkillReplicaPool>();
    r->quests_=std::make_shared<game::QuestReplicaPool>();
    r->points_=std::make_shared<game::PointItemPool>();
    return r;
}
SelectionInputs WorldResources::selection(eternity::storage::SqlServerConfig sql,std::uint8_t id)const{
    local_sql(sql);
    if(!id)throw std::invalid_argument("Missing actual database ID");
    return {std::move(sql),id,inventory_,skills_,quests_,points_};
}
}

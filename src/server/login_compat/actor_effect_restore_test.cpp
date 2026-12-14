// Synthetic diagnostic fixture. Never used by the live scene or SQL transport.
#include "eternity/game/actor_load.hpp"
#include "eternity/game/vertical_session_character.hpp"
#include <iostream>
#include <stdexcept>
#include <set>
#include <vector>

namespace {
namespace game=eternity::game;
namespace net=eternity::net;
namespace storage=eternity::storage;
void ensure(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
class Scene final:public game::ActorScene,public game::ActorEffectDatabase {
public:
    std::uint32_t next=100;
    std::set<std::uint32_t> active;
    std::vector<net::Packet> database_intents;
    unsigned errors=0;
    void send_self(const net::Packet&) noexcept override {}
    void send_nearby(const net::Packet&) override {++errors;}
    void send_cell_view(const net::Packet&) override {++errors;}
    std::optional<bool> party_kind() const noexcept override {return std::nullopt;}
    void send_party(const net::Packet&) noexcept override {++errors;}
    void reset_damage() override {++errors;}
    std::optional<std::uint32_t> allocate_effect_id() noexcept override {
        try {const auto id=++next;active.insert(id);return id;}catch(...){++errors;return {};}
    }
    void release_effect_id(std::uint32_t id) noexcept override {if(active.erase(id)!=1)++errors;}
    std::uint32_t tick_ms() const noexcept override {return 10000;}
    void stop_target_mob(std::uint32_t) override {++errors;}
    void taunt(std::uint16_t,float) override {++errors;}
    game::ZoneUsers* user_zone() override {++errors;return nullptr;}
    game::UserShapeSocial user_shape_social() override {++errors;return {};}
    void finish_periodic_damage(game::EffectStatus&,const game::SkillDefinition&,
                                const game::EffectSource&,std::uint32_t) override {++errors;}
    void send_effect_database(const net::Packet& p) noexcept override {
        try {database_intents.push_back(p);}catch(...){++errors;}
    }
};
game::SkillDefinitions definitions() {
    storage::ResultSet table;
    table.columns={"SkillID","SkillLevel","TypeDetail","TypeEffect","Weapon1","Weapon2","Weaponvalue","Bag",
        "AbilityType1","AbilityValue1","AbilityType2","AbilityValue2","AbilityType3","AbilityValue3",
        "AttrType","DefenceType","DefenceValue","ApplyRange","Arrow","ChangeType","ChangeLevel","FixRange",
        "KeepTime","TimeHealHP","TimeHealSP","TimeHealMP","LimitHP"};
    // Deliberately invented test records, not EP4.5 skill balance data:
    // one passive HP bonus, one active HP bonus, one offline-expiring effect.
    for(const auto id:{701,702,703}) {
        storage::Row row(table.columns.size(),storage::Cell{"0"});
        row[0]=std::to_string(id);row[1]="1";
        row[2]=id==701?"4":"82";row[3]=id==701?"0":"4";
        row[8]="1";row[9]=id==701?"17":"23";
        row[21]=id==703?"1":"0";row[22]="60";
        table.rows.push_back(std::move(row));
    }
    return game::SkillDefinitions::load(table);
}
void test(const game::ActorLoadRules& rules) {
    game::InventoryReplicaPool replica_pool;
    game::VerticalPersistenceSelection selection;
    auto& s=selection.snapshot;
    s.core.user_id=12;s.core.character.id=34;s.core.character.name="Fixture";
    s.core.character.level=1;s.core.character.map=1;
    s.core.character.hp=65535;s.core.character.mp=65535;s.core.character.sp=65535;
    s.skills={{701,0,1,0,0}};
    s.effects={{702,1,20},{703,1,3}};
    selection.replica=game::vertical_persistence_restore(s,2,replica_pool);
    Scene scene;
    game::ActorLoadOptions options;
    options.tick_ms=scene.tick_ms();options.disconnected_seconds=5;options.country=0;
    {
        game::VerticalSessionCharacter owner(std::move(selection),rules,options,scene);
        auto& pipeline=owner.pipeline();
        const auto& result=pipeline.result();
        ensure(result.actor && !result.learned.invalid,"Actor construction failed");
        ensure(result.actor->effects().size()==1 && scene.active.size()==1,
               "Live and expired effect restoration differs");
        ensure(scene.database_intents.size()==1 &&
               scene.database_intents.front()==game::effect_database_removed_packet(12,703,1),
               "Expired effect removal intent differs");
        bool denied=false;
        try {pipeline.passive();}catch(const std::logic_error&){denied=true;}
        ensure(denied,"Out-of-order passive phase accepted");
        denied=false;
        try {(void)pipeline.release();}catch(const std::logic_error&){denied=true;}
        ensure(denied,"Premature actor release accepted");
        pipeline.equipment();
        auto& actor=*result.actor;
        const auto hp=actor.status().skills.equipment.base.maximum.hp;
        pipeline.passive();
        ensure(actor.status().skills.equipment.base.maximum.hp==hp+17,"Passive initialization differs");
        pipeline.effects();
        ensure(actor.status().skills.equipment.base.maximum.hp==hp+40,"Active effect initialization differs");
        pipeline.billing();
        const auto maximum=actor.status().skills.equipment.base.maximum;
        ensure(actor.resources().hp<=maximum.hp && actor.resources().mp<=maximum.mp &&
               actor.resources().sp<=maximum.sp && !actor.status().in_zone,"Final diagnostic resource bounds differ");
        ensure(scene.errors==0,"Unexpected live scene call");
    }
    ensure(scene.active.empty() && scene.errors==0 && scene.database_intents.size()==1,
           "Destruction leaked effect instance or emitted unexpected database intent");
}
}
int main() {
    try {
        const auto skills=definitions();
        const storage::ResultSet status_table{{"Level","Job","HP","MP","SP"},{{"1","0","300","200","400"}}};
        const auto statuses=game::StatusRules::load(status_table);
        const game::ItemDefinitions items;
        const game::EnchantValues enchant;
        const game::MobAttackTemplates mobs;
        const auto quests=game::QuestDefinitions::decode(net::Packet{0,0,0,0});
        const game::ActorLoadRules rules{statuses,items,enchant,skills,quests,mobs};
        test(rules);
        std::cout<<"Synthetic actor passive/effect restoration and teardown passed (no live services).\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}

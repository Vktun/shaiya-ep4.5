#include "combat_runtime.hpp"
#include "equipment_fixture.hpp"
#include <iostream>
#include <stdexcept>
namespace {
namespace game=eternity::game;
namespace net=eternity::net;
struct Scene final:game::ActorScene {
    unsigned calls=0;
    void send_self(const net::Packet&) noexcept override {++calls;}
    void send_nearby(const net::Packet&) override {++calls;}
    void send_cell_view(const net::Packet&) override {++calls;}
    std::optional<bool> party_kind() const noexcept override {return {};}
    void send_party(const net::Packet&) noexcept override {++calls;}
    void reset_damage() override {++calls;}
    std::optional<std::uint32_t> allocate_effect_id() noexcept override {++calls;return {};}
    void release_effect_id(std::uint32_t) noexcept override {++calls;}
    std::uint32_t tick_ms() const noexcept override {return 0;}
    void stop_target_mob(std::uint32_t) override {++calls;}
    void taunt(std::uint16_t,float) override {++calls;}
    game::ZoneUsers* user_zone() override {return nullptr;}
    game::UserShapeSocial user_shape_social() override {return {};}
    void finish_periodic_damage(game::EffectStatus&,const game::SkillDefinition&,
        const game::EffectSource&,std::uint32_t) override {++calls;}
};
void check(bool v,const char* message){if(!v)throw std::runtime_error(message);}
template<class F> void rejects(F f) {
    bool denied=false;try{f();}catch(const std::logic_error&){denied=true;}
    check(denied,"Invalid retained equipment accepted");
}
void test(){
    auto items=game::ItemDefinitions::load(item_definitions());
    auto foreign=game::ItemDefinitions::load(item_definitions());
    game::EnchantValues enchant;game::MobAttackTemplates mobs;
    game::GroundItemPool pool,other;Scene scene;
    game::Actor actor(42,{}, {},{},scene,{items,enchant,mobs});
    auto get=[&](std::uint16_t slot){return ep45::world::retained_skill_equipment(actor,slot,items,pool);};
    check(!get(5)&&!get(6),"Empty slot is not empty");
    rejects([&]{(void)get(4);});
    game::PlayerItem row{};row.bag=0;row.slot=5;row.id=5001;row.type=5;row.type_id=1;row.uid=17;row.count=1;
    actor.inventory().push_back(row);
    rejects([&]{(void)get(5);});
    actor.inventory().clear();
    check(actor.load_inventory_item(row,pool),"Cannot restore test weapon");
    auto held=actor.retained_inventory_item(0,5);
    check(held&&get(5)==held->item,"Did not borrow actual restored object");
    rejects([&]{(void)ep45::world::retained_skill_equipment(actor,5,items,other);});
    rejects([&]{(void)ep45::world::retained_skill_equipment(actor,5,foreign,pool);});
    ++actor.inventory().front().uid;
    rejects([&]{(void)get(5);});
    --actor.inventory().front().uid;
    row.slot=6;row.uid=18;
    check(actor.load_inventory_item(row,pool),"Cannot restore test shield");
    check(get(6)==actor.retained_inventory_item(0,6)->item,"Did not borrow actual shield slot");
    check(actor.release_inventory_item(0,5),"Release failed");
    check(!get(5)&&get(6),"Released item still visible");
    check(scene.calls==0,"Equipment borrow caused gameplay side effects");
}
}
int main(){try{test();std::cout<<"Retained skill equipment ownership passed.\n";return 0;}
catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}

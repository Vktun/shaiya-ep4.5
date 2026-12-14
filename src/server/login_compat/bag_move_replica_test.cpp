#include "save_binding.hpp"
#include <algorithm>
#include <iostream>
#include <stdexcept>

namespace {
namespace game=eternity::game;
using ep45::world::BagMoveIdentity;
using ep45::world::guarded_replica_bag_move;
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class F> void reject(F f){bool denied=false;try{f();}catch(const std::logic_error&){denied=true;}
    check(denied,"Expected rejection");}
void run(){
    game::InventoryReplicaPool pool;
    game::PlayerCore core{};core.user_id=42;core.character.id=77;
    game::CharacterReplica replica(core,pool);std::recursive_mutex mutex;
    game::PlayerItem weapon{};weapon.uid=100;weapon.id=5001;weapon.type=5;weapon.type_id=1;
    weapon.bag=1;weapon.slot=2;weapon.count=1;
    check(replica.inventory().load(weapon),"Load weapon");
    eternity::net::Packet move{3,7,42,0,0,0,1,2,1,0,5,0};
    auto deliver=[&](auto packet,BagMoveIdentity source,std::optional<BagMoveIdentity> target={}){
        guarded_replica_bag_move(replica,mutex,42,77,packet,source,target);
    };
    reject([&]{deliver(move,{101,1});});
    reject([&]{deliver(move,{100,2});});
    reject([&]{deliver(move,{100,1},BagMoveIdentity{200,1});});
    auto foreign=move;foreign[2]=43;reject([&]{deliver(foreign,{100,1});});
    auto outside=move;outside[9]=6;reject([&]{deliver(outside,{100,1});});
    auto same=move;same[9]=1;same[10]=2;reject([&]{deliver(same,{100,1});});
    reject([&]{guarded_replica_bag_move(replica,mutex,42,78,move,{100,1},{});});
    auto before=replica.inventory().inventory();
    check(before.size()==1&&before[0].item.bag==1&&before[0].save_type==0,"Rejected move mutated cache");
    deliver(move,{100,1});
    auto after=replica.inventory().inventory();
    check(after.size()==1&&after[0].item.bag==0&&after[0].item.slot==5&&
        after[0].item.uid==100&&after[0].save_type==2,"Move did not retain UID or dirty marker");
    reject([&]{deliver(move,{100,1});}); // replay after source was moved
    auto second=weapon;second.uid=200;second.count=1;
    check(replica.inventory().load(second),"Load swap target");
    move[11]=1;
    auto merge=move;merge[11]=0;
    reject([&]{deliver(merge,{200,1},BagMoveIdentity{100,1});});
    deliver(move,{200,1},BagMoveIdentity{100,1});
    after=replica.inventory().inventory();
    check(after.size()==2&&after[0].item.bag==0&&after[0].item.uid==200&&
        after[1].item.bag==1&&after[1].item.uid==100&&
        after[0].save_type==2&&after[1].save_type==2,"Swap lost identity or dirty marker");
    check(replica.inventory().deleted_inventory().empty(),"Whole move unexpectedly journaled a deletion");
}
}
int main(){try{run();std::cout<<"Guarded DB-agent whole bag moves passed.\n";return 0;}
catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}

#include "drop_replica_guard.hpp"
#include <iostream>
namespace {
using ep45::world::DropReplicaGuard;
namespace game=eternity::game;
void check(bool v){if(!v)throw std::runtime_error("drop replica fixture failed");}
template<class F> void reject(F f){bool caught=false;try{f();}catch(const std::logic_error&){caught=true;}check(caught);}
void run(){
    game::InventoryReplicaPool pool;game::PlayerCore core{};
    core.user_id=42;core.character.id=77;game::CharacterReplica replica(core,pool);
    std::recursive_mutex mutex;game::PlayerItem item{};
    item.bag=1;item.slot=2;item.uid=123;item.count=5;
    check(replica.inventory().load(item));
    unsigned sends=0;
    auto make=[&]{return DropReplicaGuard(replica,mutex,42,77,[&](const eternity::net::Packet& p){
        ++sends;return replica.apply(p);
    });};
    {auto g=make();reject([&]{g.prepare(1,2,DropReplicaGuard::Identity{124,5});});}
    {auto g=make();reject([&]{g.prepare(6,2,DropReplicaGuard::Identity{123,5});});}
    {auto g=make();reject([&]{g.prepare(1,2,{});});}
    eternity::net::Packet partial{2,7,42,0,0,0,1,2,2};
    {auto g=make();g.prepare(1,2,DropReplicaGuard::Identity{123,5});
     reject([&]{g.remove(partial,DropReplicaGuard::Identity{123,4});});
     auto wrong=partial;wrong[2]=43;
     reject([&]{g.remove(wrong,DropReplicaGuard::Identity{123,3});});
     check(!g.sent()&&sends==0);g.remove(partial,DropReplicaGuard::Identity{123,3});
     reject([&]{g.remove(partial,DropReplicaGuard::Identity{123,1});});}
    auto rows=replica.inventory().inventory();check(rows.size()==1&&rows[0].item.count==3&&rows[0].item.uid==123&&rows[0].save_type==2);
    {auto g=make();g.prepare(1,2,DropReplicaGuard::Identity{123,3});auto whole=partial;whole[8]=3;
     g.remove(whole,{});check(g.sent());}
    check(replica.inventory().inventory().empty()&&sends==2&&replica.inventory().deleted_inventory().size()==1);
}
}
int main(){try{run();std::cout<<"Drop replica guard passed.\n";return 0;}
catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}

#include "zone_observation.hpp"
#include <iostream>
#include <stdexcept>
using namespace ep45::client;
namespace {
void check(bool ok){if(!ok)throw std::runtime_error("Zone observation mismatch");}
template<class F>void reject(F f){try{f();}catch(const std::exception&){return;}throw std::runtime_error("Invalid zone packet accepted");}
Bytes view(unsigned id){
    Bytes p(29);p[0]=1;p[1]=2;p[2]=static_cast<std::uint8_t>(id);p[6]=1;p[11]=0x80;p[12]=0x3f;return p;
}
}
int main(){
    try{
        auto player=view(73);
        check(read_zone_player(player).x==1);
        auto invalid=player;invalid[11]=0x80;invalid[12]=0x7f;reject([&]{read_zone_player(invalid);});
        invalid=player;invalid.pop_back();reject([&]{read_zone_player(invalid);});
        ZoneObservation zone(73);
        reject([&]{zone.self();});
        zone.receive(view(74));
        zone.receive(player);auto snapshot=player;snapshot[6]=0;zone.receive(snapshot);
        zone.receive(Bytes{0x1c,5,0,0,0,0,3,4}); // Unspecified snapshot bytes.
        zone.receive(Bytes{0x1c,5,73,0,0,0,3,4});
        zone.receive(Bytes{0x51,4,1,0,0});check(!zone.complete());
        zone.receive(Bytes{0x51,4,0,1,2});
        check(zone.complete()&&zone.self().id==73&&zone.move_speed()==4&&zone.weather_power()==2&&zone.other_packets()==3&&zone.scene().entities(SceneKind::player).size()==2);
        reject([&]{zone.receive(player);});
        ZoneObservation missing(73);missing.receive(view(74));missing.receive(Bytes{0x1c,5,73,0,0,0,3,4});
        reject([&]{missing.receive(Bytes{0x51,4,0,0,0});});
        reject([&]{missing.receive(player);});
        ZoneObservation security(73);reject([&]{security.receive(Bytes{2,0xa3});});
        std::cout<<"Initial AES zone snapshot checks passed.\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}

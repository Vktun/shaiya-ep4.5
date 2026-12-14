#include "scene_state.hpp"
#include <iostream>
#include <stdexcept>
using namespace ep45::client;
namespace {
void check(bool ok){if(!ok)throw std::runtime_error("Scene state mismatch");}
template<class F>void reject(F f){try{f();}catch(const std::exception&){return;}throw std::runtime_error("Invalid scene accepted");}
Bytes packet(std::uint16_t op,std::size_t size){Bytes p(size);p[0]=static_cast<std::uint8_t>(op);p[1]=static_cast<std::uint8_t>(op>>8);p[2]=42;return p;}
}
int main(){
    try{
        SceneState scene;
        auto player=packet(0x0201,29);player[6]=0;scene.receive(player);
        auto npc=packet(0x0e01,23);npc[6]=3;npc[7]=19;npc[11]=128;npc[12]=63;scene.receive(npc);
        auto mob=packet(0x0601,17);mob[7]=17;scene.receive(mob);
        auto item=packet(0x0401,22);item[7]=5;item[8]=6;item[9]=2;scene.receive(item);
        auto corpse=packet(0x0405,45);corpse[43]='X';scene.receive(corpse);
        check(scene.size()==5&&scene.entities(SceneKind::npc).at(42).x==1&&
              scene.entities(SceneKind::npc).at(42).definition==19&&
              scene.entities(SceneKind::mob).at(42).definition==17&&
              !scene.entities(SceneKind::mob).at(42).y.has_value()&&
              scene.entities(SceneKind::item).at(42).count==2&&
              scene.entities(SceneKind::corpse).at(42).name=="X");
        npc[7]=21;scene.receive(npc);check(scene.size()==5&&scene.entities(SceneKind::npc).at(42).definition==21);
        auto bad=npc;bad[12]=127;reject([&]{scene.receive(bad);});
        check(scene.entities(SceneKind::npc).at(42).x==1);
        reject([&]{scene.receive(packet(0x0601,16));});
        corpse.back()='Z';reject([&]{scene.receive(corpse);});
        scene.receive(Bytes{3,4,7,1});check(scene.doors().at(7));
        scene.receive(Bytes{3,4,7,0});check(!scene.doors().at(7));
        reject([&]{scene.receive(Bytes{3,4,7,2});});
        check(!scene.receive(Bytes{0x77,0x77}));
        for(auto op:{0x0202,0x0e02,0x0602,0x0402,0x0406}){
            scene.receive(packet(static_cast<std::uint16_t>(op),6));
            scene.receive(packet(static_cast<std::uint16_t>(op),6));
        }
        check(scene.size()==0);
        std::cout<<"Typed scene appearance/removal fixtures passed.\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}

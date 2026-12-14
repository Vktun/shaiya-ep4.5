#include "scene_state.hpp"
#include "zone_observation.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <stdexcept>
namespace ep45::client {
namespace {
void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
std::uint16_t word(View p,std::size_t i){return static_cast<std::uint16_t>(unsigned(p[i])|(unsigned(p[i+1])<<8));}
std::uint32_t dword(View p,std::size_t i){return std::uint32_t(word(p,i))|(std::uint32_t(word(p,i+2))<<16);}
float real(View p,std::size_t i){const auto f=std::bit_cast<float>(dword(p,i));check(std::isfinite(f),"Nonfinite scene coordinate");return f;}
std::size_t index(SceneKind kind){const auto i=static_cast<std::size_t>(kind);check(i<5,"Unknown entity kind");return i;}
}
const std::map<std::uint32_t,SceneEntity>& SceneState::entities(SceneKind kind) const{return entities_[index(kind)];}
std::size_t SceneState::size() const noexcept{
    std::size_t result=0;for(const auto& group:entities_)result+=group.size();return result;
}
bool SceneState::receive(View p){
    check(p.size()>=2&&p.size()<=2046,"Invalid scene payload");
    SceneKind kind;SceneEntity value;bool remove=false;
    switch(word(p,0)){
    case 0x0201:{
        const auto v=read_zone_player(p);kind=SceneKind::player;
        value.id=v.id;value.appearance=v.permission_class;value.direction=v.direction;
        value.x=v.x;value.y=v.y;value.z=v.z;break;
    }
    case 0x0e01:
        check(p.size()==23,"Invalid NPC appearance");kind=SceneKind::npc;
        value.id=dword(p,2);value.type=p[6];value.definition=word(p,7);
        value.x=real(p,9);value.y=real(p,13);value.z=real(p,17);value.direction=word(p,21);break;
    case 0x0601:
        check(p.size()==17,"Invalid mob appearance");kind=SceneKind::mob;
        value.id=dword(p,2);value.appearance=p[6];value.definition=word(p,7);
        value.x=real(p,9);value.z=real(p,13);break;
    case 0x0401:
        check(p.size()==22,"Invalid ground item appearance");kind=SceneKind::item;
        value.id=dword(p,2);value.appearance=p[6];value.type=p[7];value.definition=p[8];value.count=p[9];
        value.x=real(p,10);value.y=real(p,14);value.z=real(p,18);break;
    case 0x0405:
        check(p.size()>=44&&p.size()<=64&&p.back()==0&&
              std::find(p.begin()+43,p.end()-1,0)==p.end()-1,"Invalid corpse appearance");
        kind=SceneKind::corpse;value.id=dword(p,2);
        value.x=real(p,6);value.y=real(p,10);value.z=real(p,14);value.direction=word(p,18);
        value.name.assign(p.begin()+43,p.end()-1);break;
    case 0x0202:kind=SceneKind::player;remove=true;break;
    case 0x0e02:kind=SceneKind::npc;remove=true;break;
    case 0x0602:kind=SceneKind::mob;remove=true;break;
    case 0x0402:kind=SceneKind::item;remove=true;break;
    case 0x0406:kind=SceneKind::corpse;remove=true;break;
    case 0x0403:
        check(p.size()==4&&p[3]<=1,"Invalid scene door state");
        doors_.insert_or_assign(p[2],p[3]!=0);return true;
    default:return false;
    }
    auto& group=entities_[index(kind)];
    if(remove){
        check(p.size()==6&&dword(p,2)!=0,"Invalid scene removal");
        group.erase(dword(p,2));return true; // Repeated/unknown leave is harmless.
    }
    check(value.id!=0,"Missing scene entity identity");
    check(group.contains(value.id)||size()<16384,"Scene entity diagnostic limit exceeded");
    // Snapshot refresh/duplicate appearance replaces that category's view.
    // Object IDs from separate pools are not assumed globally unique.
    group.insert_or_assign(value.id,std::move(value));return true;
}
}

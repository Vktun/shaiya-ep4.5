#include "zone_observation.hpp"
#include <bit>
#include <cmath>
#include <stdexcept>
namespace ep45::client {
namespace {
void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
std::uint16_t word(View p,std::size_t i){return static_cast<std::uint16_t>(unsigned(p[i])|(unsigned(p[i+1])<<8));}
std::uint32_t dword(View p,std::size_t i){return std::uint32_t(word(p,i))|(std::uint32_t(word(p,i+2))<<16);}
float coord(View p,std::size_t i){return std::bit_cast<float>(dword(p,i));}
}
ZonePlayerView read_zone_player(View p){
    require(p.size()==29&&word(p,0)==0x0201,"Invalid zone player view");
    ZonePlayerView result{dword(p,2),dword(p,21),dword(p,25),p[6],word(p,7),coord(p,9),coord(p,13),coord(p,17)};
    require(result.id!=0&&result.permission_class<=2&&
            std::isfinite(result.x)&&std::isfinite(result.y)&&std::isfinite(result.z),
            "Invalid zone player identity or position");
    return result;
}
ZoneObservation::ZoneObservation(std::uint32_t selected_id):selected_id_(selected_id){
    require(selected_id>0&&selected_id<=0x7fffffffU,"Invalid zone observation identity");
}
const ZonePlayerView& ZoneObservation::self() const{
    require(complete_,"Zone observation incomplete");return self_;
}
void ZoneObservation::receive(View p){
    require(!complete_&&!failed_,"Zone observation already terminal");
    failed_=true;
    require(++packets_<=4096&&p.size()>=2&&p.size()<=2046,"Invalid or excessive zone snapshot");
    switch(word(p,0)){
    case 0x0201:{
        const auto view=read_zone_player(p);
        scene_.receive(p);
        if(view.id==selected_id_){
            // The entry broadcast uses class 1; the cell snapshot may repeat
            // the same actor with class 0 (or 2 for privileged characters).
            self_=view;self_seen_=true;
        }else ++other_;
        break;
    }
    case 0x051c:
        require(p.size()==8,"Invalid speed packet"); // Cell snapshot ID may contain indeterminate bytes.
        if(dword(p,2)==selected_id_){attack_speed_=p[6];move_speed_=p[7];speed_seen_=true;}
        else ++other_;
        break;
    case 0x0451:
        require(p.size()==5&&(p[2]==0||p[2]==1),"Invalid weather packet");
        if(p[2]==0){
            require(self_seen_&&speed_seen_&&scene_.entities(SceneKind::player).contains(selected_id_),
                    "Initial weather arrived without self view and speed");
            weather_type_=p[3];weather_power_=p[4];complete_=true;
        }else ++other_;
        break;
    case 0xa302:
        throw std::runtime_error("NProtect challenge requires a real authorized backend");
    case 0x0101:case 0x0104:case 0x0109:case 0xa301:
        throw std::runtime_error("Unexpected roster or login packet during zone observation");
    default:if(!scene_.receive(p))++other_;break;
    }
    failed_=false;
}
}

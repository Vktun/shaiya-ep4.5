#include "entry.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <stdexcept>
#include <openssl/evp.h>

namespace ep45::client {
namespace {
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
std::uint16_t u16(View p,std::size_t i){return static_cast<std::uint16_t>(unsigned(p[i])|(unsigned(p[i+1])<<8));}
std::uint32_t u32(View p,std::size_t i){return std::uint32_t(u16(p,i))|(std::uint32_t(u16(p,i+2))<<16);}
void batch(View p,std::size_t header,std::size_t width,unsigned max){
    require(p.size()>=header&&p[header-1]<=max&&p.size()==header+std::size_t(p[header-1])*width,"Invalid initial catalog batch");
}
}
WorldXor::WorldXor(const Block& seed){
    for(std::size_t i=0;i<table_.size();i+=32){
        const auto* previous=i?table_.data()+i-16:seed.data();
        unsigned length=0;
        require(EVP_Digest(previous,16,table_.data()+i,&length,EVP_sha256(),nullptr)==1&&length==32,"World XOR hash failed");
    }
}
void WorldXor::apply(std::span<std::uint8_t> payload) const{
    require(payload.size()<=2046,"World XOR payload too large");
    for(std::size_t i=0;i<payload.size();++i)payload[i]^=table_[payload.size()+i];
}
Bytes selection_request(const Roster& roster,std::uint8_t slot){
    require(roster.complete()&&roster.country()<2&&slot<5,"Invalid selection context");
    const auto& c=roster.slots()[slot];
    require(c.id>0&&!c.rename&&!c.pending_delete,"Character not selectable");
    Bytes packet{4,1};
    for(unsigned i=0;i<4;++i)packet.push_back(static_cast<std::uint8_t>(c.id>>(8*i)));
    return packet;
}
EntryPreparation::EntryPreparation(std::uint32_t id):id_(id){require(id>0&&id<=0x7fffffffU,"Invalid selection identity");}
const InitialCharacter& EntryPreparation::character() const{
    require(complete(),"Character preparation incomplete");return character_;
}
void EntryPreparation::receive(View p){
    require(state_!=Stage::failed&&state_!=Stage::prepared,"Entry preparation already terminal");
    const auto previous=state_;state_=Stage::failed;
    require(++packets_<=512&&p.size()>=2&&p.size()<=2046,"Invalid or excessive initial packets");
    const auto opcode=u16(p,0);
    if(previous==Stage::awaiting_ack){
        // Original effect initialization may notify before the 0104 response.
        if(opcode==0x050b){
            require(p.size()==9&&u32(p,2)==id_&&p[6]<=2,"Invalid initial resource notice");
            ++other_;state_=previous;return;
        }
        require(opcode==0x0104,"Unsupported packet before character selection acknowledgement");
        require(p.size()==7&&p[2]==0&&u32(p,3)==id_,"Character selection refused or wrong identity");
        state_=Stage::awaiting_day;return;
    }
    if(previous==Stage::awaiting_day){
        require(opcode==0x0404&&p.size()==6,"Missing original world-day packet");
        world_day_=u32(p,2);state_=Stage::catalogs;return;
    }
    switch(opcode){
    case 0x0104:case 0x0404:case 0x0201:case 0x0112:case 0x0113:case 0xa301:case 0x0101:case 0x0102:case 0x0109:
        throw std::runtime_error("Unexpected selection, admission or automatic-character packet");
    case 0x0105:
        require(!data_&&p.size()>=59&&p.size()<=83&&p.back()==0&&
                std::find(p.begin()+58,p.end()-1,0)==p.end()-1,"Invalid initial character data");
        character_.stat_points=u16(p,2);character_.skill_points=u16(p,4);
        character_.max_hp=u16(p,6);character_.max_mp=u16(p,8);character_.max_sp=u16(p,10);
        character_.direction=u16(p,12);character_.exp_previous=u32(p,14);character_.exp_next=u32(p,18);
        character_.experience=u32(p,22);character_.money=u32(p,26);
        character_.x=std::bit_cast<float>(u32(p,30));character_.y=std::bit_cast<float>(u32(p,34));character_.z=std::bit_cast<float>(u32(p,38));
        require(std::isfinite(character_.x)&&std::isfinite(character_.y)&&std::isfinite(character_.z),"Nonfinite character position");
        for(std::size_t i=0;i<4;++i)character_.kills[i]=u32(p,42+i*4);
        data_=true;break;
    case 0x0106:batch(p,3,34,50);break;
    case 0x0711:batch(p,7,33,50);break;
    case 0x0108:require(data_&&!skills_,"Unexpected skill catalog");batch(p,3,8,255);skills_=true;break;
    case 0x010a:batch(p,3,11,128);break;
    case 0x0901:batch(p,3,7,255);break;
    case 0x0906:batch(p,3,3,255);break;
    case 0x0114:require(data_&&skills_&&!clock_&&p.size()==6,"Unexpected system clock");clock_=true;break;
    case 0x021b:require(clock_&&!flags_&&p.size()==4,"Unexpected restriction flags");flags_=true;break;
    case 0x010b:
        require(data_&&skills_&&clock_&&flags_,"Quick slots before required preparation markers");
        batch(p,3,5,255);state_=Stage::prepared;return;
    case 0x050b:
        require(p.size()==9&&u32(p,2)==id_&&p[6]<=2,"Invalid initial resource notice");
        ++other_;break;
    default:++other_;break;
    }
    state_=Stage::catalogs;
}
}

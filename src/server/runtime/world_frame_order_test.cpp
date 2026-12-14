#include "world_frame_order.hpp"
#include <algorithm>
#include <iostream>
#include <vector>
using namespace ep45::runtime;
namespace {
void check(bool ok){if(!ok)throw std::runtime_error("Frame ordering mismatch");}
template<class F>void reject(F f){try{f();}catch(const std::logic_error&){return;}throw std::runtime_error("Invalid frame accepted");}
}
int main(){
    try{
        using P=FramePhase;using S=FrameStep;
        ZonePromotionReceipts receipt;
        check(!receipt.at_frame_start(0));
        receipt.require_enqueue_capacity();receipt.accepted_enqueue();
        check(!receipt.at_frame_start(1));
        receipt.require_enqueue_capacity();receipt.accepted_enqueue();
        check(receipt.at_frame_start(0));check(!receipt.at_frame_start(0));
        reject([&]{receipt.at_frame_start(1);});
        ZonePromotionReceipts unknown;reject([&]{unknown.at_frame_start(1);});
        WorldFrameOrder order;std::vector<P> phases;bool sent=false;P interrupt=P::instance_cleanup;bool stop=false;
        auto run=[&](P p,bool dirty){
            phases.push_back(p);
            if(p==P::send)sent=dirty;
            if(stop&&p==interrupt)return S::interrupted;
            if(p==P::player_attack||p==P::market||p==P::packets)return S::ran;
            return S::skipped;
        };
        const std::vector<P> expected{P::packets,P::player_attack,P::effects,P::mob_npc_attack,
            P::mob_idle,P::npc_idle,P::items,P::quests,P::weather,P::rank,P::market,
            P::kill_count,P::obelisk,P::send,P::instance_cleanup};
        check(order.update(100,false,run)&&sent&&phases==expected);
        phases.clear();check(order.update(199,false,run)&&!sent&&phases.size()==14);
        check(std::count(phases.begin(),phases.end(),P::player_attack)==0);
        check(order.update(199,true,run)&&sent);
        phases.clear();stop=true;interrupt=P::player_attack;
        check(!order.update(200,false,run)&&phases==std::vector<P>{P::packets,P::player_attack});
        stop=false;phases.clear();check(order.update(200,false,run)&&sent&&phases==expected);
        phases.clear();stop=true;interrupt=P::effects;
        check(!order.update(300,false,run)&&phases.back()==P::effects);
        stop=false;phases.clear();check(order.update(300,false,run)&&!sent);
        check(std::count(phases.begin(),phases.end(),P::player_attack)==0);
        reject([&]{order.update(400,false,[&](P,bool){order.update(400,false,run);return S::ran;});});
        reject([&]{order.update(400,false,[](P,bool){return S::skipped;});});
        check(order.update(400,false,run)&&sent);
        std::cout<<"Unique attack cadence, frame order, promotion receipts and dirty gates passed.\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}

#pragma once
#include <array>
#include <cstdint>
#include <limits>
#include <stdexcept>
namespace ep45::runtime {
// Receipt accounting only. All normal enqueues must pass the bound selector;
// only the original frame driver promotes its actual pending queue.
class ZonePromotionReceipts {
public:
    void require_enqueue_capacity() const {
        if(enqueued_==std::numeric_limits<std::uint64_t>::max())
            throw std::overflow_error("Zone enqueue receipt overflow");
    }
    void accepted_enqueue() noexcept {++enqueued_;}
    bool at_frame_start(std::uint64_t pending){
        if(pending>enqueued_||enqueued_-pending<promoted_)
            throw std::logic_error("Zone promotion receipt mismatch");
        auto current=enqueued_-pending;
        bool changed=current!=promoted_;promoted_=current;return changed;
    }
private:
    std::uint64_t enqueued_=0,promoted_=0;
};
enum class FramePhase { packets,player_attack,effects,mob_npc_attack,mob_idle,npc_idle,
    items,quests,weather,rank,market,kill_count,obelisk,send,instance_cleanup };
enum class FrameStep { skipped,ran,interrupted };
// One sequence inside the existing driver, not another gameplay scheduler.
class WorldFrameOrder {
public:
    template<class Run> bool update(std::uint32_t now,bool promoted,Run&& run){
        if(active_)throw std::logic_error("Reentrant world frame");
        active_=true;
        struct Reset{bool& flag;~Reset(){flag=false;}} reset{active_};
        constexpr std::array phases{FramePhase::packets,FramePhase::player_attack,
            FramePhase::effects,FramePhase::mob_npc_attack,FramePhase::mob_idle,
            FramePhase::npc_idle,FramePhase::items,FramePhase::quests,FramePhase::weather,
            FramePhase::rank,FramePhase::market,FramePhase::kill_count,FramePhase::obelisk,
            FramePhase::send,FramePhase::instance_cleanup};
        bool dirty=promoted;
        for(auto phase:phases){
            if(phase==FramePhase::player_attack&&now<next_attack_)continue;
            auto result=run(phase,dirty);
            if(result==FrameStep::interrupted)return false;
            if(phase==FramePhase::player_attack){
                if(result!=FrameStep::ran)throw std::logic_error("Due attack pass did not run");
                next_attack_=now+100U;
            }
            if(affects_send(phase)&&result==FrameStep::ran)dirty=true;
        }
        return true;
    }
private:
    static bool affects_send(FramePhase p) noexcept {
        switch(p){
            case FramePhase::player_attack:case FramePhase::effects:case FramePhase::mob_npc_attack:
            case FramePhase::mob_idle:case FramePhase::npc_idle:case FramePhase::items:
            case FramePhase::quests:case FramePhase::weather:case FramePhase::rank:return true;
            default:return false;
        }
    }
    std::uint32_t next_attack_=0;
    bool active_=false;
};
}

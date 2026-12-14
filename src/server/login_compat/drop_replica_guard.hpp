#pragma once
#include "eternity/game/character_replica.hpp"
#include <algorithm>
#include <functional>
#include <mutex>
#include <optional>
#include <stdexcept>

namespace ep45::world {
namespace game=eternity::game;
// Native guard for the ordinary 0206 bag-drop removal packet. No equipment
// removal or stack split algorithm is synthesized; Actor::drop_item owns it.
class DropReplicaGuard final {
public:
    using Apply=std::function<game::InventoryReplicaResult(const eternity::net::Packet&)>;
    struct Identity {std::uint64_t uid;std::uint8_t count;};
    DropReplicaGuard(game::CharacterReplica& replica,std::recursive_mutex& mutex,
        std::uint32_t account,std::uint32_t character,Apply apply)
        :replica_(replica),mutex_(mutex),account_(account),character_(character),apply_(std::move(apply)){
        if(!account_||!character_||!apply_)throw std::invalid_argument("Incomplete drop replica owner");
    }
    void prepare(std::uint8_t bag,std::uint8_t slot,std::optional<Identity> source){
        if(prepared_||bag==0||bag>=6||slot>=24||
           (source&&(!source->uid||!source->count)))
            throw std::logic_error("Invalid drop source preparation");
        std::lock_guard lock(mutex_);
        check_owner();
        bag_=bag;slot_=slot;source_=source;
        check(source_);
        prepared_=true;
    }
    // Actor has already made the original removal at this callback. Caller
    // supplies its exact remaining slot (or absence for a whole removal).
    void remove(const eternity::net::Packet& packet,std::optional<Identity> remaining){
        if(!prepared_||sent_||!source_||packet.size()!=9||packet[0]!=2||packet[1]!=7||
           packet[6]!=bag_||packet[7]!=slot_||!packet[8]||packet[8]>source_->count)
            throw std::logic_error("Unexpected original drop removal packet");
        std::uint32_t encoded=0;
        for(unsigned i=0;i<4;++i)encoded|=std::uint32_t(packet[2+i])<<(8*i);
        const auto count=static_cast<std::uint8_t>(source_->count-packet[8]);
        if(encoded!=account_||bool(remaining)!=bool(count)||
           (remaining&&(remaining->uid!=source_->uid||remaining->count!=count)))
            throw std::logic_error("Actor drop result differs from source");
        std::lock_guard lock(mutex_);
        check_owner();check(source_);
        // Even on exception the application may have mutated the replica.
        // The caller must fail the operation, never blindly replay it.
        sent_=true;
        if(apply_(packet)!=game::InventoryReplicaResult::applied)
            throw std::logic_error("Drop replica delivery rejected");
        check(remaining);
    }
    bool sent()const noexcept{return sent_;}
private:
    void check_owner(){
        const auto core=replica_.core();
        if(core.user_id!=account_||core.character.id!=character_)
            throw std::logic_error("Foreign drop replica");
    }
    void check(std::optional<Identity> expected){
        const auto rows=replica_.inventory().inventory();
        const auto at=std::find_if(rows.begin(),rows.end(),[&](const auto& r){
            return r.item.bag==bag_&&r.item.slot==slot_;
        });
        if(!expected){if(at!=rows.end())throw std::logic_error("Drop replica slot not empty");return;}
        if(at==rows.end()||at->item.uid!=expected->uid||at->item.count!=expected->count||
           std::count_if(rows.begin(),rows.end(),[&](const auto& r){return r.item.uid==expected->uid;})!=1)
            throw std::logic_error("Drop replica source identity mismatch");
    }
    game::CharacterReplica& replica_;std::recursive_mutex& mutex_;
    std::uint32_t account_,character_;Apply apply_;
    std::uint8_t bag_=0,slot_=0;std::optional<Identity> source_;bool prepared_=false,sent_=false;
};
}

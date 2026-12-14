#pragma once
#include "transport_drain.hpp"
#include <stdexcept>

namespace ep45::runtime {
// Single world-strand coordinator. Every successful transition is driven by
// a real provider result; an exception during a non-idempotent phase blocks
// further advancement. A failed transport completion must not release owners.
class WorldShutdownOrder {
public:
    enum class Phase { fresh, transport, producers, world, release, owner, complete, blocked };
    Phase phase() const noexcept {return phase_;}
    bool successful() const noexcept {return phase_==Phase::complete;}
    void fenced(){
        require(Phase::fresh);
        phase_=Phase::transport;
    }
    bool transport_finished(const TransportDrain& drain){
        require(Phase::transport);
        if(!drain.terminal())return false;
        phase_=drain.successful()?Phase::producers:Phase::blocked;
        return phase_==Phase::producers;
    }
    // The supplied fence must cover external/untracked work, not the tracked
    // DB producers which WorldRoot's own shutdown coordinator stops.
    bool producers_fenced(bool ready){
        require(Phase::producers);
        if(ready)phase_=Phase::world;
        return ready;
    }
    bool world_finished(bool db_notification,bool root_finished){
        require(Phase::world);
        if(db_notification&&root_finished)phase_=Phase::release;
        return phase_==Phase::release;
    }
    bool resources_released(bool ready){
        require(Phase::release);
        if(ready)phase_=Phase::owner;
        return ready;
    }
    void owner_finished(){require(Phase::owner);phase_=Phase::complete;}
    void block() noexcept {if(phase_!=Phase::complete)phase_=Phase::blocked;}
private:
    void require(Phase expected)const{
        if(phase_!=expected)throw std::logic_error("Invalid world shutdown transition");
    }
    Phase phase_=Phase::fresh;
};
}

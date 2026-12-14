#pragma once
#include "protocol.hpp"

namespace ep45::client {
// World receive transform. No implicit mode detection: caller must know the
// protocol transition. Outbound client packets always use the AES stream.
class WorldXor {
public:
    explicit WorldXor(const Block& seed);
    void apply(std::span<std::uint8_t> payload) const;
private:
    std::array<std::uint8_t,4096> table_{};
};
Bytes selection_request(const Roster& roster,std::uint8_t slot);
struct InitialCharacter {
    std::uint16_t stat_points=0,skill_points=0,max_hp=0,max_mp=0,max_sp=0,direction=0;
    std::uint32_t exp_previous=0,exp_next=0,experience=0,money=0;
    float x=0,y=0,z=0;
    std::array<std::uint32_t,4> kills{};
};
class EntryPreparation {
public:
    explicit EntryPreparation(std::uint32_t character_id);
    // Only the normal manual-character preparation path. Other catalog
    // packets are counted, not claimed decoded.
    void receive(View payload);
    bool complete() const noexcept {return state_==Stage::prepared;}
    std::uint32_t character_id() const noexcept {return id_;}
    const InitialCharacter& character() const;
    std::size_t other_packets() const noexcept {return other_;}
    std::uint32_t world_day() const noexcept {return world_day_;}
private:
    enum class Stage { awaiting_ack, awaiting_day, catalogs, prepared, failed };
    Stage state_=Stage::awaiting_ack;
    std::uint32_t id_,world_day_=0;
    InitialCharacter character_{};
    bool data_=false,skills_=false,clock_=false,flags_=false;
    std::size_t packets_=0,other_=0;
};
}

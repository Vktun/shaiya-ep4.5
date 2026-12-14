#pragma once
#include "protocol.hpp"
#include "scene_state.hpp"

namespace ep45::client {
// Diagnostic observation of the initial scene snapshot only. The native
// 0201 broadcast is not a full admission ACK and does not carry a map ID.
struct ZonePlayerView {
    std::uint32_t id=0,guild_level=0,vehicle_partner=0;
    std::uint8_t permission_class=0;
    std::uint16_t direction=0;
    float x=0,y=0,z=0;
};
ZonePlayerView read_zone_player(View);
class ZoneObservation {
public:
    explicit ZoneObservation(std::uint32_t selected_id);
    void receive(View);
    bool complete() const noexcept {return complete_;}
    std::uint32_t character_id() const noexcept {return selected_id_;}
    const ZonePlayerView& self() const;
    std::uint8_t attack_speed() const noexcept {return attack_speed_;}
    std::uint8_t move_speed() const noexcept {return move_speed_;}
    std::uint8_t weather_type() const noexcept {return weather_type_;}
    std::uint8_t weather_power() const noexcept {return weather_power_;}
    std::size_t other_packets() const noexcept {return other_;}
    const SceneState& scene() const noexcept {return scene_;}
private:
    std::uint32_t selected_id_;
    ZonePlayerView self_{};
    SceneState scene_;
    std::uint8_t attack_speed_=0,move_speed_=0,weather_type_=0,weather_power_=0;
    bool self_seen_=false,speed_seen_=false,complete_=false,failed_=false;
    std::size_t packets_=0,other_=0;
};
}

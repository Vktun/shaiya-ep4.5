#pragma once
#include "protocol.hpp"
#include <map>
#include <optional>
namespace ep45::client {
enum class SceneKind { player, npc, mob, item, corpse };
struct SceneEntity {
    std::uint32_t id=0;
    std::uint16_t definition=0,direction=0;
    std::uint8_t type=0,appearance=0,count=0;
    float x=0,z=0;
    std::optional<float> y; // Mob appearance has no Y field.
    std::string name;
};
class SceneState {
public:
    // Returns false for packets outside this limited scene catalog.
    bool receive(View);
    const std::map<std::uint32_t,SceneEntity>& entities(SceneKind kind) const;
    const std::map<std::uint8_t,bool>& doors() const noexcept {return doors_;}
    std::size_t size() const noexcept;
private:
    std::array<std::map<std::uint32_t,SceneEntity>,5> entities_;
    std::map<std::uint8_t,bool> doors_;
};
}

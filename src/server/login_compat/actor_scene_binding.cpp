#include "actor_scene_binding.hpp"
#include "eternity/game/cell_entry_view.hpp"
#include "eternity/game/user_priority_shared_cell.hpp"
#include <stdexcept>
#include <utility>

namespace ep45::world {
namespace {
int cells(const game::RuntimeZone& zone) {
    if (!zone.map || !zone.users) throw std::logic_error("View zone not initialized");
    return zone.map->definition.geometry().cell_count();
}

class PriorityArea final : public game::UserPrioritySharedCellServices {
public:
    PriorityArea(game::ZoneUsers& zone, game::Actor& source, game::WorldNativeSendPorts& ports)
        : game::UserPrioritySharedCellServices(ports.buffers()), zone_(zone), source_(source), ports_(ports) {}
    std::shared_ptr<void> retain(game::Actor& actor) override { return ports_.retain_actor(actor); }
    game::UserPosition origin() override {
        if (zone_.find_actor(source_.id()) != &source_)
            throw std::logic_error("Priority source no longer belongs to its zone");
        const auto p = zone_.position(source_.id());
        if (!p) throw std::logic_error("Priority source position unavailable");
        return *p;
    }
    game::PartyMembershipUser& connection(game::Actor& actor) override {
        return ports_.connection(actor);
    }
    game::UserPriorityQueue& connection_queue(game::Actor& actor) override {
        return ports_.priority_queue(actor);
    }
private:
    game::ZoneUsers& zone_;
    game::Actor& source_;
    game::WorldNativeSendPorts& ports_;
};

class SceneServices final : public game::VerticalSceneServices {
public:
    SceneServices(game::VerticalWorldSession::Strand strand,
                  std::weak_ptr<game::VerticalWorldSession> session, ActorSceneInputs inputs)
        : strand_(std::move(strand)), session_(std::move(session)), inputs_(std::move(inputs)) {}
    void transport_failure(game::VerticalSceneFailure failure, std::exception_ptr error) noexcept override {
        inputs_.gameplay->transport_failure(failure, error);
    }
    void nearby(game::ZoneUsers& users, game::Actor& actor, const net::Packet& packet) override {
        auto owner = source(users, actor);
        auto& zone = *owner->admission().zone;
        const auto size = cells(zone);
        auto pin = inputs_.send->retain_actor(actor);
        if (!pin) throw std::logic_error("Priority source missing retained owner");
        PriorityArea area(users, actor, *inputs_.send);
        // ActorScene::send_nearby is the recovered combat view (60 units,
        // priority 5), not the movement 80/120 cadence.
        game::user_priority_area(users, size, size, packet, 0.0F, 60.0F,
                                 false, actor.id(), 0, 5, area);
    }
    void cell_view(game::ZoneUsers& users, game::Actor& actor, const net::Packet& packet) override {
        auto owner = source(users, actor);
        auto pin = inputs_.send->retain_actor(actor);
        if (!pin) throw std::logic_error("Cell source missing retained owner");
        const auto cell = users.cell(actor.id());
        if (!cell) throw std::logic_error("Actor cell unavailable");
        send_zone_cell_view(*owner->admission().zone, {cell->x, cell->z}, packet, *inputs_.send);
    }
    game::PartyRegistryParty* party(game::PartyMembershipUser& user) noexcept override {
        return inputs_.gameplay->party(user);
    }
    std::optional<std::uint32_t> allocate_effect_id() noexcept override {
        return inputs_.gameplay->allocate_effect_id();
    }
    void release_effect_id(std::uint32_t id) noexcept override { inputs_.gameplay->release_effect_id(id); }
    std::uint32_t tick_ms() const noexcept override { return inputs_.gameplay->tick_ms(); }
    void reset_damage(game::Actor& actor) override { inputs_.gameplay->reset_damage(actor); }
    void stop_target_mob(game::Actor& actor, std::uint32_t id) override { inputs_.gameplay->stop_target_mob(actor, id); }
    void taunt(game::Actor& actor, std::uint16_t aggro, float range) override { inputs_.gameplay->taunt(actor, aggro, range); }
    game::UserShapeSocial user_shape_social(game::Actor& actor) override {
        return inputs_.gameplay->user_shape_social(actor);
    }
    void finish_periodic_damage(game::Actor& actor, game::EffectStatus& status,
        const game::SkillDefinition& skill, const game::EffectSource& source, std::uint32_t elapsed) override {
        inputs_.gameplay->finish_periodic_damage(actor, status, skill, source, elapsed);
    }
private:
    std::shared_ptr<game::VerticalWorldSession> source(game::ZoneUsers& users, game::Actor& actor) {
        if (!strand_.running_in_this_thread()) throw std::logic_error("Scene outside world strand");
        auto owner = session_.lock();
        if (!owner || !owner->world_user() || &owner->world_user()->actor != &actor ||
            !owner->admission().zone || owner->admission().zone->users.get() != &users ||
            users.find_actor(actor.id()) != &actor)
            throw std::logic_error("Scene source is not in its actual retained zone");
        return owner;
    }
    game::VerticalWorldSession::Strand strand_;
    std::weak_ptr<game::VerticalWorldSession> session_;
    ActorSceneInputs inputs_;
};

struct SceneOwner {
    // Scene dies before its borrowed service and DB owners.
    ActorSceneInputs inputs;
    std::shared_ptr<SceneServices> services;
    std::unique_ptr<game::VerticalScene> scene;
};
}

void send_zone_cell_view(game::RuntimeZone& zone, game::CellCoordinates center,
                         const net::Packet& packet, game::WorldNativeSendPorts& ports) {
    const auto size = cells(zone);
    // Validate geometry before buffer allocation, including empty views.
    if (center.x < 0 || center.z < 0 || center.x >= size || center.z >= size)
        throw std::invalid_argument("Invalid cell view center");
    auto& buffers = ports.buffers();
    auto buffer = buffers.allocate(packet);
    if (!buffer) return; // Original allocation failure drops this view.
    game::visit_cell_entry_view(size, size, center, [&](game::CellCoordinates cell) {
        zone.users->broadcast_cell(cell.x, cell.z,
            [&](game::Actor& actor) { return ports.retain_actor(actor); },
            [&](game::Actor& actor) {
                auto& user = ports.connection(actor);
                if (user.id != actor.id()) throw std::logic_error("Cell recipient identity mismatch");
                buffers.enqueue(user, *buffer);
            });
    });
}

game::VerticalWorldActorScene make_actor_scene(game::VerticalWorldSession::Strand strand,
        game::VerticalWorldSession& session, const game::PlayerSnapshot& snapshot,
        ActorSceneInputs inputs) {
    if (!strand.running_in_this_thread() || !inputs.send || !inputs.party ||
        !inputs.gameplay || !inputs.database || session.closing() ||
        snapshot.core.user_id != session.account_id() ||
        !snapshot.core.character.id || session.party_user().id != snapshot.core.character.id ||
        !session.channel().send)
        throw std::invalid_argument("Incomplete or foreign actor scene dependencies");
    if (&inputs.send->priority_pool() != inputs.party.get())
        throw std::invalid_argument("Scene and world send must share the same party buffer owner");
    auto retained = std::make_shared<SceneOwner>();
    retained->inputs = std::move(inputs);
    auto weak = session.weak_from_this();
    if (weak.expired()) throw std::logic_error("Scene requires retained session");
    retained->services = std::make_shared<SceneServices>(strand, weak, retained->inputs);
    retained->scene = std::make_unique<game::VerticalScene>(
        session.channel(), game::vertical_world_actor_zone(weak), session.party_user(),
        *retained->inputs.party, *retained->services, *retained->inputs.database);
    // Alias the scene with the actual retained provider bundle. A scene lease
    // cannot outlive its borrowed providers, and does not own the session.
    std::shared_ptr<game::VerticalScene> scene(retained, retained->scene.get());
    return game::vertical_world_actor_scene(std::move(scene));
}
}

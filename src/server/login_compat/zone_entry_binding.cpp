#include "zone_entry_binding.hpp"
#include "eternity/game/cell_entry_view.hpp"
#include <cmath>
#include <stdexcept>
#include <variant>

namespace ep45::world {
namespace {
using Lease = std::variant<game::MobPrimaryZoneLease,game::MobInstanceZoneLease>;

Lease pin_zone(game::MobPrimaryZones& authority, game::RuntimeZone& zone) {
    if (!zone.map || !zone.users || !zone.npcs || !zone.mobs || !zone.corpses ||
        !zone.items || !zone.environment)
        throw std::invalid_argument("Entry requires a complete live zone");
    if (zone.map->settings.create_type == 0) {
        auto lease = authority.lease_primary(zone);
        if (!lease) throw std::logic_error("Primary zone is unavailable");
        return Lease(std::move(lease));
    }
    auto lease = authority.lease_instance(zone);
    if (!lease) throw std::logic_error("Instance zone is unavailable");
    return Lease(std::move(lease));
}

struct EntryOwner final : game::UserCellSnapshotServices {
    game::VerticalWorldSession::Strand strand;
    std::weak_ptr<game::VerticalWorldSession> session;
    game::RuntimeZone& zone;
    ZoneEntryInputs inputs;
    Lease lease;

    EntryOwner(game::VerticalWorldSession::Strand executor,
               game::VerticalWorldSession& user, game::RuntimeZone& map,
               ZoneEntryInputs services, Lease retained)
        : strand(std::move(executor)), session(user.weak_from_this()), zone(map),
          inputs(std::move(services)), lease(std::move(retained)) {}

    std::shared_ptr<game::VerticalWorldSession> viewer() const {
        if (!strand.running_in_this_thread()) throw std::logic_error("Entry outside world strand");
        auto owner = session.lock();
        if (!owner || owner->closing() || owner->failed() || !owner->world_user() ||
            owner->admission().zone != &zone || owner->admission().location != 3 ||
            owner->zone_entry().character_id != owner->world_user()->actor.id())
            throw std::logic_error("Entry lost its actual waiting session");
        return owner;
    }
    std::shared_ptr<void> retain(game::Actor& actor) override {
        auto held = inputs.send->retain_actor(actor);
        if (!held || zone.users->find_actor(actor.id()) != &actor)
            throw std::logic_error("Snapshot subject is not retained in this zone");
        return held;
    }
    game::UserViewLiveAppearance appearance(const game::Actor& actor) override {
        const auto live = inputs.appearance(actor);
        return game::capture_user_view_appearance(*zone.users, actor, live.permission,
                                                   live.direction, live.guild_level);
    }
    std::array<std::uint8_t,4> speed_stack_bytes() override {
        return inputs.speed_stack_bytes();
    }
    void send_self(const net::Packet& packet) override {
        auto owner = viewer();
        if (!owner->channel().send) throw std::logic_error("Entry connection unavailable");
        owner->channel().send(packet);
    }
    void snapshots(game::CellCoordinates center) {
        auto owner = viewer();
        auto& actor = owner->world_user()->actor;
        if (zone.users->find_actor(actor.id()) != &actor)
            throw std::logic_error("Entry snapshot before actual zone attachment");
        auto pin = retain(actor);
        game::CellSnapshot snapshot(*zone.users,*zone.corpses,*zone.mobs,*zone.npcs,
                                    *zone.items,*zone.environment,*this);
        const auto size = zone.map->definition.geometry().cell_count();
        game::visit_cell_entry_view(size,size,center,[&](game::CellCoordinates cell) {
            snapshot.enter(cell);
        });
    }
};
}

void configure_initial_admission(game::VerticalWorldSession& session,
    game::WorldAdmissionUser& user, const game::PlayerSnapshot& snapshot) {
    const auto& core = snapshot.core;
    auto& entry = session.zone_entry();
    if (&user != &session.admission() || user.user_id != session.account_id() ||
        core.user_id != user.user_id || !session.world_user() ||
        session.world_user()->actor.id() != core.character.id ||
        entry.character_id != core.character.id || user.location != 1 ||
        user.map != core.character.map || entry.map != core.character.map ||
        !std::isfinite(entry.position.x) || !std::isfinite(entry.position.y) ||
        !std::isfinite(entry.position.z))
        throw std::invalid_argument("Foreign or invalid initial admission state");
    // Do not reset access.instance_owner, guild or party, or invent GM status.
    user.access.permission = entry.permission;
}

game::ZoneActorEntryServices make_zone_entry_services(
    game::VerticalWorldSession::Strand strand, game::VerticalWorldSession& session,
    game::RuntimeZone& zone, ZoneEntryInputs inputs) {
    if (!strand.running_in_this_thread() || !inputs.authority || !inputs.send ||
        !inputs.appearance || !inputs.speed_stack_bytes || !inputs.obelisks ||
        !inputs.nprotect || !inputs.diagnostic || !session.channel().send ||
        !session.channel().disconnect_with_reason || session.weak_from_this().expired())
        throw std::invalid_argument("Incomplete live zone entry dependencies");
    if (session.closing() || session.failed() || session.admission().zone != &zone ||
        session.admission().location != 3 || !session.world_user())
        throw std::logic_error("Session is not waiting for this zone");
    auto lease = pin_zone(*inputs.authority, zone);
    auto owner = std::make_shared<EntryOwner>(std::move(strand), session, zone,
                                             std::move(inputs), std::move(lease));
    return {
        [owner](game::CellCoordinates center, net::Packet packet) {
            auto viewer = owner->viewer();
            if (owner->zone.users->find_actor(viewer->world_user()->actor.id()) != &viewer->world_user()->actor)
                throw std::logic_error("Entry appearance before actual attachment");
            send_zone_cell_view(owner->zone, center, packet, *owner->inputs.send);
        },
        [owner](game::CellCoordinates cell) { owner->snapshots(cell); },
        [owner] { auto viewer = owner->viewer(); owner->inputs.obelisks(*viewer,owner->zone); },
        [owner] { auto viewer = owner->viewer(); owner->inputs.nprotect(*viewer); },
        [owner] { auto viewer = owner->viewer(); owner->inputs.diagnostic(*viewer,owner->zone); },
        [owner](std::uint32_t reason) { auto viewer = owner->viewer(); viewer->channel().disconnect_with_reason(reason); }
    };
}
}

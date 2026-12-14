#pragma once
#include "actor_scene_binding.hpp"
#include "eternity/game/mob_primary_zones.hpp"
#include "eternity/game/zone_entry.hpp"
#include "eternity/game/user_view_actor_publication.hpp"
#include <array>
#include <functional>
#include <memory>

namespace ep45::world {
struct ZoneEntryInputs {
    std::shared_ptr<game::MobPrimaryZones> authority;
    std::shared_ptr<game::WorldNativeSendPorts> send;
    // These are live providers, not entry-time cached values. Appearance must
    // resolve current permission, direction and guild level. Position is
    // independently read from the canonical zone membership by this adapter.
    std::function<game::UserViewLiveAppearance(const game::Actor&)> appearance;
    // Explicit policy for the original packet's four indeterminate bytes.
    std::function<std::array<std::uint8_t,4>()> speed_stack_bytes;
    std::function<void(game::VerticalWorldSession&,game::RuntimeZone&)> obelisks;
    std::function<void(game::VerticalWorldSession&)> nprotect;
    std::function<void(game::VerticalWorldSession&,game::RuntimeZone&)> diagnostic;
};

// Called by the real session owner's entry_services provider, on its world
// strand, after the actual zone has been selected and waiting membership set.
// Holds the exact zone lease through synchronous entry and snapshot delivery.
// All supplied providers must obey enter_zone_actor's nonthrowing delivery
// contract; exceptions are failures, not successful admission.
game::ZoneActorEntryServices make_zone_entry_services(
    game::VerticalWorldSession::Strand strand,
    game::VerticalWorldSession& session, game::RuntimeZone& zone,
    ZoneEntryInputs inputs);

// Bind initial permission from the authenticated session, not client data.
// Existing live party/guild/access providers still own the remaining fields.
void configure_initial_admission(game::VerticalWorldSession& session,
    game::WorldAdmissionUser& user, const game::PlayerSnapshot& snapshot);
}

#pragma once
#include "world_resources.hpp"
#include "world_schedule.hpp"
#include "movement_binding.hpp"
#include "save_binding.hpp"
#include "zone_selector.hpp"
#include "mob_runtime_owner.hpp"
#include "live_world_lifecycle.hpp"

namespace ep45::world {
// All remaining providers are actual deployment owners. No empty gameplay,
// successful fake save, or login/roster-only fallback may satisfy this input.
struct WorldHostInputs {
    std::shared_ptr<void> lifetime;
    std::shared_ptr<WorldResources> resources;
    asio::any_io_executor database_executor;
    std::shared_ptr<eternity::session::Registry> network;
    std::uint8_t realm=0;
    std::size_t max_packets=0,max_bytes=0;
    game::WorldUserPorts world_users;
    SessionOwner::Runtime::Ports runtime;
    game::VerticalWorldSessionAdmissionPorts admission;
    ZoneSelector::Failure selection_failure;
    SaveInputs save;
    // Caller supplies original inherited allocation values, not a guessed
    // initialized death state. Actor initializes its own deadline.
    std::function<game::ActorDeathMetadata(game::VerticalWorldSession&)> death_metadata;
    MovementInputs movement;
    SessionOwner::ZoneCompletion zone_completion;
    SessionOwner::ZoneServices::Ports zone_disconnect;
    MobRuntimePorts mob;
    std::uint32_t mob_id_seed=0,mob_skill_id_seed=0;
    ZoneObjectPorts objects;
    std::function<game::ZoneLocalTime()> local_time;
    game::MobPrimaryZoneTransport transport;
    game::VerticalWorldPorts world;
    game::WorldFrameDriver::OverrunCounter overruns;
    game::WorldFrameDriver::Failure failure;
    // Called once after the owner, movement, shared mob pool and init exist.
    // The returned providers must borrow those exact owners; do not capture
    // a strong owner alias in any callback retained by that owner.
    std::function<WorldScheduleInputs(const std::shared_ptr<SessionOwner>&,
        game::WorldUsers&,game::MobPool&,const std::shared_ptr<game::MobInitPorts>&,
        const std::shared_ptr<WorldResources>&)> schedule;
};
struct PreparedWorldHost {
    // Alias owns resources/world users/movement through SessionOwner teardown.
    std::shared_ptr<SessionOwner> owner;
    std::shared_ptr<Root> root;
    std::shared_ptr<WorldResources> resources;
    std::shared_ptr<eternity::session::Registry> network;
    SelectionInputs selection;
    eternity::net::LoadCharacters roster;
    eternity::net::DispatchCharacter commands;
};
// Constructs an unstarted graph, on the actual world strand. No listener,
// realm publication or gameplay readiness assertion. The caller must retain
// the graph through the real lifecycle and release external aliases on drain.
PreparedWorldHost prepare_world_host(Root::Strand,WorldHostInputs);

// Start the actual prepared host, keeping realm offline. On failure retain
// host and any constructed transport for the actual shutdown procedure.
void start_prepared_host(asio::io_context&,Root::Strand,PreparedWorldHost&,
    const std::shared_ptr<eternity::auth::RealmDirectory>&,
    eternity::net::WorldServerOptions,std::shared_ptr<eternity::net::WorldServer>&);

// Construct both listeners using the prepared host's exact registry and realm
// directory. Login stays unstarted until the world start has returned.
// The caller retains any constructed listener on failure and drains it.
// Authentication must be the actual isolated identity/limiter backend.
void start_prepared_endpoints(asio::io_context&,Root::Strand,PreparedWorldHost&,
    const std::shared_ptr<eternity::auth::RealmDirectory>&,
    eternity::net::LoginServerOptions,eternity::net::Authenticate,
    eternity::net::WorldServerOptions,std::shared_ptr<eternity::net::LoginServer>&,
    std::shared_ptr<eternity::net::WorldServer>&);

// Transfer existing aliases only after shutdown coordinator construction
// succeeds. Retain returned coordinator before calling begin() and poll().
std::unique_ptr<LiveWorldShutdown> take_host_shutdown(Root::Strand,PreparedWorldHost&,
    std::shared_ptr<eternity::net::LoginServer>&,
    std::shared_ptr<eternity::net::WorldServer>&,
    const std::shared_ptr<eternity::auth::RealmDirectory>&,LiveShutdownInputs);
}

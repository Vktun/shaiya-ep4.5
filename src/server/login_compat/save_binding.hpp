#pragma once
#include "live_world_binding.hpp"
#include "eternity/game/vertical_world_session_sql_preparation_provider.hpp"
#include <atomic>
#include <filesystem>
#include <optional>
#include <span>
#include <mutex>

namespace ep45::world {
namespace game = eternity::game;

// Observations only: original 0302 and legacy_success do not establish that
// a transaction committed or a recovery file was successfully written.
struct SaveObservations {
    std::atomic<std::uint64_t> diagnostic_events{0};
};
struct SaveInputs {
    std::shared_ptr<game::DbJobDispatcher> dispatcher;
    eternity::storage::SqlServerConfig database;
    std::uint8_t database_id=1;
    std::filesystem::path recovery_directory;
    std::shared_ptr<SaveObservations> observations;
    game::VerticalWorldSessionSqlPreparationServices services;
};

// Use the canonical social account mutex, actual ACK router and dedicated SQL
// preparation. The caller supplies real lifecycle and social persistence ports.
SessionOwner::RuntimePreparationProvider make_save_preparation(SaveInputs inputs);

// Native guard for the original DB-agent 0703 whole-item move/swap. The
// already-recovered game transaction must supply its BEFORE identities and
// original outgoing packet. This is not a client equip handler, does not
// move Actor objects, and deliberately does not support stack merge/split.
struct BagMoveIdentity {
    std::uint64_t uid;
    std::uint8_t count;
};
void guarded_replica_bag_move(game::CharacterReplica&,std::recursive_mutex& save_mutex,
    std::uint32_t account,std::uint32_t character,std::span<const std::uint8_t> packet,
    BagMoveIdentity source,std::optional<BagMoveIdentity> destination);

// Save a live actor's current position, not its login snapshot. Reject foreign
// membership or invalid position rather than inventing coordinates.
game::UserPosition live_save_position(game::VerticalWorldSession& session, game::Actor& actor);
}

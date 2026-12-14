#pragma once
#include "live_world_binding.hpp"
#include "world_shutdown_order.hpp"
#include "eternity/net/login_server.hpp"
#include <atomic>
#include <functional>

namespace ep45::world {
// Actual reference-bound startup, not an alternative WorldRoot or server.
// The owner retains the precomposed root even on failure. The caller must
// keep the realm offline and socket/world executors alive. No realm is
// advertised here. A partially started root requires real cleanup.
void start_live_endpoint(asio::io_context& socket_io,Root::Strand strand,
    const std::shared_ptr<Root>& root,const std::shared_ptr<SessionOwner>& owner,
    const std::shared_ptr<eternity::session::Registry>& network,
    const std::shared_ptr<eternity::auth::RealmDirectory>& realms,
    eternity::net::WorldServerOptions options,
    eternity::net::LoadCharacters roster,eternity::net::DispatchCharacter commands,
    SelectionInputs selection,std::shared_ptr<eternity::net::WorldServer>& transport);

struct LiveShutdownInputs {
    // All trackers must be the actual trackers of this root's session registry.
    std::vector<std::shared_ptr<Root::Tracker>> trackers;
    // Both callbacks run on the world strand and must never block it.
    // Fence actual external/untracked producers and traffic, but leave the
    // root's tracked DB/session/instance work running until its own drain.
    std::function<bool()> external_producers_fenced;
    // After root drain: actual socket executor/handler/worker quiescence.
    // Keep required world/DB executors alive; release other root aliases.
    std::function<bool()> socket_quiescent;
};

// Null LoginServer/WorldServer is permitted only if that listener was never
// constructed. Every actual transport must still return a real stop receipt.
// Retain this object and all real service dependencies until complete. Poll
// on the world strand, with both transport and DB executors still running.
// Blocked means retain owners for explicit recovery, not safe destruction.
class LiveWorldShutdown final {
public:
    using Phase=runtime::WorldShutdownOrder::Phase;
    LiveWorldShutdown(Root::Strand,const std::shared_ptr<Root>&,
        const std::shared_ptr<SessionOwner>&,
        std::shared_ptr<eternity::net::LoginServer>,
        std::shared_ptr<eternity::net::WorldServer>,
        std::shared_ptr<eternity::auth::RealmDirectory>,LiveShutdownInputs);
    LiveWorldShutdown(const LiveWorldShutdown&)=delete;
    LiveWorldShutdown& operator=(const LiveWorldShutdown&)=delete;
    void begin();
    Phase poll();
    Phase phase()const noexcept{return order_.phase();}
private:
    struct Receipts {
        std::atomic<bool> login{false};
        // 0=pending, 1=success, 2=application close failure.
        std::atomic<unsigned> world{0};
        std::atomic<bool> db{false};
    };
    void require_strand() const;
    void poll_transport();
    Root::Strand strand_;
    std::shared_ptr<SessionOwner> owner_;
    std::shared_ptr<Root> root_;
    std::shared_ptr<eternity::net::LoginServer> login_;
    std::shared_ptr<eternity::net::WorldServer> world_;
    std::shared_ptr<eternity::auth::RealmDirectory> realms_;
    LiveShutdownInputs inputs_;
    std::shared_ptr<Receipts> receipts_=std::make_shared<Receipts>();
    runtime::TransportDrain sockets_;
    runtime::WorldShutdownOrder order_;
};
}

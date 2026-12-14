#include "live_world_binding.hpp"
#include "zone_selector.hpp"
#include <asio/post.hpp>
#include <optional>
#include <stdexcept>
#include <utility>

namespace ep45::world {
namespace game = eternity::game;
namespace net = eternity::net;
namespace session = eternity::session;

std::shared_ptr<Root> compose_root(Root::Strand strand,
    const std::shared_ptr<SessionOwner>& owner, RootInputs inputs) {
    if (!strand.running_in_this_thread() || !owner || !inputs.maps ||
        !inputs.mob_pool || &inputs.zones.pool != inputs.mob_pool.get() ||
        !inputs.overruns || !inputs.update || !inputs.failure || !inputs.selector ||
        inputs.zones.enqueue_wait)
        throw std::invalid_argument("Incomplete real world providers or wrong strand");
    // Validate before moving the pool and creating any world authority.
    inputs.selector->require_unbound(strand, inputs.maps);
    // Both aliases retain exactly the same session owner, not a second
    // independent world admission list or account registry.
    auto bindings = SessionOwner::root_bindings(owner);
    auto selector = inputs.selector;
    auto maps = inputs.maps;
    // MobZoneServices requires an enqueue provider at construction. Resolve
    // the circular dependency through the same weak-root selector, before
    // the world starts. No caller-supplied shadow queue is accepted.
    inputs.zones.enqueue_wait = [selector](game::RuntimeZone& zone) {
        selector->enqueue_wait(zone);
    };
    auto update = [selector, action = std::move(bindings.update_admission)] { selector->pass(action); };
    auto update_zone = [selector, action = std::move(bindings.update_zone_wait_packets)](game::RuntimeZone& zone) {
        selector->pass([&] { action(zone); });
    };
    auto root = Root::create_with_session_owner(std::move(strand), std::move(inputs.maps),
        std::move(inputs.zones), std::move(inputs.mob_pool), std::move(inputs.transport),
        std::move(inputs.ports), std::move(bindings.sessions), std::move(bindings.admission),
        std::move(update), std::move(update_zone),
        std::move(inputs.overruns), std::move(inputs.update), std::move(inputs.failure));
    selector->bind_root(root, maps);
    return root;
}

std::shared_ptr<net::WorldServer> bind_live_transport(
    asio::io_context& socket_io, Root::Strand strand,
    const std::shared_ptr<Root>& root, const std::shared_ptr<SessionOwner>& owner,
    const std::shared_ptr<session::Registry>& network, net::WorldServerOptions options,
    net::LoadCharacters roster, net::DispatchCharacter commands, SelectionInputs selection, bool prepare_offline) {
    if (!strand.running_in_this_thread() || !root || !owner || !network ||
        !roster || !commands || !selection.database_id || !selection.inventory ||
        !selection.skills || !selection.quests || !selection.points)
        throw std::invalid_argument("Incomplete live selection dependencies");
    if (options.address != "127.0.0.1" || options.realm >= 254 ||
        (selection.database.server != "127.0.0.1" && selection.database.server != "localhost"))
        throw std::invalid_argument("Only isolated loopback test endpoints are supported");
    auto& registry = owner->registry();
    if ((prepare_offline ? (!root->world_accepts_initialization() || root->world_send_running())
                         : !root->world_send_running()) || &root->admission() != &owner->world() ||
        !registry.matches_network_binding(network, options.realm) ||
        registry.admission_closed())
        throw std::logic_error("World root or network owner mismatch, or world not running");
    auto identity = registry.owner_identity();
    if (!identity || (options.owner_identity && options.owner_identity != identity) ||
        options.retained_world_lookup)
        throw std::invalid_argument("Conflicting or missing world authority");
    options.owner_identity = std::move(identity);

    // The socket strand cannot read the retained world registry directly.
    // Report even a closing owner as retained until its actual release.
    std::weak_ptr<SessionOwner> weak = owner;
    options.retained_world_lookup = [strand, weak](std::uint32_t account,
            std::function<void(std::optional<bool>)> done) {
        try {
            asio::post(strand, [weak, account, done] {
                std::optional<bool> value;
                try {
                    if (auto current = weak.lock())
                        value = static_cast<bool>(current->registry().find_account(account));
                } catch (...) { value.reset(); }
                done(value);
            });
        } catch (...) { done(std::nullopt); }
    };

    auto factory = owner->sql_factory(std::move(roster), std::move(commands),
        std::move(selection.database), selection.database_id, "PS_GameData",
        std::move(selection.inventory), std::move(selection.skills),
        std::move(selection.quests), std::move(selection.points));

    // Retain real owners until every application and the transport factory
    // are released. Root must be destroyed before final owner shutdown.
    net::WorldApplicationFactory retained =
        [owner, root, factory = std::move(factory)](const session::LoginSession& account,
                                                  net::WorldChannel channel) {
            return factory(account, std::move(channel));
        };
    return std::make_shared<net::WorldServer>(socket_io, std::move(options), network,
                                              std::move(retained));
}
}

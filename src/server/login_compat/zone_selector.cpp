#include "zone_selector.hpp"
#include <stdexcept>
#include <utility>

namespace ep45::world {
namespace game = eternity::game;

ZoneSelector::ZoneSelector(Root::Strand strand, std::shared_ptr<game::ServerMaps> maps,
                           Failure failure)
    : strand_(std::move(strand)), maps_(std::move(maps)), failure_(std::move(failure)) {
    if (!maps_ || !failure_) throw std::invalid_argument("Missing zone selector owners");
}
void ZoneSelector::require_unbound(const Root::Strand& strand,
                                   const std::shared_ptr<game::ServerMaps>& maps) const {
    if (!strand_.running_in_this_thread() || strand != strand_ || bound_ || maps != maps_)
        throw std::invalid_argument("Foreign strand, maps or duplicate root binding");
}
void ZoneSelector::bind_root(const std::shared_ptr<Root>& root,
                             const std::shared_ptr<game::ServerMaps>& maps) {
    require_unbound(strand_, maps);
    if (!root) throw std::invalid_argument("Missing world root");
    root_ = root;
    bound_ = true;
}
void ZoneSelector::pass(const std::function<void()>& action) {
    auto root = root_.lock();
    if (!strand_.running_in_this_thread() || !bound_ || !root)
        throw std::logic_error("Admission pass outside its retained world");
    scope_.run(action);
}
void ZoneSelector::enqueue_wait(game::RuntimeZone& zone) {
    if (!strand_.running_in_this_thread() || !bound_)
        throw std::logic_error("Instance enqueue outside its world strand or before binding");
    auto root = root_.lock();
    if (!root || !root->world_send_running())
        throw std::logic_error("Instance enqueue requires accepting world");
    if (!zone.map || zone.map->settings.create_type == 0 ||
        zone.map->settings.id < 0 || zone.map->settings.id > 65535 ||
        maps_->find(static_cast<std::uint16_t>(zone.map->settings.id)) != zone.map)
        throw std::invalid_argument("Foreign map or primary zone cannot enter instance queue");
    // The reference ZoneRegistry has already published this actual instance.
    // Use its one root-owned waiting list, with original FIFO promotion.
    promotions_.require_enqueue_capacity();
    root->thread_zones().enqueue_wait(zone);
    promotions_.accepted_enqueue();
}
bool ZoneSelector::observe_promotions(Root& root) {
    auto held=root_.lock();
    if(!strand_.running_in_this_thread()||!bound_||held.get()!=&root||!root.world_send_running())
        throw std::logic_error("Promotion observation outside bound frame");
    return promotions_.at_frame_start(root.thread_zones().pending_count());
}
game::RuntimeZone* ZoneSelector::select(game::VerticalWorldSession& session) noexcept {
    try {
        if (!strand_.running_in_this_thread() || !scope_.active())
            throw std::logic_error("Map selection outside admission pass");
        auto root = root_.lock();
        if (!root || !root->world_send_running())
            throw std::logic_error("World is not accepting map selections");
        auto& user = session.admission();
        if (session.closing() || session.failed() || !session.world_user() ||
            user.user_id != session.account_id() || (user.location != 2 && user.location != 3))
            return nullptr;
        const auto* map = maps_->find(user.map);
        if (!map) return nullptr;
        auto authority = root->world().zones();
        if (!authority) throw std::logic_error("Missing actual zone authority");
        game::RuntimeZone* selected = nullptr;
        auto inspect = [&](game::RuntimeZone& zone) {
            if (zone.map != map || !zone.users || !zone.mobs || !zone.npcs ||
                !zone.items || !zone.corpses || !zone.environment)
                throw std::logic_error("Selected map is incomplete or foreign");
            selected = &zone;
        };
        // A location-3 recheck must not create another private instance or
        // change the already installed zone-wait list.
        if (user.location == 3) {
            if (!user.zone || user.zone->map != map) return nullptr;
            if (map->settings.create_type == 0) {
                auto lease = authority->lease_primary(*user.zone);
                if (!lease) return nullptr;
                lease.visit(inspect);
                scope_.retain(Lease(std::move(lease)));
            } else {
                auto lease = authority->lease_instance(*user.zone);
                if (!lease) return nullptr;
                lease.visit(inspect);
                scope_.retain(Lease(std::move(lease)));
            }
        } else if (map->settings.create_type == 0) {
            auto lease = authority->lease(authority->map_index(*map));
            if (!lease) return nullptr;
            lease.visit(inspect);
            scope_.retain(Lease(std::move(lease)));
        } else {
            // Use the original instance selection policy for party/guild/rank,
            // permission and shared/private creation. No substitute rules.
            auto lease = root->select_instance(user.map, user.access);
            if (!lease) return nullptr;
            lease.visit(inspect);
            scope_.retain(Lease(std::move(lease)));
        }
        return selected;
    } catch (...) {
        // No exception may escape into WorldAdmission after it popped a
        // waiting user. The failure provider must record/recover real faults
        // without destroying session state synchronously.
        try { failure_(session,std::current_exception()); } catch (...) {}
        return nullptr;
    }
}
}

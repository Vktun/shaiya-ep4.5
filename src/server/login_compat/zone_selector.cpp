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
void ZoneSelector::bind_root(const std::shared_ptr<Root>& root,
                             const std::shared_ptr<game::ServerMaps>& maps) {
    if (!strand_.running_in_this_thread() || bound_ || !root || maps != maps_)
        throw std::invalid_argument("Foreign or duplicate zone root binding");
    root_ = root;
    bound_ = true;
}
void ZoneSelector::pass(const std::function<void()>& action) {
    if (!strand_.running_in_this_thread() || !bound_ || root_.expired())
        throw std::logic_error("Admission pass outside its retained world");
    scope_.run(action);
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

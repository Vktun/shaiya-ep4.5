#pragma once
#include "live_world_binding.hpp"
#include "selection_scope.hpp"
#include <exception>
#include <functional>
#include <variant>

namespace ep45::world {

// Construct before SessionOwner. Install select() as its real select_zone
// provider. compose_root binds the same maps and wraps the admission passes.
class ZoneSelector final {
public:
    using Failure = std::function<void(eternity::game::VerticalWorldSession&,std::exception_ptr)>;
    ZoneSelector(Root::Strand strand, std::shared_ptr<eternity::game::ServerMaps> maps,
                 Failure failure);
    void bind_root(const std::shared_ptr<Root>& root,
                   const std::shared_ptr<eternity::game::ServerMaps>& maps);
    void pass(const std::function<void()>& action);
    eternity::game::RuntimeZone* select(eternity::game::VerticalWorldSession& session) noexcept;
private:
    using Lease = std::variant<eternity::game::MobPrimaryZoneLease,
                               eternity::game::MobInstanceZoneLease>;
    Root::Strand strand_;
    std::shared_ptr<eternity::game::ServerMaps> maps_;
    std::weak_ptr<Root> root_;
    Failure failure_;
    runtime::SelectionScope<Lease> scope_;
    bool bound_ = false;
};
}

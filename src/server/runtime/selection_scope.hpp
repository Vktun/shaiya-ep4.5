#pragma once
#include <functional>
#include <stdexcept>
#include <utility>
#include <vector>

namespace ep45::runtime {
// Single serialized executor. Keep acquired leases until the entire
// admission pass returns, including installation of waiting membership.
// Nested passes share the outer fence; exceptions also release leases.
template<class Lease> class SelectionScope final {
public:
    SelectionScope() = default;
    SelectionScope(const SelectionScope&) = delete;
    SelectionScope& operator=(const SelectionScope&) = delete;

    void run(const std::function<void()>& action) {
        if (!action) throw std::invalid_argument("Missing admission pass");
        if (active_) { action(); return; }
        active_ = true;
        struct Guard {
            SelectionScope& scope;
            ~Guard() { scope.leases_.clear(); scope.active_ = false; }
        } guard{*this};
        action();
    }
    void retain(Lease lease) {
        if (!active_) throw std::logic_error("Selection outside admission pass");
        leases_.push_back(std::move(lease));
    }
    bool active() const noexcept { return active_; }
    std::size_t retained() const noexcept { return leases_.size(); }
private:
    bool active_ = false;
    std::vector<Lease> leases_;
};
}

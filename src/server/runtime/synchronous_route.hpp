#pragma once
#include <functional>
#include <stdexcept>
#include <utility>

namespace ep45::runtime {
// Select one downstream callback during a synchronous wrapper invocation.
// The callback may start asynchronous work; it must be selected synchronously.
// Clear before invocation so reentrant independent routes cannot inherit it.
template<class Callback> class SynchronousRoute {
public:
    template<class F> void run(Callback route, F&& wrapper) {
        if (!route || pending_) throw std::logic_error("Invalid or nested unconsumed route");
        pending_ = std::move(route);
        struct Guard {
            Callback& pending;
            ~Guard() { pending = {}; }
        } guard{pending_};
        std::forward<F>(wrapper)();
        if (pending_) throw std::logic_error("Wrapper did not consume route");
    }
    Callback take() {
        if (!pending_) throw std::logic_error("No synchronous route selected");
        return std::exchange(pending_, {});
    }
private:
    Callback pending_;
};
}

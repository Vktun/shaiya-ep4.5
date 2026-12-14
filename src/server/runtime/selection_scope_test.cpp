#include "selection_scope.hpp"
#include <iostream>
#include <memory>
#include <stdexcept>

void require(bool value) { if (!value) throw std::runtime_error("Selection scope mismatch"); }
int main() {
    try {
        ep45::runtime::SelectionScope<std::unique_ptr<int>> scope;
        bool refused = false;
        try { scope.retain(std::make_unique<int>(0)); }
        catch (const std::logic_error&) { refused = true; }
        require(refused && !scope.active());
        scope.run([&] {
            scope.retain(std::make_unique<int>(1));
            scope.run([&] {
                scope.retain(std::make_unique<int>(2));
                require(scope.retained() == 2);
            });
            require(scope.active() && scope.retained() == 2);
        });
        require(!scope.active() && scope.retained() == 0);
        bool failed = false;
        try { scope.run([&] {
            scope.retain(std::make_unique<int>(3));
            throw std::runtime_error("Fixture failure");
        }); } catch (const std::runtime_error&) { failed = true; }
        require(failed && !scope.active() && scope.retained() == 0);
        scope.run([&] { scope.retain(std::make_unique<int>(4)); });
        require(!scope.active() && scope.retained() == 0);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n'; return 1;
    }
}

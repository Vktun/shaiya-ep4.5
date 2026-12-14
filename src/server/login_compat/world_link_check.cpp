#include <iostream>

int main() {
    // Successful executable linking is the only assertion here. No server,
    // SQL, world object, or client is initialized by this check.
    std::cout << "Full adapter archive linked; runtime not exercised.\n";
    return 0;
}

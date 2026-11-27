#include "http.hpp"
#include <iostream>
#include <thread>
int main() {
    machess::Http http;
    bool done = false;
    int exit = 1;
    http.start({"GET", "/api/account", "", "", false}, {}, [&](machess::Response r) {
        std::cout << "Live unauthenticated TLS GET /api/account: HTTP " << r.status;
        if (!r.error.empty())
            std::cout << " (" << r.error << ")";
        std::cout << "; no credentials supplied\n";
        exit = r.status == 401 && r.error.empty() ? 0 : 1;
        done = true;
    });
    auto end = machess::monotonic_ms() + 25000;
    while (!done && machess::monotonic_ms() < end) {
        http.pump();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return exit;
}

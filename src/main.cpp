#include "ui.hpp"
#include "version.hpp"
#include <iostream>
int main(int argc, char **argv) {
    bool smoke = false;
    std::string screenshots = "artifacts", token, offline_smoke, smoke_state;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--version") {
            std::cout << "Machess " MACHESS_VERSION " " MACHESS_PLATFORM " " MACHESS_ARCH "\n";
            return 0;
        } else if (a == "--smoke-test")
            smoke = true;
        else if (a.rfind("--offline-smoke=", 0) == 0) offline_smoke = a.substr(16);
        else if (a.rfind("--smoke-state-dir=", 0) == 0) smoke_state = a.substr(18);
        else if (a.rfind("--screenshot-dir=", 0) == 0)
            screenshots = a.substr(17);
        else if (a.rfind("--token-file=", 0) == 0)
            token = a.substr(13);
        else if (a == "--help") {
            std::cout << "Machess [--token-file=PATH] [--smoke-test --screenshot-dir=DIR]\n";
            return 0;
        } else {
            std::cerr << "Неизвестный аргумент\n";
            return 2;
        }
    }
    gtk_init(&argc, &argv);
    try {
        machess::App app(smoke, screenshots, token, offline_smoke, smoke_state);
        return app.run();
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}

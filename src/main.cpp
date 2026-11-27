#include "ui.hpp"
#include <iostream>
int main(int argc, char **argv) {
    bool smoke = false;
    std::string screenshots = "artifacts", token;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--smoke-test")
            smoke = true;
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
        machess::App app(smoke, screenshots, token);
        return app.run();
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}

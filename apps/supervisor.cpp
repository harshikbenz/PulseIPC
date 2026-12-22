#include "pulse/posix.hpp"
#include <csignal>
#include <iostream>
#include <string_view>

int main(int argc, char** argv) try {
    using namespace pulse;
    signal(SIGPIPE, SIG_IGN);
    if (argc == 2 && std::string_view(argv[1]) == "--worker") return 0;
    if (argc == 3 && std::string_view(argv[1]) == "exec") return launch(argv[2]);
    if (argc == 2) {
        const std::string_view mode(argv[1]);
        if (mode == "pipe" || mode == "socket") {
            stream_replay(mode == "socket", 10000);
            std::cout << mode << " verified 10000 events\n";
            return 0;
        }
    }
    std::cerr << "usage: supervisor pipe|socket|exec PATH\n";
    return 2;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}

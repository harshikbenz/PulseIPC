#include "pulse/log.hpp"
#include <iostream>
#include <string_view>
using namespace pulse;

int main(int argc,char** argv) try {
    if (argc!=3) throw std::invalid_argument("usage: ticklog create|replay PATH");
    std::string_view mode(argv[1]);
    if (mode=="create") {
        TickLog log(argv[2],64);
        for (unsigned i=0;i<5;++i) log.append(sample(i));
        std::cout << "committed " << log.size() << " ticks\n";
    } else if (mode=="replay") {
        TickLog log(argv[2]);
        for (u64 i=1;i<=log.size();++i) {
            auto t=log.at(i);
            std::cout << t.seq << ',' << t.instrument << ',' << t.price << ',' << t.qty << '\n';
        }
    } else throw std::invalid_argument("unknown ticklog mode");
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}

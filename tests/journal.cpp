#include "pulse/log.hpp"
#include "check.hpp"
#include <fcntl.h>
#include <iostream>
#include <cstdlib>
using namespace pulse;

int main() {
    char dir[]="/tmp/pulse-journal-XXXXXX";
    CHECK(mkdtemp(dir));
    std::string path=std::string(dir)+"/test.bin";
    {
        TickLog log(path,4);
        expect<std::system_error>([&]{ TickLog other(path,4); });
        expect<std::system_error>([&]{ TickLog other(path); });
        expect<std::invalid_argument>([&]{ log.append(sample(1)); });
        log.append(sample(0));
        expect<std::out_of_range>([&]{ log.at(0); });
        expect<std::out_of_range>([&]{ log.at(2); });
    }
    auto pid=fork();
    CHECK(pid>=0);
    if (!pid) {
        TickLog log(path);
        log.append(sample(1));
        // Simulate losing the writer partway through the next payload.
        Fd fd(open(path.c_str(),O_WRONLY));
        CHECK(pwrite(fd.get(),encode(sample(2)).data(),7,64+2*32)==7);
        _exit(0);
    }
    CHECK(reap(pid)==0);
    {
        TickLog log(path);
        CHECK(log.size()==2 && log.at(2)==sample(1));
        log.append(sample(2));
        log.append(sample(3));
        expect<std::length_error>([&]{ log.append(sample(4)); });
    }
    {
        TickLog log(path);
        for (unsigned i=0;i<4;++i) CHECK(log.at(i+1)==sample(i));
    }
    Fd fd(open(path.c_str(),O_WRONLY));
    Byte changed=0xff;
    CHECK(pwrite(fd.get(),&changed,1,64+12)==1);
    expect<std::runtime_error>([&]{ TickLog bad(path); });
    CHECK(ftruncate(fd.get(),13)==0);
    expect<std::runtime_error>([&]{ TickLog bad(path); });
    CHECK(!unlink(path.c_str()) && !rmdir(dir));
    std::cout << "log recovered partial tail and rejected committed corruption\n";
}

#pragma once
#include "pulse/posix.hpp"
#include <sys/mman.h>
#include <fcntl.h>
#include <string>

namespace pulse {
// Children inherit this mapping. No late joiners need to open it by name.
class Region {
    void* addr_;
    std::size_t bytes_;
    std::string name_;
public:
    explicit Region(std::size_t bytes);
    Region(const Region&) = delete;
    Region& operator=(const Region&) = delete;
    ~Region() { munmap(addr_, bytes_); }
    void* data() const { return addr_; }
    std::size_t size() const { return bytes_; }
    const std::string& name() const { return name_; }
};

struct Header {
    u32 version = 1;
    u32 offset = sizeof(Header);
    u64 records = 0;
    void validate(std::size_t bytes) const {
        if (version != 1 || offset < sizeof(Header) || offset > bytes ||
            records > (bytes - offset) / sizeof(Wire))
            throw std::invalid_argument("bad shared header");
    }
};
}  // namespace pulse

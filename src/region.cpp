#include "pulse/region.hpp"
#include <atomic>
#include <limits>

namespace pulse {
Region::Region(std::size_t bytes) : bytes_(bytes) {
    if (!bytes || bytes > static_cast<std::size_t>(std::numeric_limits<off_t>::max()))
        throw std::invalid_argument("bad mapping size");
#ifdef __APPLE__
    // A sandboxed Mac may prohibit named shm objects. Children inherit the map.
    addr_ = mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANON, -1, 0);
#else
    static std::atomic<unsigned> seq{};
    Fd handle;
    do {
        name_ = "/pulse-" + std::to_string(getpid()) + "-" + std::to_string(seq++);
        handle = Fd(shm_open(name_.c_str(), O_RDWR | O_CREAT | O_EXCL, 0600));
    } while (handle.get() < 0 && errno == EEXIST);
    if (handle.get() < 0) fail("shm_open");
    if (shm_unlink(name_.c_str())) fail("shm_unlink");
    if (ftruncate(handle.get(), bytes)) fail("ftruncate");
    addr_ = mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, handle.get(), 0);
#endif
    if (addr_ == MAP_FAILED) fail("mmap");
}
}  // namespace pulse

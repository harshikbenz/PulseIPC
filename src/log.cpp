#include "pulse/log.hpp"
#include <algorithm>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/stat.h>

namespace pulse {
namespace {
constexpr u32 magic = 0x31435049;  // IPC1
constexpr u32 committed = 0x5449434b;
constexpr std::size_t limit = 1u << 24;

u32 checksum(const Byte* p) {
    u32 crc = UINT32_MAX;
    for (unsigned i=0;i<24;++i) {
        crc ^= p[i];
        for (unsigned j=0;j<8;++j)
            crc = (crc>>1) ^ ((crc&1) ? 0xedb88320u : 0u);
    }
    return ~crc;
}
}  // namespace

TickLog::TickLog(const std::string& path, std::size_t requested) {
    if (requested>limit) throw std::invalid_argument("log capacity");
    int flags = O_RDWR | O_CLOEXEC | O_NOFOLLOW;
    if (requested) flags |= O_CREAT | O_EXCL;
    file_ = Fd(open(path.c_str(),flags,0600));
    int fd = file_.get();
    if (fd<0) fail("open log");
    if (flock(fd,LOCK_EX|LOCK_NB)) fail("lock log");
    if (requested && ftruncate(fd,static_cast<off_t>(64+requested*32))) fail("size log");
    struct stat s{};
    if (fstat(fd,&s)) fail("stat log");
    if (!S_ISREG(s.st_mode) || s.st_size<96 || s.st_size%32 ||
        static_cast<u64>(s.st_size)>64+limit*32) throw std::runtime_error("invalid log size");
    bytes_=static_cast<std::size_t>(s.st_size);
    void* addr=mmap(nullptr,bytes_,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
    if (addr==MAP_FAILED) fail("map log");
    base_=static_cast<Byte*>(addr);
    try {
        if (requested) {
            put(base_,magic);
            put(base_+4,u32(1));
            put(base_+8,u64(requested));
            flush();
        } else scan();
    } catch (...) {
        munmap(base_,bytes_);
        throw;
    }
}

TickLog::~TickLog() { munmap(base_,bytes_); }

void TickLog::flush() {
    if (msync(base_,bytes_,MS_SYNC)) fail("sync mapping");
    if (fsync(file_.get())) fail("sync log");
}

void TickLog::scan() {
    if (get<u32>(base_)!=magic || get<u32>(base_+4)!=1 || get<u64>(base_+8)!=capacity())
        throw std::runtime_error("invalid log header");
    bool tail=false;
    for (std::size_t i=0;i<capacity();++i) {
        auto p=slot(i);
        auto tag=get<u32>(p+28);
        if (!tag) {
            if (tail && std::any_of(p,p+28,[](Byte b){return b!=0;}))
                throw std::runtime_error("nonempty data after log tail");
            tail=true;
            continue;
        }
        if (tail || tag!=committed || get<u32>(p+24)!=checksum(p) || get<u64>(p)!=i+1)
            throw std::runtime_error("damaged committed log record");
        ++count_;
    }
}

Tick TickLog::at(u64 seq) const {
    if (!seq || seq>count_) throw std::out_of_range("log sequence");
    return decode({slot(seq-1),24});
}

void TickLog::append(Tick t) {
    if (count_==capacity()) throw std::length_error("log full");
    if (t.seq!=count_+1) throw std::invalid_argument("non-contiguous sequence");
    auto p=slot(count_);
    const auto w=encode(t);
    std::copy(w.begin(),w.end(),p);
    put(p+24,checksum(p));
    flush(); // Make the payload durable before the commit tag is visible.
    put(p+28,committed);
    flush();
    ++count_;
}
}  // namespace pulse

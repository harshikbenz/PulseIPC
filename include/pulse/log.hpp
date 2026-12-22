#pragma once
#include "pulse/posix.hpp"
#include <string>

namespace pulse {
// One exclusive writer. Each slot has 24 bytes of data, a checksum and a tag.
// A 1-based sequence is also the direct index into the file.
class TickLog {
    Fd file_;
    Byte* base_ = nullptr;
    std::size_t bytes_, count_ = 0;
    Byte* slot(std::size_t i) const { return base_ + 64 + i*32; }
    void flush();
    void scan();
public:
    // A positive capacity creates a new file exclusively. Zero opens an existing file.
    explicit TickLog(const std::string& path, std::size_t capacity=0);
    ~TickLog();
    TickLog(const TickLog&) = delete;
    TickLog& operator=(const TickLog&) = delete;
    std::size_t size() const { return count_; }
    std::size_t capacity() const { return (bytes_-64)/32; }
    Tick at(u64 seq) const;
    void append(Tick t);
};
}  // namespace pulse

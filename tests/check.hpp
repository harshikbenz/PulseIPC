#pragma once
#include <stdexcept>
#define CHECK(x) do { if (!(x)) throw std::runtime_error(#x); } while (false)

template<class Exception, class Fn> void expect(Fn fn) {
    try { fn(); } catch (const Exception&) { return; }
    throw std::runtime_error("expected exception");
}

#pragma once

#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <type_traits>
#include <vector>

namespace snooker::net {

using Bytes = std::vector<uint8_t>;

// Writes and reads the same list of fields, so that the two can not drift apart: a struct has one
// function `fields(archive, value)` for both. Everything is little-endian. What is read has come from
// somebody else's PC: a value outside its limits, or past the end, spoils the whole message.
class Writer {
public:
    static constexpr bool reading = false;
    Bytes out;

    template <class T> void whole(T v, int64_t, int64_t) { put(static_cast<uint64_t>(static_cast<int64_t>(v)), 4); }
    template <class E> void choice(E v, E) { put(static_cast<uint64_t>(v), 1); }
    void flag(bool v) { put(v ? 1 : 0, 1); }
    void bits(uint64_t v) { put(v, 8); }
    void real(double v, double) { put(std::bit_cast<uint64_t>(v), 8); }
    void rough(double v, double) { put(std::bit_cast<uint32_t>(static_cast<float>(v)), 4); } // For show only
    void text(const std::string& s, std::size_t most) {
        const std::size_t n = std::min(s.size(), most);
        put(n, 1);
        out.insert(out.end(), s.begin(), s.begin() + static_cast<std::ptrdiff_t>(n));
    }
    void blob(const Bytes& b) {
        put(b.size(), 4);
        out.insert(out.end(), b.begin(), b.end());
    }
    bool ok() const { return true; }

private:
    void put(uint64_t v, int n) {
        for (int i = 0; i < n; ++i) out.push_back(static_cast<uint8_t>(v >> (8 * i)));
    }
};

class Reader {
public:
    static constexpr bool reading = true;
    explicit Reader(std::span<const uint8_t> in) : in_(in) {}

    template <class T> void whole(T& v, int64_t lo, int64_t hi) {
        const auto x = static_cast<int64_t>(static_cast<int32_t>(static_cast<uint32_t>(get(4))));
        if (x < lo || x > hi) ok_ = false;
        else v = static_cast<T>(x);
    }
    template <class E> void choice(E& v, E last) {
        const uint64_t x = get(1);
        if (x > static_cast<uint64_t>(last)) ok_ = false;
        else v = static_cast<E>(x);
    }
    void flag(bool& v) {
        const uint64_t x = get(1);
        if (x > 1) ok_ = false;
        v = x == 1;
    }
    void bits(uint64_t& v) { v = get(8); }
    void real(double& v, double limit) { take(v, std::bit_cast<double>(get(8)), limit); }
    void rough(double& v, double limit) { take(v, std::bit_cast<float>(static_cast<uint32_t>(get(4))), limit); }
    void text(std::string& s, std::size_t most) {
        const std::size_t n = get(1);
        if (n > most || n > in_.size() - at_) { ok_ = false; return; }
        s.assign(in_.begin() + static_cast<std::ptrdiff_t>(at_), in_.begin() + static_cast<std::ptrdiff_t>(at_ + n));
        at_ += n;
    }
    void blob(Bytes& b) {
        const std::size_t n = get(4);
        if (n > in_.size() - at_) { ok_ = false; return; }
        b.assign(in_.begin() + static_cast<std::ptrdiff_t>(at_), in_.begin() + static_cast<std::ptrdiff_t>(at_ + n));
        at_ += n;
    }
    bool ok() const { return ok_; }
    bool more() const { return ok_ && at_ < in_.size(); }
    bool done() const { return ok_ && at_ == in_.size(); } // Nothing wrong and nothing left

private:
    uint64_t get(std::size_t n) {
        if (n > in_.size() - at_) { ok_ = false; at_ = in_.size(); return 0; }
        uint64_t v = 0;
        for (std::size_t i = 0; i < n; ++i) v |= static_cast<uint64_t>(in_[at_ + i]) << (8 * i);
        at_ += n;
        return v;
    }
    void take(double& v, double x, double limit) {
        if (!std::isfinite(x) || std::abs(x) > limit) ok_ = false;
        else v = x;
    }
    std::span<const uint8_t> in_;
    std::size_t at_ = 0;
    bool ok_ = true;
};

} // namespace snooker::net

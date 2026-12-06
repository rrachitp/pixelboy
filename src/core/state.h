#pragma once

#include <array>
#include <cstdint>
#include <cstring>
#include <span>
#include <stdexcept>
#include <type_traits>
#include <vector>

namespace pb {

class StateError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

class StateWriter {
public:
    template <typename T>
        requires std::is_trivially_copyable_v<T>
    void put(const T& value) {
        const auto offset = data_.size();
        data_.resize(offset + sizeof(T));
        std::memcpy(data_.data() + offset, &value, sizeof(T));
    }

    template <typename T, std::size_t N>
    void put(const std::array<T, N>& values) {
        for (const auto& v : values) put(v);
    }

    void putBytes(std::span<const std::uint8_t> bytes) {
        put(static_cast<std::uint32_t>(bytes.size()));
        const auto offset = data_.size();
        data_.resize(offset + bytes.size());
        if (!bytes.empty()) std::memcpy(data_.data() + offset, bytes.data(), bytes.size());
    }

    [[nodiscard]] const std::vector<std::uint8_t>& data() const { return data_; }
    std::vector<std::uint8_t> take() { return std::move(data_); }

private:
    std::vector<std::uint8_t> data_;
};

class StateReader {
public:
    explicit StateReader(std::span<const std::uint8_t> data) : data_(data) {}

    template <typename T>
        requires std::is_trivially_copyable_v<T>
    void get(T& value) {
        need(sizeof(T));
        std::memcpy(&value, data_.data() + pos_, sizeof(T));
        pos_ += sizeof(T);
    }

    template <typename T, std::size_t N>
    void get(std::array<T, N>& values) {
        for (auto& v : values) get(v);
    }

    void getBytes(std::vector<std::uint8_t>& out, std::size_t expected) {
        std::uint32_t size = 0;
        get(size);
        if (size != expected) throw StateError("state size mismatch");
        need(size);
        out.assign(data_.begin() + static_cast<std::ptrdiff_t>(pos_), data_.begin() + static_cast<std::ptrdiff_t>(pos_ + size));
        pos_ += size;
    }

    [[nodiscard]] bool done() const { return pos_ == data_.size(); }

private:
    void need(std::size_t n) const {
        if (pos_ + n > data_.size()) throw StateError("state data is truncated");
    }

    std::span<const std::uint8_t> data_;
    std::size_t pos_ = 0;
};

}  // namespace pb

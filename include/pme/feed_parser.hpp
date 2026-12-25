#pragma once
// Reads the two Gemini message types we record. This is not a general JSON
// parser: it only finds known keys, and rejects a message it can't read.
#include <charconv>
#include <cmath>
#include <optional>
#include <string_view>
#include <vector>

#include "pme/types.hpp"

namespace pme {

struct DepthUpdate {
    std::uint64_t first = 0, last = 0;
    std::vector<Level> bids, asks;
};

namespace detail {

template <class T>
std::optional<T> number(std::string_view s) {
    T v{};
    auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
    if (ec != std::errc{} || end == s.data()) return std::nullopt;
    return v;
}

// Text right after `"key":`, with an opening quote removed.
inline std::optional<std::string_view> after(std::string_view msg, std::string_view key) {
    std::size_t at = 0;
    while ((at = msg.find(key, at)) != std::string_view::npos) {
        const std::size_t end = at + key.size();
        if (at > 0 && msg[at - 1] == '"' && msg.substr(end, 2) == "\":") {
            std::string_view rest = msg.substr(end + 2);
            if (!rest.empty() && rest.front() == '"') rest.remove_prefix(1);
            return rest;
        }
        at = end;
    }
    return std::nullopt;
}

template <class T>
std::optional<T> field(std::string_view msg, std::string_view key) {
    auto rest = after(msg, key);
    return rest ? number<T>(*rest) : std::nullopt;
}

// Parses [["0.99","5.00"],...]. Quantities are stored in hundredths.
inline bool levels(std::string_view msg, std::string_view key, std::vector<Level>& out) {
    out.clear();
    auto rest = after(msg, key);
    if (!rest || rest->empty() || rest->front() != '[') return false;
    std::string_view s = rest->substr(1);
    while (!s.empty() && s.front() != ']') {
        if (s.front() == ',') s.remove_prefix(1);
        if (s.substr(0, 2) != "[\"") return false;
        s.remove_prefix(2);
        const auto mid = s.find("\",\"");
        const auto end = s.find("\"]");
        if (mid == s.npos || end == s.npos || mid > end) return false;
        const auto price = number<double>(s.substr(0, mid));
        const auto qty = number<double>(s.substr(mid + 3, end - mid - 3));
        if (!price || !qty) return false;
        out.push_back({static_cast<Price>(std::lround(*price * kMaxPrice)), std::llround(*qty * 100)});
        s.remove_prefix(end + 2);
    }
    return !s.empty();
}

}  // namespace detail

inline bool parse_depth(std::string_view msg, DepthUpdate& out) {
    if (msg.find("\"depthUpdate\"") == msg.npos) return false;
    const auto first = detail::field<std::uint64_t>(msg, "U");
    const auto last = detail::field<std::uint64_t>(msg, "u");
    if (!first || !last) return false;
    out.first = *first;
    out.last = *last;
    return detail::levels(msg, "b", out.bids) && detail::levels(msg, "a", out.asks);
}

}  // namespace pme

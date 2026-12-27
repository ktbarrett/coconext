#ifndef COCONEXT_DETAIL_STRING_LITERAL_HPP
#define COCONEXT_DETAIL_STRING_LITERAL_HPP

#include <algorithm>
#include <cstddef>
#include <string_view>

namespace coconext::types {

namespace detail {

constexpr size_t count_non_underscore(std::string_view s) {
    return s.size() - static_cast<size_t>(std::ranges::count(s, '_'));
}

}  // namespace detail

template <size_t N>
struct StringLiteral {
    static_assert(N >= 1, "StringLiteral requires at least the NUL terminator");
    char data[N]{};
    static constexpr size_t size = N - 1;
    constexpr StringLiteral(char const (&str)[N]) { std::copy_n(str, N, data); }
};

}  // namespace coconext::types

#endif  // COCONEXT_DETAIL_STRING_LITERAL_HPP

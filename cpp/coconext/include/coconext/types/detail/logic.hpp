#ifndef COCONEXT_DETAIL_LOGIC_HPP
#define COCONEXT_DETAIL_LOGIC_HPP

#include <concepts>
#include <cstdint>
#include <format>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include <coconext/types/detail/array_fwd.hpp>
#include <coconext/types/detail/concepts.hpp>
#include <coconext/types/range.hpp>

namespace coconext::types {

enum class ResolveMethod {
    ERROR,
    WEAK,
    ZEROS,
    ONES,
    RANDOM,
};

class Bit;

class Logic {
  public:
    enum class value_type : uint8_t {
        _0,
        _1,
        X,
        Z,
        U,
        W,
        L,
        H,
        DC,
    };
    using enum value_type;

    constexpr Logic() noexcept = default;
    constexpr Logic(value_type value) noexcept : value_(value) {}

    template <Character C>
    constexpr explicit Logic(C c) {
        int const value = parse(static_cast<char32_t>(c));
        if (value < 0) {
            throw std::invalid_argument(
                std::string("Invalid logic literal: '") + static_cast<char>(c) + "'"
            );
        }
        value_ = static_cast<value_type>(value);
    }
    constexpr explicit Logic(std::string_view s)
        : Logic(
              (s.size() == 1) ? s[0] : throw std::invalid_argument("Invalid logic value")
          ) {}
    constexpr explicit Logic(char const* s) : Logic(std::string_view(s)) {}
    template <NativeInteger I>
    constexpr explicit Logic(I v) {
        if (v == 0) {
            value_ = _0;
        } else if (v == 1) {
            value_ = _1;
        } else {
            throw std::invalid_argument("Invalid logic value");
        }
    }
    constexpr explicit Logic(bool v) noexcept : value_(v ? _1 : _0) {}

    constexpr value_type value() const noexcept { return value_; }

    // Egress conversion operators.
    template <NativeInteger T>
    constexpr explicit operator T() const {
        if (value_ == _0 || value_ == L) {
            return T(0);
        } else if (value_ == _1 || value_ == H) {
            return T(1);
        } else {
            throw std::invalid_argument(
                "Cannot convert Logic with non-binary value to integer"
            );
        }
    }
    template <Character C>
    constexpr explicit operator C() const noexcept {
        return static_cast<C>(chars[static_cast<size_t>(value_)]);
    }

    explicit constexpr operator bool() const {
        switch (value_) {
        case _0:
        case L:
            return false;
        case _1:
        case H:
            return true;
        default:
            throw std::out_of_range("Cannot convert Logic with non-0/1 value to bool");
        }
    }

    std::optional<Bit> resolve(ResolveMethod method) const noexcept;
    std::optional<Bit> resolve() const noexcept;

    constexpr Logic& inplace_not() & noexcept;
    constexpr Logic&& inplace_not() && noexcept;

  private:
    // Returns -1 for an invalid character. Compilers make a lookup table from this switch
    // only if each case is a constant return.
    static constexpr int parse(char32_t c) noexcept {
        switch (c) {
        case '0':
            return int(_0);
        case '1':
            return int(_1);
        case 'X':
        case 'x':
            return int(X);
        case 'Z':
        case 'z':
            return int(Z);
        case 'U':
        case 'u':
            return int(U);
        case 'W':
        case 'w':
            return int(W);
        case 'L':
        case 'l':
            return int(L);
        case 'H':
        case 'h':
            return int(H);
        case '-':
            return int(DC);
        default:
            return -1;
        }
    }

    static constexpr char chars[] = {'0', '1', 'X', 'Z', 'U', 'W', 'L', 'H', '-'};

    value_type value_ = _0;
};

class Bit {
  public:
    enum class value_type : uint8_t {
        _0,
        _1,
    };
    using enum value_type;

    constexpr Bit() noexcept = default;
    constexpr Bit(value_type value) noexcept : value_(value) {}

    template <Character C>
    constexpr explicit Bit(C c) {
        if (c == '0') {
            value_ = _0;
        } else if (c == '1') {
            value_ = _1;
        } else {
            throw std::invalid_argument(
                std::string("Invalid bit value: '") + static_cast<char>(c) + "'"
            );
        }
    }
    constexpr explicit Bit(std::string_view s)
        : Bit((s.size() == 1) ? s[0] : throw std::invalid_argument("Invalid bit value")) {}
    constexpr explicit Bit(char const* s) : Bit(std::string_view(s)) {}
    template <NativeInteger I>
    constexpr explicit Bit(I v) {
        if (v == 0) {
            value_ = _0;
        } else if (v == 1) {
            value_ = _1;
        } else {
            throw std::invalid_argument("Invalid bit value");
        }
    }
    constexpr explicit Bit(bool v) noexcept : value_(v ? _1 : _0) {}
    constexpr explicit Bit(Logic const& v) {
        if (v.value() == Logic::_0 || v.value() == Logic::L) {
            value_ = _0;
        } else if (v.value() == Logic::_1 || v.value() == Logic::H) {
            value_ = _1;
        } else {
            throw std::invalid_argument("Invalid bit value");
        }
    }

    constexpr value_type value() const noexcept { return value_; }

    constexpr std::optional<Bit> resolve(ResolveMethod) const noexcept { return *this; }
    constexpr std::optional<Bit> resolve() const noexcept { return *this; }

    template <NativeInteger T>
    constexpr explicit operator T() const noexcept {
        return value_ == _0 ? T(0) : T(1);
    }
    template <Character C>
    constexpr explicit operator C() const noexcept {
        return value_ == _0 ? C('0') : C('1');
    }

    constexpr explicit operator Logic() const noexcept {
        return value_ == _0 ? Logic::_0 : Logic::_1;
    }

    explicit constexpr operator bool() const noexcept { return value_ != _0; }

    constexpr Bit& inplace_not() & noexcept;
    constexpr Bit&& inplace_not() && noexcept;

  private:
    value_type value_ = _0;
};

inline std::optional<Bit> Logic::resolve() const noexcept {
    return resolve(ResolveMethod::WEAK);
}

constexpr bool operator==(Logic const& lhs, Logic const& rhs) noexcept {
    return lhs.value() == rhs.value();
}

constexpr bool operator==(Bit const& lhs, Bit const& rhs) noexcept {
    return lhs.value() == rhs.value();
}

// Prevent cross-type equality.
bool operator==(Logic const&, Bit const&) = delete;
bool operator==(Bit const&, Logic const&) = delete;

namespace detail {

struct LogicTables {
    using enum Logic::value_type;

    static constexpr char const* strings[] = {"0", "1", "X", "Z", "U", "W", "L", "H", "-"};

    static constexpr Logic or_table[9][9] = {
        // clang-format off
        // ------------------------------------------
        // ---|   0   1   X   Z   U   W   L   H   -
        // ------------------------------------------
        /* 0 */ {_0, _1,  X,  X,  U,  X, _0, _1,  X},
        /* 1 */ {_1, _1, _1, _1, _1, _1, _1, _1, _1},
        /* X */ { X, _1,  X,  X,  U,  X,  X, _1,  X},
        /* Z */ { X, _1,  X,  X,  U,  X,  X, _1,  X},
        /* U */ { U, _1,  U,  U,  U,  U,  U, _1,  U},
        /* W */ { X, _1,  X,  X,  U,  X,  X, _1,  X},
        /* L */ {_0, _1,  X,  X,  U,  X, _0, _1,  X},
        /* H */ {_1, _1, _1, _1, _1, _1, _1, _1, _1},
        /* - */ { X, _1,  X,  X,  U,  X,  X, _1,  X},
        // clang-format on
    };

    static constexpr Logic and_table[9][9] = {
        // clang-format off
        // ------------------------------------------
        // ---|   0   1   X   Z   U   W   L   H   -
        // ------------------------------------------
        /* 0 */ {_0, _0, _0, _0, _0, _0, _0, _0, _0},
        /* 1 */ {_0, _1,  X,  X,  U,  X, _0, _1,  X},
        /* X */ {_0,  X,  X,  X,  U,  X, _0,  X,  X},
        /* Z */ {_0,  X,  X,  X,  U,  X, _0,  X,  X},
        /* U */ {_0,  U,  U,  U,  U,  U, _0,  U,  U},
        /* W */ {_0,  X,  X,  X,  U,  X, _0,  X,  X},
        /* L */ {_0, _0, _0, _0, _0, _0, _0, _0, _0},
        /* H */ {_0, _1,  X,  X,  U,  X, _0, _1,  X},
        /* - */ {_0,  X,  X,  X,  U,  X, _0,  X,  X},
        // clang-format on
    };

    static constexpr Logic xor_table[9][9] = {
        // clang-format off
        // ------------------------------------------
        // ---|   0   1   X   Z   U   W   L   H   -
        // ------------------------------------------
        /* 0 */ {_0, _1,  X,  X,  U,  X, _0, _1,  X},
        /* 1 */ {_1, _0,  X,  X,  U,  X, _1, _0,  X},
        /* X */ { X,  X,  X,  X,  U,  X,  X,  X,  X},
        /* Z */ { X,  X,  X,  X,  U,  X,  X,  X,  X},
        /* U */ { U,  U,  U,  U,  U,  U,  U,  U,  U},
        /* W */ { X,  X,  X,  X,  U,  X,  X,  X,  X},
        /* L */ {_0, _1,  X,  X,  U,  X, _0, _1,  X},
        /* H */ {_1, _0,  X,  X,  U,  X, _1, _0,  X},
        /* - */ { X,  X,  X,  X,  U,  X,  X,  X,  X},
        // clang-format on
    };

    static constexpr Logic not_table[9] = {
        // clang-format off
        /*
         0   1   X   Z   U   W   L   H   - */
        _1, _0,  X,  X,  U,  X, _1, _0,  X,
        // clang-format on
    };
};

}  // namespace detail

constexpr std::string_view to_string(Logic const& value) noexcept {
    return detail::LogicTables::strings[static_cast<size_t>(value.value())];
}

constexpr std::string_view to_string(Bit const& value) noexcept {
    return value.value() == Bit::_0 ? "0" : "1";
}

constexpr Logic operator|(Logic const& lhs, Logic const& rhs) noexcept {
    return detail::LogicTables::or_table[static_cast<size_t>(lhs.value())]
                                        [static_cast<size_t>(rhs.value())];
}

constexpr Bit operator|(Bit const& lhs, Bit const& rhs) noexcept {
    return Bit::value_type(int(lhs.value()) | int(rhs.value()));
}

constexpr Logic operator&(Logic const& lhs, Logic const& rhs) noexcept {
    return detail::LogicTables::and_table[static_cast<size_t>(lhs.value())]
                                         [static_cast<size_t>(rhs.value())];
}

constexpr Bit operator&(Bit const& lhs, Bit const& rhs) noexcept {
    return Bit::value_type(int(lhs.value()) & int(rhs.value()));
}

constexpr Logic operator^(Logic const& lhs, Logic const& rhs) noexcept {
    return detail::LogicTables::xor_table[static_cast<size_t>(lhs.value())]
                                         [static_cast<size_t>(rhs.value())];
}

constexpr Bit operator^(Bit const& lhs, Bit const& rhs) noexcept {
    return Bit::value_type(int(lhs.value()) ^ int(rhs.value()));
}

constexpr Logic operator~(Logic const& value) noexcept {
    return detail::LogicTables::not_table[static_cast<size_t>(value.value())];
}

constexpr Bit operator~(Bit const& value) noexcept {
    return value.value() == Bit::_0 ? Bit::_1 : Bit::_0;
}

constexpr Logic& operator&=(Logic& lhs, Logic const& rhs) noexcept {
    return lhs = lhs & rhs;
}
constexpr Logic& operator|=(Logic& lhs, Logic const& rhs) noexcept {
    return lhs = lhs | rhs;
}
constexpr Logic& operator^=(Logic& lhs, Logic const& rhs) noexcept {
    return lhs = lhs ^ rhs;
}
constexpr Bit& operator&=(Bit& lhs, Bit const& rhs) noexcept { return lhs = lhs & rhs; }
constexpr Bit& operator|=(Bit& lhs, Bit const& rhs) noexcept { return lhs = lhs | rhs; }
constexpr Bit& operator^=(Bit& lhs, Bit const& rhs) noexcept { return lhs = lhs ^ rhs; }

constexpr Logic operator&(Logic const& lhs, Bit const& rhs) noexcept {
    return lhs & Logic(rhs);
}
constexpr Logic operator|(Logic const& lhs, Bit const& rhs) noexcept {
    return lhs | Logic(rhs);
}
constexpr Logic operator^(Logic const& lhs, Bit const& rhs) noexcept {
    return lhs ^ Logic(rhs);
}
constexpr Logic operator&(Bit const& lhs, Logic const& rhs) noexcept {
    return Logic(lhs) & rhs;
}
constexpr Logic operator|(Bit const& lhs, Logic const& rhs) noexcept {
    return Logic(lhs) | rhs;
}
constexpr Logic operator^(Bit const& lhs, Logic const& rhs) noexcept {
    return Logic(lhs) ^ rhs;
}
constexpr Logic& operator&=(Logic& lhs, Bit const& rhs) noexcept { return lhs = lhs & rhs; }
constexpr Logic& operator|=(Logic& lhs, Bit const& rhs) noexcept { return lhs = lhs | rhs; }
constexpr Logic& operator^=(Logic& lhs, Bit const& rhs) noexcept { return lhs = lhs ^ rhs; }

constexpr Logic& Logic::inplace_not() & noexcept { return *this = ~*this; }
constexpr Logic&& Logic::inplace_not() && noexcept {
    inplace_not();
    return std::move(*this);
}
constexpr Bit& Bit::inplace_not() & noexcept { return *this = ~*this; }
constexpr Bit&& Bit::inplace_not() && noexcept {
    inplace_not();
    return std::move(*this);
}

template <typename T>
struct is_logic : std::false_type {};

template <>
struct is_logic<Logic> : std::true_type {};

template <>
struct is_logic<Bit> : std::true_type {};

template <typename T>
concept LogicType = is_logic<std::remove_cv_t<T>>::value;

template <typename ArrayT>
    requires LogicType<std::ranges::range_value_t<ArrayT>>
class ArraySlice<ArrayT>;
template <typename ArrayT, Range R>
    requires LogicType<std::ranges::range_value_t<ArrayT>>
class StaticArraySlice<ArrayT, R>;

namespace detail {

// Selected only when the header that defines the real specialization is not included.
template <typename T, Range R>
    requires std::same_as<T, Bit> || std::same_as<T, Logic>
class Array<T, R> {
    static_assert(
        !std::same_as<T, Bit>,
        "Array<Bit, ...> needs #include <coconext/types/bit_array.hpp>"
    );
    static_assert(
        !std::same_as<T, Logic>,
        "Array<Logic, ...> needs #include <coconext/types/logic_array.hpp>"
    );
};

}  // namespace detail

template <typename T>
    requires std::same_as<T, Bit> || std::same_as<T, Logic>
class Vector<T> {
    static_assert(
        !std::same_as<T, Bit>, "Vector<Bit> needs #include <coconext/types/bit_vector.hpp>"
    );
    static_assert(
        !std::same_as<T, Logic>,
        "Vector<Logic> needs #include <coconext/types/logic_vector.hpp>"
    );
};

}  // namespace coconext::types

namespace coconext::types::literals {
consteval coconext::types::Logic operator""_l(char c) { return coconext::types::Logic(c); }
consteval coconext::types::Bit operator""_b(char c) { return coconext::types::Bit(c); }
}  // namespace coconext::types::literals

template <>
struct std::hash<coconext::types::Logic> {
    size_t operator()(coconext::types::Logic const& logic) const noexcept {
        return std::hash<coconext::types::Logic::value_type>()(logic.value());
    }
};

template <>
struct std::hash<coconext::types::Bit> {
    size_t operator()(coconext::types::Bit const& bit) const noexcept {
        return std::hash<coconext::types::Bit::value_type>()(bit.value());
    }
};

template <>
struct std::formatter<coconext::types::Logic> {
    constexpr auto parse(std::format_parse_context& ctx) {
        auto it = ctx.begin();
        if (it != ctx.end() && *it != '}') {
            throw std::format_error("Logic formatter takes no format spec");
        }
        return it;
    }

    auto format(coconext::types::Logic const& v, std::format_context& ctx) const {
        return std::format_to(ctx.out(), "Logic{{{}}}", coconext::types::to_string(v));
    }
};

template <>
struct std::formatter<coconext::types::Bit> {
    constexpr auto parse(std::format_parse_context& ctx) {
        auto it = ctx.begin();
        if (it != ctx.end() && *it != '}') {
            throw std::format_error("Bit formatter takes no format spec");
        }
        return it;
    }

    auto format(coconext::types::Bit v, std::format_context& ctx) const {
        return std::format_to(ctx.out(), "Bit{{{}}}", coconext::types::to_string(v));
    }
};

#endif  // COCONEXT_DETAIL_LOGIC_HPP

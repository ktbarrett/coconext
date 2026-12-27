#ifndef COCONEXT_DETAIL_LOGIC_ARRAY_OPS_HPP
#define COCONEXT_DETAIL_LOGIC_ARRAY_OPS_HPP

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <iterator>
#include <limits>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>

#include <coconext/types/detail/array_base.hpp>
#include <coconext/types/detail/bigint.hpp>
#include <coconext/types/detail/bit_array.hpp>
#include <coconext/types/detail/bit_vector.hpp>
#include <coconext/types/detail/concepts.hpp>
#include <coconext/types/detail/logic.hpp>
#include <coconext/types/detail/logic_array_base.hpp>
#include <coconext/types/direction.hpp>
#include <coconext/types/range.hpp>

namespace coconext::types {

template <typename ArrayT>
    requires LogicType<std::ranges::range_value_t<ArrayT>>
std::optional<Vector<Bit>> ArraySlice<ArrayT>::resolve(ResolveMethod method) const {
    std::optional<Vector<Bit>> result{std::in_place, this->range()};
    auto out = result->begin();
    for (std::ranges::range_value_t<ArrayT> v : *this) {
        auto r = v.resolve(method);
        if (!r) {
            return std::nullopt;
        }
        *out++ = *r;
    }
    return result;
}

template <typename ArrayT, Range R>
    requires LogicType<std::ranges::range_value_t<ArrayT>>
std::optional<detail::Array<Bit, R>> StaticArraySlice<ArrayT, R>::resolve(
    ResolveMethod method
) const {
    std::optional<detail::Array<Bit, R>> result{std::in_place};
    if constexpr (R.length() != 0) {
        auto out = result->begin();
        for (std::ranges::range_value_t<ArrayT> v : *this) {
            auto r = v.resolve(method);
            if (!r) {
                return std::nullopt;
            }
            *out++ = *r;
        }
    }
    return result;
}

// -- Bitwise array operations -----------------------------------------------

namespace detail {

[[noreturn]] inline void throw_length_mismatch(
    char const* operation, size_t lhs, size_t rhs
) {
    throw std::invalid_argument(
        std::string(operation) + " requires arrays of equal length, got "
        + std::to_string(lhs) + " and " + std::to_string(rhs)
    );
}

// For elements of only 0 and 1, the Logic operation gives the same result as the operation
// on the integer values. Returns false if an element is not 0 or 1; then the output is not
// complete.
template <typename LhsIt, typename RhsIt, typename OutIt, typename AssignOp>
constexpr bool binop_on_values(LhsIt lhs, RhsIt rhs, OutIt out, size_t n, AssignOp assign) {
    using Out = std::iter_value_t<OutIt>;
    unsigned seen = 0;
    for (size_t i = 0; i < n; ++i, ++lhs, ++rhs, ++out) {
        auto value = static_cast<unsigned>(std::iter_value_t<LhsIt>(*lhs).value());
        auto const other = static_cast<unsigned>(std::iter_value_t<RhsIt>(*rhs).value());
        seen |= value | other;
        assign(value, other);
        *out = Out(static_cast<typename Out::value_type>(value));
    }
    return seen <= 1;
}

template <RangedSequence LHS, RangedSequence RHS, typename Op, typename AssignOp>
    requires LogicType<std::ranges::range_value_t<LHS>>
          && LogicType<std::ranges::range_value_t<RHS>>
auto logic_binop(LHS const& lhs, RHS const& rhs, Op op, AssignOp assign) {
    using result_elem = decltype(op(
        std::declval<std::ranges::range_value_t<LHS>>(),
        std::declval<std::ranges::range_value_t<RHS>>()
    ));
    // When both sides have compile-time-known ranges, fold the length check
    // into a static_assert and return a stack-allocated static Array. A
    // runtime range on either side forces a heap-allocated Vector. The result
    // Range is always normalized to {N-1 DOWNTO 0} (HDL convention).
    if constexpr (StaticRangedSequence<LHS> && StaticRangedSequence<RHS>) {
        constexpr auto LR = std::remove_cvref_t<LHS>::static_range;
        constexpr auto RR = std::remove_cvref_t<RHS>::static_range;
        static_assert(
            LR.length() == RR.length(), "Bitwise operation requires arrays of equal length"
        );
        if constexpr (HasStorage<LHS> && HasStorage<RHS>) {
            auto bits = storage(lhs);
            assign(bits, storage(rhs));
            return BitArray<LR.length()>(bits);
        } else {
            Array<
                result_elem,
                Range{
                    static_cast<Range::value_type>(LR.length()) - 1, Direction::DOWNTO, 0
                }>
                result{};
            std::transform(
                std::ranges::begin(lhs),
                std::ranges::end(lhs),
                std::ranges::begin(rhs),
                result.begin(),
                op
            );
            return result;
        }
    } else {
        if (lhs.range().length() != rhs.range().length()) {
            throw_length_mismatch(
                "Bitwise operation", lhs.range().length(), rhs.range().length()
            );
        }
        // The operations are symmetric, so the copy is of an operand with dynamic storage.
        if constexpr (HasDynamicStorage<LHS> && HasStorage<RHS>) {
            auto bits = storage(lhs);
            assign(bits, storage(rhs));
            return BitVector(std::move(bits));
        } else if constexpr (HasStorage<LHS> && HasDynamicStorage<RHS>) {
            auto bits = storage(rhs);
            assign(bits, storage(lhs));
            return BitVector(std::move(bits));
        } else {
            auto const n = static_cast<Range::value_type>(lhs.range().length());
            Vector<result_elem> result(Range{n - 1, Direction::DOWNTO, 0});
            if (!binop_on_values(
                    std::ranges::begin(lhs),
                    std::ranges::begin(rhs),
                    result.begin(),
                    lhs.range().length(),
                    assign
                ))
            {
                std::transform(
                    std::ranges::begin(lhs),
                    std::ranges::end(lhs),
                    std::ranges::begin(rhs),
                    result.begin(),
                    op
                );
            }
            return result;
        }
    }
}

// Scalar broadcast: per-element op(elem, scalar). Same static/dynamic dispatch
// shape as logic_binop, but no length-check branch (a scalar fits any array).
// Result Range is normalized to {N-1 DOWNTO 0}, matching logic_binop.
template <RangedSequence Arr, LogicType Scalar, typename Op>
    requires LogicType<std::ranges::range_value_t<Arr>>
auto logic_binop_scalar(Arr const& arr, Scalar const& s, Op op) {
    using result_elem = decltype(op(
        std::declval<std::ranges::range_value_t<Arr>>(), std::declval<Scalar>()
    ));
    if constexpr (StaticRangedSequence<Arr>) {
        constexpr auto AR = std::remove_cvref_t<Arr>::static_range;
        Array<
            result_elem,
            Range{static_cast<Range::value_type>(AR.length()) - 1, Direction::DOWNTO, 0}>
            result{};
        std::transform(
            std::ranges::begin(arr),
            std::ranges::end(arr),
            result.begin(),
            [&s, &op](auto const& v) { return op(v, s); }
        );
        return result;
    } else {
        auto const n = static_cast<Range::value_type>(arr.range().length());
        Vector<result_elem> result(Range{n - 1, Direction::DOWNTO, 0});
        std::transform(
            std::ranges::begin(arr),
            std::ranges::end(arr),
            result.begin(),
            [&s, &op](auto const& v) { return op(v, s); }
        );
        return result;
    }
}

}  // namespace detail

template <RangedSequence LHS, RangedSequence RHS>
    requires LogicArrayType<LHS> && LogicArrayType<RHS>
auto operator&(LHS const& lhs, RHS const& rhs) {
    return detail::logic_binop(
        lhs,
        rhs,
        [](auto const& a, auto const& b) { return a & b; },
        [](auto& a, auto const& b) { a &= b; }
    );
}

template <RangedSequence LHS, RangedSequence RHS>
    requires LogicArrayType<LHS> && LogicArrayType<RHS>
auto operator|(LHS const& lhs, RHS const& rhs) {
    return detail::logic_binop(
        lhs,
        rhs,
        [](auto const& a, auto const& b) { return a | b; },
        [](auto& a, auto const& b) { a |= b; }
    );
}

template <RangedSequence LHS, RangedSequence RHS>
    requires LogicArrayType<LHS> && LogicArrayType<RHS>
auto operator^(LHS const& lhs, RHS const& rhs) {
    return detail::logic_binop(
        lhs,
        rhs,
        [](auto const& a, auto const& b) { return a ^ b; },
        [](auto& a, auto const& b) { a ^= b; }
    );
}

// Scalar-on-left broadcasts a single Bit/Logic across an array.
template <LogicType Scalar, RangedSequence Arr>
    requires LogicArrayType<Arr>
auto operator&(Scalar const& s, Arr const& arr) {
    return detail::logic_binop_scalar(arr, s, [](auto const& v, auto const& sc) {
        return sc & v;
    });
}

template <LogicType Scalar, RangedSequence Arr>
    requires LogicArrayType<Arr>
auto operator|(Scalar const& s, Arr const& arr) {
    return detail::logic_binop_scalar(arr, s, [](auto const& v, auto const& sc) {
        return sc | v;
    });
}

template <LogicType Scalar, RangedSequence Arr>
    requires LogicArrayType<Arr>
auto operator^(Scalar const& s, Arr const& arr) {
    return detail::logic_binop_scalar(arr, s, [](auto const& v, auto const& sc) {
        return sc ^ v;
    });
}

// Scalar-on-right mirror.
template <RangedSequence Arr, LogicType Scalar>
    requires LogicArrayType<Arr>
auto operator&(Arr const& arr, Scalar const& s) {
    return detail::logic_binop_scalar(arr, s, [](auto const& v, auto const& sc) {
        return v & sc;
    });
}

template <RangedSequence Arr, LogicType Scalar>
    requires LogicArrayType<Arr>
auto operator|(Arr const& arr, Scalar const& s) {
    return detail::logic_binop_scalar(arr, s, [](auto const& v, auto const& sc) {
        return v | sc;
    });
}

template <RangedSequence Arr, LogicType Scalar>
    requires LogicArrayType<Arr>
auto operator^(Arr const& arr, Scalar const& s) {
    return detail::logic_binop_scalar(arr, s, [](auto const& v, auto const& sc) {
        return v ^ sc;
    });
}

// -- Compound bitwise assignment -------------------------------------------

namespace detail {

template <typename LHS, typename Scalar, typename Op>
constexpr void logic_inplace_scalar(LHS& lhs, Scalar const& s, Op op) {
    for (auto&& v : lhs) {
        v = op(v, s);
    }
}

template <typename LHS, typename RHS, typename Op, typename AssignOp>
constexpr void logic_inplace_array(LHS& lhs, RHS const& rhs, Op op, AssignOp assign) {
    // When both sides have compile-time-known ranges, fold the length check
    // into a static_assert -- mismatch becomes a compile error instead of a
    // runtime throw, and the runtime branch drops out of generated code.
    if constexpr (StaticRangedSequence<LHS> && StaticRangedSequence<RHS>) {
        static_assert(
            std::remove_cvref_t<LHS>::static_range.length()
                == std::remove_cvref_t<RHS>::static_range.length(),
            "Bitwise compound assignment requires arrays of equal length"
        );
    } else if (lhs.range().length() != rhs.range().length()) {
        throw_length_mismatch(
            "Bitwise compound assignment", lhs.range().length(), rhs.range().length()
        );
    }
    if constexpr (HasStorage<LHS> && HasStorage<RHS>) {
        assign(storage(lhs), storage(rhs));
    } else {
        auto it = std::ranges::begin(rhs);
        for (auto&& v : lhs) {
            v = op(v, *it++);
        }
    }
}

}  // namespace detail

template <typename LHS, LogicType Scalar>
    requires LogicArrayType<std::remove_cvref_t<LHS>>
          && std::ranges::output_range<LHS, std::ranges::range_value_t<LHS>>
constexpr decltype(auto) operator&=(LHS&& lhs, Scalar const& rhs) {
    detail::logic_inplace_scalar(lhs, rhs, [](auto const& a, auto const& b) {
        return a & b;
    });
    return std::forward<LHS>(lhs);
}

template <typename LHS, RangedSequence RHS>
    requires LogicArrayType<std::remove_cvref_t<LHS>> && LogicArrayType<RHS>
          && std::ranges::output_range<LHS, std::ranges::range_value_t<LHS>>
constexpr decltype(auto) operator&=(LHS&& lhs, RHS const& rhs) {
    detail::logic_inplace_array(
        lhs,
        rhs,
        [](auto const& a, auto const& b) { return a & b; },
        [](auto& a, auto const& b) { a &= b; }
    );
    return std::forward<LHS>(lhs);
}

template <typename LHS, LogicType Scalar>
    requires LogicArrayType<std::remove_cvref_t<LHS>>
          && std::ranges::output_range<LHS, std::ranges::range_value_t<LHS>>
constexpr decltype(auto) operator|=(LHS&& lhs, Scalar const& rhs) {
    detail::logic_inplace_scalar(lhs, rhs, [](auto const& a, auto const& b) {
        return a | b;
    });
    return std::forward<LHS>(lhs);
}

template <typename LHS, RangedSequence RHS>
    requires LogicArrayType<std::remove_cvref_t<LHS>> && LogicArrayType<RHS>
          && std::ranges::output_range<LHS, std::ranges::range_value_t<LHS>>
constexpr decltype(auto) operator|=(LHS&& lhs, RHS const& rhs) {
    detail::logic_inplace_array(
        lhs,
        rhs,
        [](auto const& a, auto const& b) { return a | b; },
        [](auto& a, auto const& b) { a |= b; }
    );
    return std::forward<LHS>(lhs);
}

template <typename LHS, LogicType Scalar>
    requires LogicArrayType<std::remove_cvref_t<LHS>>
          && std::ranges::output_range<LHS, std::ranges::range_value_t<LHS>>
constexpr decltype(auto) operator^=(LHS&& lhs, Scalar const& rhs) {
    detail::logic_inplace_scalar(lhs, rhs, [](auto const& a, auto const& b) {
        return a ^ b;
    });
    return std::forward<LHS>(lhs);
}

template <typename LHS, RangedSequence RHS>
    requires LogicArrayType<std::remove_cvref_t<LHS>> && LogicArrayType<RHS>
          && std::ranges::output_range<LHS, std::ranges::range_value_t<LHS>>
constexpr decltype(auto) operator^=(LHS&& lhs, RHS const& rhs) {
    detail::logic_inplace_array(
        lhs,
        rhs,
        [](auto const& a, auto const& b) { return a ^ b; },
        [](auto& a, auto const& b) { a ^= b; }
    );
    return std::forward<LHS>(lhs);
}

// -- Concatenation ---------------------------------------------------------

namespace detail {

template <typename T>
concept ConcatOperand = LogicType<std::remove_cvref_t<T>> || LogicArrayType<T>;

template <typename T>
struct concat_elem_type {
    using type = std::remove_cvref_t<T>;
};

template <typename T>
    requires LogicArrayType<T>
struct concat_elem_type<T> {
    using type = std::ranges::range_value_t<std::remove_cvref_t<T>>;
};

template <typename T>
using concat_elem_t = typename concat_elem_type<T>::type;

template <typename T>
constexpr size_t concat_static_size() {
    if constexpr (LogicType<std::remove_cvref_t<T>>) {
        return 1;
    } else {
        return std::remove_cvref_t<T>::static_range.length();
    }
}

template <typename T>
constexpr size_t concat_runtime_size(T const& t) {
    if constexpr (LogicType<std::remove_cvref_t<T>>) {
        return 1;
    } else {
        return t.range().length();
    }
}

template <typename Elem, typename OutIt, typename T>
constexpr void concat_copy_one(OutIt& out, T const& t) {
    if constexpr (LogicType<std::remove_cvref_t<T>>) {
        *out++ = static_cast<Elem>(t);
    } else {
        for (auto const& v : t) {
            *out++ = static_cast<Elem>(v);
        }
    }
}

}  // namespace detail

template <typename... Args>
    requires(sizeof...(Args) >= 1) && (... && detail::ConcatOperand<Args>)
auto concat(Args const&... args) {
    using result_elem = std::
        conditional_t<(... && std::same_as<detail::concat_elem_t<Args>, Bit>), Bit, Logic>;
    constexpr bool all_static =
        (... && (LogicType<std::remove_cvref_t<Args>> || StaticRangedSequence<Args>));
    if constexpr (all_static) {
        constexpr size_t N = (0 + ... + detail::concat_static_size<Args>());
        static_assert(
            N <= static_cast<size_t>(std::numeric_limits<Range::value_type>::max()),
            "concat result length overflows Range::value_type"
        );
        Array<
            result_elem,
            Range{static_cast<Range::value_type>(N) - 1, Direction::DOWNTO, 0}>
            result{};
        auto out = result.begin();
        (detail::concat_copy_one<result_elem>(out, args), ...);
        return result;
    } else {
        size_t const total = (size_t{0} + ... + detail::concat_runtime_size(args));
        Vector<result_elem> result(total);
        auto out = result.begin();
        (detail::concat_copy_one<result_elem>(out, args), ...);
        return result;
    }
}

template <RangedSequence T>
    requires LogicArrayType<T>
auto operator~(T const& arr) {
    using elem_t = std::ranges::range_value_t<T>;
    if constexpr (detail::HasStaticStorage<T>) {
        return BitArray<T::static_range.length()>(~detail::storage(arr));
    } else if constexpr (detail::HasDynamicStorage<T>) {
        return BitVector(~detail::storage(arr));
    } else if constexpr (StaticRangedSequence<T>) {
        constexpr auto AR = std::remove_cvref_t<T>::static_range;
        Array<
            elem_t,
            Range{static_cast<Range::value_type>(AR.length()) - 1, Direction::DOWNTO, 0}>
            result{};
        std::transform(
            std::ranges::begin(arr),
            std::ranges::end(arr),
            result.begin(),
            [](auto const& v) { return ~v; }
        );
        return result;
    } else {
        auto const n = static_cast<Range::value_type>(arr.range().length());
        Vector<elem_t> result(Range{n - 1, Direction::DOWNTO, 0});
        // For elements of only 0 and 1, the inversion is an exclusive OR with 1.
        unsigned seen = 0;
        auto out = result.begin();
        for (elem_t const v : arr) {
            auto const value = static_cast<unsigned>(v.value());
            seen |= value;
            *out++ = elem_t(static_cast<typename elem_t::value_type>(value ^ 1U));
        }
        if (seen > 1) {
            std::transform(
                std::ranges::begin(arr),
                std::ranges::end(arr),
                result.begin(),
                [](auto const& v) { return ~v; }
            );
        }
        return result;
    }
}

// -- Conversion to/from string ------------------------------------------------

template <RangedSequence T>
    requires LogicType<std::ranges::range_value_t<T>>
std::string to_string(T const& arr) {
    if constexpr (detail::HasDynamicStorage<T>) {
        return detail::storage(arr).to_binary_string();
    }
    // Fast path for elements of only 0 and 1.
    std::string result(arr.range().length(), '\0');
    unsigned seen = 0;
    auto out = result.begin();
    for (std::ranges::range_value_t<T> const elem : arr) {
        auto const value = static_cast<unsigned>(elem.value());
        seen |= value;
        *out++ = static_cast<char>('0' + (value & 1U));
    }
    if (seen > 1) {
        std::ranges::transform(arr, result.begin(), [](auto const& elem) {
            return char(elem);
        });
    }
    return result;
}

namespace detail {

// ADL does not search the enclosing namespace for the types in detail.
using types::operator&;
using types::operator|;
using types::operator^;
using types::operator~;
using types::operator&=;
using types::operator|=;
using types::operator^=;

}  // namespace detail

}  // namespace coconext::types

#endif  // COCONEXT_DETAIL_LOGIC_ARRAY_OPS_HPP

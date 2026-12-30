#ifndef COCONEXT_DETAIL_DYN_FIXED_BASE_HPP
#define COCONEXT_DETAIL_DYN_FIXED_BASE_HPP

#include <algorithm>
#include <cassert>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>

#include <coconext/types/detail/common_math.hpp>
#include <coconext/types/detail/dyn_bigint.hpp>
#include <coconext/types/range.hpp>
#include <coconext/types/resize_mode.hpp>

namespace coconext::types::detail {

class DynUfixed;
class DynSfixed;

namespace dyn_fixed_detail {

inline void require_downto(Range range) {
    if (range.direction != Direction::DOWNTO) {
        throw std::invalid_argument(
            "Fixed-point numeric operation requires DOWNTO direction"
        );
    }
}

inline void require_numeric_range(Range range) {
    require_downto(range);
    if (range.length() == 0) {
        throw std::invalid_argument("Null-range fixed point has no numeric value");
    }
}

inline void validate_storage(Range range, size_t width) {
    if (range.length() != width) {
        throw std::invalid_argument("Fixed-point storage width does not match its range");
    }
}

inline Range::value_type checked_add(Range::value_type lhs, Range::value_type rhs) {
    assert(
        !(rhs > 0 && lhs > std::numeric_limits<Range::value_type>::max() - rhs)
        && !(rhs < 0 && lhs < std::numeric_limits<Range::value_type>::min() - rhs)
    );
    return lhs + rhs;
}

inline Range::value_type checked_sub(Range::value_type lhs, Range::value_type rhs) {
    assert(
        !(rhs < 0 && lhs > std::numeric_limits<Range::value_type>::max() + rhs)
        && !(rhs > 0 && lhs < std::numeric_limits<Range::value_type>::min() + rhs)
    );
    return lhs - rhs;
}

inline size_t checked_size_add(size_t lhs, size_t rhs) {
    assert(lhs <= std::numeric_limits<size_t>::max() - rhs);
    return lhs + rhs;
}

inline Range add_range(Range lhs, Range rhs) {
    require_downto(lhs);
    require_downto(rhs);
    return {
        checked_add(std::max(lhs.left, rhs.left), 1),
        Direction::DOWNTO,
        std::min(lhs.right, rhs.right)
    };
}

inline Range multiply_range(Range lhs, Range rhs) {
    require_downto(lhs);
    require_downto(rhs);
    return {
        checked_add(checked_add(lhs.left, rhs.left), 1),
        Direction::DOWNTO,
        checked_add(lhs.right, rhs.right)
    };
}

inline Range unsigned_quotient_range(Range lhs, Range rhs) {
    require_downto(lhs);
    require_downto(rhs);
    return {
        checked_sub(lhs.left, rhs.right),
        Direction::DOWNTO,
        checked_sub(checked_sub(lhs.right, rhs.left), 1)
    };
}

inline Range signed_quotient_range(Range lhs, Range rhs) {
    require_downto(lhs);
    require_downto(rhs);
    return {
        checked_add(checked_sub(lhs.left, rhs.right), 1),
        Direction::DOWNTO,
        checked_sub(lhs.right, rhs.left)
    };
}

// The ordering is checked before this helper is called. Unsigned subtraction
// then represents the full mathematical distance without signed overflow.
inline size_t index_distance(Range::value_type high, Range::value_type low) {
    if (high < low) {
        throw std::invalid_argument("Invalid fixed-point alignment");
    }
    return static_cast<size_t>(high) - static_cast<size_t>(low);
}

inline DynUInt wrapped_negate(DynUInt value) {
    return DynUInt::wrapping_negate(std::move(value));
}

inline DynUInt unsigned_magnitude(DynSInt const& value) {
    if (value.size() == 0) {
        return DynUInt(0);
    }
    auto raw = value.logical_bits();
    return value.is_negative() ? wrapped_negate(std::move(raw)) : std::move(raw);
}

inline DynUInt shift_left_widened(DynUInt const& value, size_t shift) {
    size_t const width = checked_size_add(value.size(), shift);
    return DynUInt(value, width) << shift;
}

inline DynSInt shift_left_widened(DynSInt const& value, size_t shift) {
    size_t const width = checked_size_add(value.size(), shift);
    return DynSInt(value, width) << shift;
}

// lhs += rhs * 2^(rhs_right - lhs_right) (or -=), rounded toward negative infinity and
// wrapped to the width of lhs.
template <char Op, bool LhsSigned, bool RhsSigned>
void add_aligned(
    DynInt<LhsSigned>& lhs,
    DynInt<RhsSigned> const& rhs,
    Range::value_type rhs_right,
    Range::value_type lhs_right
) {
    if (lhs.size() == 0 || rhs.size() == 0) {
        return;
    }
    auto apply = [&lhs](DynInt<RhsSigned> const& operand) {
        if constexpr (Op == '+') {
            lhs += operand;
        } else {
            lhs -= operand;
        }
    };
    if (rhs_right < lhs_right) {
        size_t const drop = index_distance(lhs_right, rhs_right);
        DynInt<RhsSigned> operand(rhs);
        operand >>= drop;
        apply(operand);
        if constexpr (Op == '-') {
            if (rhs.count_trailing_zeros() < std::min(drop, rhs.size())) {
                lhs -= DynUInt(1U, 1);
            }
        }
        return;
    }
    size_t const shift = index_distance(rhs_right, lhs_right);
    if (shift >= lhs.size()) {
        return;
    }
    if (shift == 0) {
        apply(rhs);
        return;
    }
    DynInt<RhsSigned> operand(rhs, std::min(lhs.size(), rhs.size() + shift));
    operand <<= shift;
    apply(operand);
}

struct aligned_magnitude {
    explicit aligned_magnitude(size_t width) : bits(width) {}
    explicit aligned_magnitude(DynUInt value) : bits(std::move(value)) {}

    DynUInt bits;
    bool overflow = false;
    bool discarded = false;
    bool half_bit = false;
    bool lower_bits = false;
};

inline aligned_magnitude align_magnitude(
    DynUInt const& source,
    Range::value_type source_right,
    Range::value_type target_right,
    size_t result_width
) {
    if (result_width == 0) {
        throw std::invalid_argument(
            "Fixed-point alignment requires a nonzero result width"
        );
    }

    size_t const source_width = source.size();
    size_t const source_length = source_width - source.count_leading_zeros();
    if (source_right >= target_right) {
        size_t const shift = index_distance(source_right, target_right);
        size_t const kept = shift < result_width ? result_width - shift : 0;
        DynUInt bits(source, result_width);
        bits <<= shift;
        aligned_magnitude result(std::move(bits));
        result.overflow = source_length > kept;
        return result;
    }

    size_t const drop = index_distance(target_right, source_right);
    aligned_magnitude result(source.extract(drop, result_width));
    result.overflow = source_length > drop && source_length - drop > result_width;
    result.half_bit = drop <= source_width && source.get_bit(drop - 1);
    result.lower_bits = source.count_trailing_zeros() < std::min(source_width, drop - 1);
    result.discarded = result.half_bit || result.lower_bits;
    return result;
}

inline void round_magnitude(aligned_magnitude& value, round_mode mode, bool negative) {
    bool round_up = false;
    switch (mode) {
    case round_mode::truncate:
        round_up = negative && value.discarded;
        break;
    case round_mode::round_to_zero:
        break;
    case round_mode::round_to_pos:
        round_up = !negative && value.discarded;
        break;
    case round_mode::round_ties_away:
        round_up = value.half_bit;
        break;
    case round_mode::round:
        round_up = value.half_bit
                && (value.lower_bits || (value.bits.size() != 0 && value.bits.get_bit(0)));
        break;
    }

    if (!round_up) {
        return;
    }
    if (value.bits.popcount() == value.bits.size()) {
        value.overflow = true;
    }
    value.bits = DynUInt(
        value.bits + DynUInt(std::uint64_t{1}, value.bits.size()), value.bits.size()
    );
}

inline DynUInt convert_unsigned_magnitude(
    DynUInt const& source, Range::value_type source_right, Range target
) {
    require_downto(target);
    if (target.length() == 0) {
        auto aligned = align_magnitude(source, source_right, target.right, 1);
        if (aligned.discarded || aligned.overflow || aligned.bits.popcount() != 0) {
            throw std::out_of_range(
                "value cannot be represented exactly in the destination type"
            );
        }
        return DynUInt(0);
    }
    size_t const extended_width = checked_size_add(target.length(), 1);
    auto aligned = align_magnitude(source, source_right, target.right, extended_width);
    bool const out_of_range = aligned.overflow || aligned.bits.get_bit(target.length());
    if (aligned.discarded || out_of_range) {
        throw std::out_of_range(
            "value cannot be represented exactly in the destination type"
        );
    }
    return DynUInt(aligned.bits, target.length());
}

inline DynSInt convert_signed_magnitude(
    DynUInt const& source, bool negative, Range::value_type source_right, Range target
) {
    require_downto(target);
    size_t const target_width = target.length();
    auto aligned = align_magnitude(
        source, source_right, target.right, checked_size_add(target_width, 1)
    );
    if (target_width == 0) {
        if (aligned.discarded || aligned.overflow || aligned.bits.popcount() != 0) {
            throw std::out_of_range(
                "value cannot be represented exactly in the destination type"
            );
        }
        return DynSInt(0);
    }
    DynUInt negative_limit(target_width + 1);
    negative_limit.set_bit(target_width - 1, true);
    bool const out_of_range =
        aligned.overflow
        || (negative ? negative_limit < aligned.bits : !(aligned.bits < negative_limit));
    if (aligned.discarded || out_of_range) {
        throw std::out_of_range(
            "value cannot be represented exactly in the destination type"
        );
    }
    auto magnitude = DynUInt(aligned.bits, target_width);
    return DynSInt(negative ? wrapped_negate(magnitude) : magnitude, target_width);
}

inline DynUInt resize_unsigned_magnitude(
    DynUInt const& source,
    Range::value_type source_right,
    Range target,
    overflow_mode overflow,
    round_mode rounding
) {
    require_downto(target);
    size_t const target_width = target.length();
    if (target_width == 0) {
        return DynUInt(0);
    }
    auto aligned = align_magnitude(
        source, source_right, target.right, checked_size_add(target_width, 1)
    );
    round_magnitude(aligned, rounding, false);
    bool const out_of_range = aligned.overflow || aligned.bits.get_bit(target_width);
    if (out_of_range && overflow == overflow_mode::saturate) {
        return ~DynUInt(target_width);
    }
    return DynUInt(aligned.bits, target_width);
}

inline DynSInt resize_signed_magnitude(
    DynUInt const& source,
    bool negative,
    Range::value_type source_right,
    Range target,
    overflow_mode overflow,
    round_mode rounding
) {
    require_downto(target);
    size_t const target_width = target.length();
    if (target_width == 0) {
        return DynSInt(0);
    }
    auto aligned = align_magnitude(
        source, source_right, target.right, checked_size_add(target_width, 1)
    );
    round_magnitude(aligned, rounding, negative);

    DynUInt negative_limit(target_width + 1);
    negative_limit.set_bit(target_width - 1, true);
    bool const out_of_range =
        aligned.overflow
        || (negative ? negative_limit < aligned.bits : !(aligned.bits < negative_limit));
    if (out_of_range && overflow == overflow_mode::saturate) {
        DynUInt sign_bit(target_width);
        sign_bit.set_bit(target_width - 1, true);
        return DynSInt(negative ? sign_bit : ~sign_bit, target_width);
    }

    auto magnitude = DynUInt(aligned.bits, target_width);
    return DynSInt(negative ? wrapped_negate(magnitude) : magnitude, target_width);
}

template <std::floating_point FloatType>
inline aligned_magnitude align_floating_magnitude(
    FloatType magnitude,
    Range::value_type target_right,
    size_t result_width,
    size_t guard_bits
) {
    constexpr size_t significand_width = std::numeric_limits<FloatType>::digits;
    int exponent = 0;
    FloatType const fraction = std::frexp(magnitude, &exponent);
    using Significand =
        std::conditional_t<(significand_width <= 64), std::uint64_t, wide_uint>;
    auto const significand =
        static_cast<Significand>(std::ldexp(fraction, static_cast<int>(significand_width)));
    Range::value_type const source_right =
        static_cast<Range::value_type>(exponent)
        - static_cast<Range::value_type>(significand_width);
    auto aligned = align_magnitude(
        DynUInt(significand, significand_width), source_right, target_right, result_width
    );
    auto const window = significand_guard_window(
        significand, significand_width, source_right, target_right, guard_bits
    );
    aligned.half_bit = window.half_bit;
    aligned.lower_bits = window.lower_bits;
    aligned.discarded = window.half_bit || window.lower_bits;
    return aligned;
}

inline std::pair<DynUInt, DynUInt> divide_fixed_magnitudes(
    DynUInt const& dividend,
    DynUInt const& divisor,
    size_t result_width,
    Range::value_type quotient_right,
    bool negative,
    round_mode rounding,
    size_t guard_bits
) {
    if (divisor.size() == 0 || divisor.popcount() == 0) {
        throw std::domain_error("Division by zero");
    }

    auto [integer_quotient, remainder] = dividend.divrem(divisor);
    size_t const bits_width = checked_size_add(result_width, 1);
    aligned_magnitude rounded(0);
    if (quotient_right > 0) {
        size_t const dropped = static_cast<size_t>(quotient_right);
        size_t const integer_guards = std::min(guard_bits, dropped);
        rounded.bits = DynUInt(integer_quotient >> dropped, bits_width);
        rounded.half_bit = guard_bits > 0 && dropped <= integer_quotient.size()
                        && integer_quotient.get_bit(dropped - 1);
        rounded.lower_bits =
            (integer_guards > 1
             && (integer_quotient >> (dropped - integer_guards)).count_trailing_zeros()
                    < std::min(integer_guards - 1, integer_quotient.size()))
            || (guard_bits > integer_guards
                && scaled_remainder_reaches(
                    remainder, divisor, divisor.size(), guard_bits - integer_guards
                ));
    } else {
        size_t const fraction_bits = index_distance(0, quotient_right);
        DynUInt scaled(remainder, checked_size_add(divisor.size(), fraction_bits));
        scaled <<= fraction_bits;
        auto [fraction, fraction_remainder] = scaled.divrem(divisor);
        rounded.bits = DynUInt(integer_quotient, bits_width);
        rounded.bits <<= fraction_bits;
        rounded.bits |= DynUInt(fraction, bits_width);
        if (guard_bits > 0) {
            DynUInt const extended_divisor(divisor, divisor.size() + 1);
            DynUInt doubled(fraction_remainder, divisor.size() + 1);
            doubled <<= 1;
            rounded.half_bit = !(doubled < extended_divisor);
            if (rounded.half_bit) {
                doubled = DynUInt(doubled - extended_divisor, doubled.size());
            }
            rounded.lower_bits = guard_bits > 1
                              && scaled_remainder_reaches(
                                     DynUInt(doubled, divisor.size()),
                                     divisor,
                                     divisor.size(),
                                     guard_bits - 1
                              );
        }
    }
    rounded.discarded = rounded.half_bit || rounded.lower_bits;
    round_magnitude(rounded, rounding, negative);
    return {DynUInt(rounded.bits, result_width), std::move(remainder)};
}

inline std::pair<DynSInt, DynSInt> divrem_signed_fixed(
    DynSInt const& dividend,
    DynSInt const& divisor,
    size_t result_width,
    Range::value_type quotient_right,
    bool modulo,
    round_mode rounding,
    size_t guard_bits
) {
    if (divisor.size() == 0 || divisor.popcount() == 0) {
        throw std::domain_error("Division by zero");
    }

    bool const lhs_negative = dividend.size() != 0 && dividend.is_negative();
    bool const rhs_negative = divisor.is_negative();
    auto lhs_magnitude = unsigned_magnitude(dividend);
    auto rhs_magnitude = unsigned_magnitude(divisor);
    bool const quotient_negative = lhs_negative != rhs_negative;

    auto [quotient_magnitude, remainder_magnitude] = divide_fixed_magnitudes(
        lhs_magnitude,
        rhs_magnitude,
        result_width,
        quotient_right,
        quotient_negative,
        rounding,
        guard_bits
    );
    DynSInt quotient(
        quotient_negative ? wrapped_negate(quotient_magnitude) : quotient_magnitude,
        result_width
    );

    bool remainder_negative = lhs_negative;
    if (modulo && remainder_magnitude.popcount() != 0 && lhs_negative != rhs_negative) {
        remainder_magnitude =
            DynUInt(rhs_magnitude - remainder_magnitude, rhs_magnitude.size());
        remainder_negative = rhs_negative;
    }
    DynSInt remainder(
        remainder_negative ? wrapped_negate(remainder_magnitude) : remainder_magnitude,
        remainder_magnitude.size()
    );
    return {std::move(quotient), std::move(remainder)};
}

template <NativeInteger T>
constexpr bool native_is_negative(T value) {
    if constexpr (std::numeric_limits<T>::is_signed) {
        return value < 0;
    } else {
        return false;
    }
}

template <NativeInteger T>
inline DynUInt native_magnitude(T value, bool& negative) {
    constexpr size_t source_width = native_bit_length<T>;
    if constexpr (std::numeric_limits<T>::is_signed) {
        negative = value < 0;
        DynSInt source(value, source_width);
        return unsigned_magnitude(source);
    } else {
        negative = false;
        return DynUInt(value, source_width);
    }
}

inline long double scaled_long_double(
    std::string const& raw, Range::value_type right
) noexcept {
    long double value = std::strtold(raw.c_str(), nullptr);
    if (right > std::numeric_limits<int>::max()) {
        return value == 0.0L
                 ? value
                 : std::copysign(std::numeric_limits<long double>::infinity(), value);
    }
    if (right < std::numeric_limits<int>::min()) {
        return std::copysign(0.0L, value);
    }
    return std::ldexp(value, static_cast<int>(right));
}

inline std::string fixed_decimal_string(
    DynUInt magnitude, bool negative, Range::value_type right
) {
    if (magnitude.size() == 0) {
        return "";
    }
    std::string result;
    if (right >= 0) {
        size_t const shift = static_cast<size_t>(right);
        magnitude = shift_left_widened(magnitude, shift);
        result = magnitude.to_decimal_string();
    } else {
        size_t const fractional_digits = index_distance(0, right);
        for (size_t i = 0; i < fractional_digits; ++i) {
            magnitude = magnitude * DynUInt(std::uint64_t{5}, 3);
        }
        result = magnitude.to_decimal_string();
        if (result.size() <= fractional_digits) {
            result.insert(0, fractional_digits + 1 - result.size(), '0');
        }
        result.insert(result.size() - fractional_digits, 1, '.');
    }
    if (negative && magnitude.popcount() != 0) {
        result.insert(result.begin(), '-');
    }
    return result;
}

inline std::string fixed_binary_string(DynUInt const& raw, Range range) {
    std::string result = raw.to_binary_string();
    Range::value_type const fraction =
        -(range.direction == Direction::DOWNTO ? range.right : range.left);
    Range::value_type const integer =
        (range.direction == Direction::DOWNTO ? range.left : range.right) + 1;
    if (fraction > 0 && integer > 0) {
        size_t const fractional_bits = static_cast<size_t>(fraction);
        if (fractional_bits < result.size()) {
            result.insert(result.size() - fractional_bits, 1, '.');
        }
    }
    return result;
}

}  // namespace dyn_fixed_detail

}  // namespace coconext::types::detail

#endif  // COCONEXT_DETAIL_DYN_FIXED_BASE_HPP

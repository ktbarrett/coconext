#ifndef COCONEXT_DETAIL_COMMON_MATH_HPP
#define COCONEXT_DETAIL_COMMON_MATH_HPP

#include <concepts>
#include <cstddef>
#include <limits>
#include <stdexcept>

#include <coconext/types/detail/concepts.hpp>
#include <coconext/types/range.hpp>

namespace coconext::types::detail {

template <NativeInteger ShiftType>
constexpr size_t normalize_shift_amount(ShiftType const& shift_amount, size_t limit) {
    if constexpr (std::numeric_limits<ShiftType>::is_signed) {
        if (shift_amount < 0) {
            throw std::invalid_argument("Negative shift amount");
        }
    }

    if constexpr (
        std::numeric_limits<ShiftType>::digits > std::numeric_limits<size_t>::digits
    )
    {
        if (shift_amount > static_cast<ShiftType>(std::numeric_limits<size_t>::max())) {
            return limit;
        }
    }

    size_t const value = static_cast<size_t>(shift_amount);
    return value < limit ? value : limit;
}

template <Range... Rs>
constexpr void require_downto_operands() {
    static_assert(
        ((Rs.direction == Direction::DOWNTO) && ...),
        "integer operation requires a DOWNTO range; a TO range has no numeric value"
    );
}

inline void require_downto_operands(std::same_as<Range> auto... ranges) {
    if (((ranges.direction != Direction::DOWNTO) || ...)) {
        throw std::invalid_argument(
            "integer operation requires a DOWNTO range; a TO range has no numeric value"
        );
    }
}

template <Range... Rs>
constexpr void require_numeric_operands() {
    require_downto_operands<Rs...>();
    static_assert(
        ((Rs.length() > 0) && ...),
        "integer operation requires a non-null range; a null range has no numeric value"
    );
}

inline void require_numeric_operands(std::same_as<Range> auto... ranges) {
    require_downto_operands(ranges...);
    if (((ranges.length() == 0) || ...)) {
        throw std::invalid_argument(
            "integer operation requires a non-null range; a null range has no numeric value"
        );
    }
}

struct guard_window {
    bool half_bit = false;
    bool lower_bits = false;
};

// The rounding bits of significand * 2^source_right at target_right, from only the
// guard_bits bits below target_right.
template <typename Significand>
constexpr guard_window significand_guard_window(
    Significand significand,
    size_t significand_width,
    Range::value_type source_right,
    Range::value_type target_right,
    size_t guard_bits
) {
    if (guard_bits == 0 || target_right <= source_right) {
        return {};
    }
    size_t const discarded =
        static_cast<size_t>(target_right) - static_cast<size_t>(source_right);
    auto const bit = [&](size_t index) {
        return index < significand_width && ((significand >> index) & 1) != 0;
    };
    guard_window window;
    window.half_bit = bit(discarded - 1);
    size_t const low = guard_bits >= discarded ? 0 : discarded - guard_bits;
    for (size_t index = low; index + 1 < discarded && index < significand_width; ++index) {
        window.lower_bits = window.lower_bits || bit(index);
    }
    return window;
}

// Tells if floor(remainder * 2^count / divisor) is nonzero, for remainder < divisor.
template <typename Magnitude>
constexpr bool scaled_remainder_reaches(
    Magnitude const& remainder, Magnitude const& divisor, size_t width, size_t count
) {
    size_t const remainder_length = width - remainder.count_leading_zeros();
    size_t const divisor_length = width - divisor.count_leading_zeros();
    if (remainder_length == 0) {
        return false;
    }
    if (count >= divisor_length || remainder_length + count != divisor_length) {
        return count >= divisor_length || remainder_length + count > divisor_length;
    }
    return !((remainder << count) < divisor);
}

}  // namespace coconext::types::detail

#endif  // COCONEXT_DETAIL_COMMON_MATH_HPP

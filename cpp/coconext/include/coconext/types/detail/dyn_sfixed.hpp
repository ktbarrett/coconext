#ifndef COCONEXT_DETAIL_DYN_SFIXED_HPP
#define COCONEXT_DETAIL_DYN_SFIXED_HPP

#include <algorithm>
#include <climits>
#include <cmath>
#include <compare>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <typeinfo>
#include <utility>

#include <coconext/types/detail/common_math.hpp>
#include <coconext/types/detail/dyn_ufixed.hpp>
#include <coconext/types/detail/sfixed.hpp>

namespace coconext::types::detail {

class DynSfixed {
    template <NativeInteger T>
    static DynSfixed integer_operand(T value) {
        bool negative = false;
        auto magnitude = dyn_fixed_detail::native_magnitude(value, negative);
        Range range = int_downto_range(magnitude.size());
        return DynSfixed(
            DynSInt(
                negative ? dyn_fixed_detail::wrapped_negate(magnitude) : magnitude,
                magnitude.size()
            ),
            range
        );
    }

    template <NativeInteger T>
    T to_native_int() const {
        dyn_fixed_detail::require_numeric_range(range_);
        constexpr size_t target_width = sizeof(T) * CHAR_BIT;
        bool const negative = value_.is_negative();
        auto magnitude = dyn_fixed_detail::unsigned_magnitude(value_);
        auto aligned =
            dyn_fixed_detail::align_magnitude(magnitude, range_.right, 0, target_width + 1);
        if (aligned.discarded) {
            throw std::out_of_range(
                "fixed-point value has a nonzero fraction; resize to an integer range first"
            );
        }

        if constexpr (std::numeric_limits<T>::is_signed) {
            DynUInt limit(target_width + 1);
            limit.set_bit(target_width - 1, true);
            bool const out_of_range =
                aligned.overflow
                || (negative ? limit < aligned.bits : !(aligned.bits < limit));
            if (out_of_range) {
                throw std::out_of_range("DynSfixed value does not fit destination integer");
            }
            auto raw = DynUInt(aligned.bits, target_width);
            return DynSInt(
                       negative ? dyn_fixed_detail::wrapped_negate(raw) : raw, target_width
            )
                .template to_native_integer<T>();
        } else {
            if (negative || aligned.overflow || aligned.bits.get_bit(target_width)) {
                throw std::out_of_range("DynSfixed value does not fit destination integer");
            }
            return DynUInt(aligned.bits, target_width).template to_native_integer<T>();
        }
    }

    template <std::floating_point T>
    T to_native_float() const {
        dyn_fixed_detail::require_numeric_range(range_);
        if (value_.size() == 0 || value_.popcount() == 0) {
            return T{0};
        }
        bool const negative = value_.is_negative();
        auto magnitude = dyn_fixed_detail::unsigned_magnitude(value_);
        size_t const msb = magnitude.size() - magnitude.count_leading_zeros() - 1;
        size_t constexpr precision = std::numeric_limits<T>::digits;
        size_t const shift = msb >= precision ? msb - precision + 1 : 0;
        std::uint64_t mantissa = 0;
        size_t const retained = std::min(precision, magnitude.size() - shift);
        for (size_t i = 0; i < retained; ++i) {
            if (magnitude.get_bit(shift + i)) {
                mantissa |= std::uint64_t{1} << i;
            }
        }
        if (shift > 0) {
            bool const round_bit = magnitude.get_bit(shift - 1);
            bool sticky = false;
            for (size_t i = 0; i + 1 < shift; ++i) {
                if (magnitude.get_bit(i)) {
                    sticky = true;
                    break;
                }
            }
            if (round_bit && (sticky || (mantissa & 1))) {
                ++mantissa;
            }
        }
        auto const exponent =
            static_cast<long double>(range_.right) + static_cast<long double>(shift);
        if (exponent > std::numeric_limits<int>::max()) {
            return negative ? -std::numeric_limits<T>::infinity()
                            : std::numeric_limits<T>::infinity();
        }
        if (exponent < std::numeric_limits<int>::min()) {
            return negative ? -T{0} : T{0};
        }
        T result = std::ldexp(static_cast<T>(mantissa), static_cast<int>(exponent));
        return negative ? -result : result;
    }

  public:
    explicit DynSfixed(Range range) : range_(range), value_(range.length()) {}

    DynSfixed(DynSInt raw, Range range) : range_(range), value_(std::move(raw)) {
        dyn_fixed_detail::validate_storage(range_, value_.size());
    }

    template <NativeInteger T>
    DynSfixed(T value, Range range) : range_(range), value_(range.length()) {
        dyn_fixed_detail::require_numeric_range(range_);
        bool negative = false;
        auto magnitude = dyn_fixed_detail::native_magnitude(value, negative);
        value_ = dyn_fixed_detail::convert_signed_magnitude(magnitude, negative, 0, range_);
    }

    template <std::floating_point T>
    explicit DynSfixed(
        T value,
        Range range,
        overflow_mode overflow = overflow_mode::saturate,
        round_mode rounding = round_mode::round_to_even
    )
        : range_(range), value_(range.length()) {
        dyn_fixed_detail::require_numeric_range(range_);
        if (std::isnan(value)) {
            throw std::domain_error("Cannot convert NaN to fixed-point");
        }
        if (std::isinf(value)) {
            if (overflow == overflow_mode::wrap) {
                throw std::domain_error("Cannot wrap Infinity");
            }
            DynUInt sign_bit(size());
            sign_bit.set_bit(size() - 1, true);
            value_ = DynSInt(value < T{0} ? sign_bit : ~sign_bit, size());
            return;
        }

        bool const negative = value < T{0};
        T const magnitude = negative ? -value : value;
        auto aligned = dyn_fixed_detail::align_floating_magnitude(
            magnitude, range_.right, dyn_fixed_detail::checked_size_add(size(), 1)
        );
        dyn_fixed_detail::round_magnitude(aligned, rounding, negative);
        DynUInt negative_limit(size() + 1);
        negative_limit.set_bit(size() - 1, true);
        bool const out_of_range = aligned.overflow
                               || (negative ? negative_limit < aligned.bits
                                            : !(aligned.bits < negative_limit));
        if (out_of_range && overflow == overflow_mode::saturate) {
            DynUInt sign_bit(size());
            sign_bit.set_bit(size() - 1, true);
            value_ = DynSInt(negative ? sign_bit : ~sign_bit, size());
        } else {
            auto raw = DynUInt(aligned.bits, size());
            value_ =
                DynSInt(negative ? dyn_fixed_detail::wrapped_negate(raw) : raw, size());
        }
    }

    // Construct by value from a numeric type of another kind. Throws std::out_of_range if
    // the value cannot be represented exactly.
    template <Range R2>
    DynSfixed(Unsigned<R2> const& source, Range range)
        : range_(range), value_(
                             dyn_fixed_detail::convert_signed_magnitude(
                                 DynUInt(storage(source)), false, 0, range
                             )
                         ) {
        static_assert(
            R2.direction == Direction::DOWNTO,
            "by-value construction requires a DOWNTO source; a TO range has no numeric "
            "value"
        );
    }

    template <Range R2>
    DynSfixed(Signed<R2> const& source, Range range)
        : range_(range), value_([&] {
              static_assert(
                  R2.direction == Direction::DOWNTO,
                  "by-value construction requires a DOWNTO source; a TO range has no "
                  "numeric value"
              );
              DynSInt const raw(storage(source));
              bool const negative = raw.size() != 0 && raw.is_negative();
              return dyn_fixed_detail::convert_signed_magnitude(
                  dyn_fixed_detail::unsigned_magnitude(raw), negative, 0, range
              );
          }()) {}

    template <Range R2>
    DynSfixed(Ufixed<R2> const& source, Range range)
        : range_(range), value_(
                             dyn_fixed_detail::convert_signed_magnitude(
                                 DynUInt(storage(source)), false, R2.right, range
                             )
                         ) {
        static_assert(
            R2.direction == Direction::DOWNTO,
            "by-value construction requires a DOWNTO source; a TO range has no numeric "
            "value"
        );
    }

    DynSfixed(DynUnsigned const& source, Range range)
        : range_(range), value_([&] {
              dyn_fixed_detail::require_downto(source.range());
              return dyn_fixed_detail::convert_signed_magnitude(
                  storage(source), false, 0, range
              );
          }()) {}

    DynSfixed(DynSigned const& source, Range range)
        : range_(range), value_([&] {
              dyn_fixed_detail::require_downto(source.range());
              auto const& raw = storage(source);
              bool const negative = raw.size() != 0 && raw.is_negative();
              return dyn_fixed_detail::convert_signed_magnitude(
                  dyn_fixed_detail::unsigned_magnitude(raw), negative, 0, range
              );
          }()) {}

    DynSfixed(DynUfixed const& source, Range range)
        : range_(range), value_([&] {
              dyn_fixed_detail::require_downto(source.range());
              return dyn_fixed_detail::convert_signed_magnitude(
                  storage(source), false, source.range().right, range
              );
          }()) {}

    template <HasDynamicStorage Target>
    [[nodiscard]] Target as() const& {
        return Target(DynInt(value_), range_);
    }

    template <HasDynamicStorage Target>
    [[nodiscard]] Target as() && {
        return Target(std::move(value_), range_);
    }

    template <HasStaticStorage Target>
    [[nodiscard]] Target as() const& {
        return Target(Int<Target::static_range.length(), true>(value_));
    }

    [[nodiscard]] auto as() const& noexcept {
        return reinterpreted<DynSfixed const&>(*this);
    }

    [[nodiscard]] auto as() && noexcept {
        return reinterpreted<DynSfixed>(std::move(*this));
    }

    [[nodiscard]] DynSfixed scalb(Range::value_type n) const {
        require_downto_operands(range_);
        return DynSfixed(value_, scaled_range(range_, n));
    }

    [[nodiscard]] DynSfixed resize(
        Range target,
        overflow_mode overflow = overflow_mode::saturate,
        round_mode rounding = round_mode::round_to_even
    ) const {
        dyn_fixed_detail::require_downto(range_);
        bool const negative = value_.size() != 0 && value_.is_negative();
        return DynSfixed(
            dyn_fixed_detail::resize_signed_magnitude(
                dyn_fixed_detail::unsigned_magnitude(value_),
                negative,
                range_.right,
                target,
                overflow,
                rounding
            ),
            target
        );
    }

    template <auto... Args>
        requires(sizeof...(Args) > 0)
    [[nodiscard]] auto resize(
        overflow_mode overflow = overflow_mode::saturate,
        round_mode rounding = round_mode::round_to_even
    ) const {
        constexpr Range target = make_fixed_range<Args...>();
        static_assert(
            target.direction == Direction::DOWNTO,
            "resize requires DOWNTO direction for both source and destination."
        );
        return resize(target, overflow, rounding).template as<Sfixed<target>>();
    }

    [[nodiscard]] auto resize(
        overflow_mode overflow = overflow_mode::saturate,
        round_mode rounding = round_mode::round_to_even
    ) const& noexcept {
        return auto_resized<DynSfixed const&>(*this, overflow, rounding);
    }

    [[nodiscard]] auto resize(
        overflow_mode overflow = overflow_mode::saturate,
        round_mode rounding = round_mode::round_to_even
    ) && noexcept {
        return auto_resized<DynSfixed>(std::move(*this), overflow, rounding);
    }

    [[nodiscard]] auto resize(
        overflow_mode overflow = overflow_mode::saturate,
        round_mode rounding = round_mode::round_to_even
    ) const&& {
        return auto_resized<DynSfixed>(*this, overflow, rounding);
    }

    Range range() const noexcept { return range_; }
    size_t size() const noexcept { return range_.length(); }

    DynSfixed reverse() const {
        auto logical = value_.logical_bits();
        auto raw = range().direction == Direction::TO
                     ? detail::dyn_fixed_detail::reverse_bits(logical)
                     : std::move(logical);
        return detail::DynSfixed(detail::DynSInt(raw), range().reverse());
    }

    Bit and_reduce() const { return value_.popcount() == size() ? Bit::_1 : Bit::_0; }

    Bit or_reduce() const { return value_.popcount() != 0 ? Bit::_1 : Bit::_0; }

    Bit xor_reduce() const { return value_.popcount() % 2 == 1 ? Bit::_1 : Bit::_0; }

    std::optional<Vector<Bit>> resolve(ResolveMethod = ResolveMethod::WEAK) const {
        return std::optional<Vector<Bit>>{std::in_place, value_, range_};
    }

    Range::value_type frac_bits() const noexcept {
        return -(range_.direction == Direction::DOWNTO ? range_.right : range_.left);
    }
    Range::value_type int_bits() const noexcept {
        return (range_.direction == Direction::DOWNTO ? range_.left : range_.right) + 1;
    }
    double resolution() const noexcept {
        auto const exponent =
            range_.direction == Direction::DOWNTO ? range_.right : range_.left;
        if (exponent > std::numeric_limits<int>::max()) {
            return std::numeric_limits<double>::infinity();
        }
        if (exponent < std::numeric_limits<int>::min()) {
            return 0.0;
        }
        return std::ldexp(1.0, static_cast<int>(exponent));
    }

    std::string raw_decimal() const { return value_.to_decimal_string(true); }
    std::string raw_binary() const { return value_.to_binary_string(); }

    explicit operator bool() const noexcept { return value_.popcount() != 0; }
    explicit operator signed char() const { return to_native_int<signed char>(); }
    explicit operator unsigned char() const { return to_native_int<unsigned char>(); }
    explicit operator short() const { return to_native_int<short>(); }
    explicit operator unsigned short() const { return to_native_int<unsigned short>(); }
    explicit operator int() const { return to_native_int<int>(); }
    explicit operator unsigned int() const { return to_native_int<unsigned int>(); }
    explicit operator long() const { return to_native_int<long>(); }
    explicit operator unsigned long() const { return to_native_int<unsigned long>(); }
    explicit operator long long() const { return to_native_int<long long>(); }
    explicit operator unsigned long long() const {
        return to_native_int<unsigned long long>();
    }
#if defined(__SIZEOF_INT128__)
    explicit operator __int128_t() const { return to_native_int<__int128_t>(); }
    explicit operator __uint128_t() const { return to_native_int<__uint128_t>(); }
#endif
    explicit operator float() const { return to_native_float<float>(); }
    explicit operator double() const { return to_native_float<double>(); }
    explicit operator long double() const { return to_native_float<long double>(); }

    auto begin() noexcept { return value_.begin(); }
    auto begin() const noexcept { return value_.begin(); }
    auto end() noexcept { return value_.end(); }
    auto end() const noexcept { return value_.end(); }
    auto rbegin() noexcept { return value_.rbegin(); }
    auto rbegin() const noexcept { return value_.rbegin(); }
    auto rend() noexcept { return value_.rend(); }
    auto rend() const noexcept { return value_.rend(); }

    DynSfixed& inplace_not() & {
        for (auto&& v : *this) {
            v = ~v;
        }
        return *this;
    }

    DynSfixed&& inplace_not() && {
        inplace_not();
        return std::move(*this);
    }

    std::optional<Range::value_type> index_of(Bit const& v) const {
        auto const it = std::ranges::find(*this, v);
        if (it == end()) {
            return std::nullopt;
        }
        return range()[static_cast<size_t>(std::ranges::distance(begin(), it))];
    }

    std::optional<Range::value_type> rindex_of(Bit const& v) const {
        auto const it = std::find(rbegin(), rend(), v);
        if (it == rend()) {
            return std::nullopt;
        }
        return range()
            [size() - 1 - static_cast<size_t>(std::ranges::distance(rbegin(), it))];
    }

    auto operator[](Range::value_type index) {
        auto offset = range_.offset_of(index);
        if (!offset) {
            throw std::out_of_range("DynSfixed index out of bounds");
        }
        return value_[size() - 1 - *offset];
    }
    auto operator[](Range::value_type index) const {
        auto offset = range_.offset_of(index);
        if (!offset) {
            throw std::out_of_range("DynSfixed index out of bounds");
        }
        return value_[size() - 1 - *offset];
    }
    bool operator==(DynSfixed const& rhs) const noexcept {
        return range_ == rhs.range_ && value_ == rhs.value_;
    }
    std::strong_ordering operator<=>(DynSfixed const& rhs) const {
        require_same_range(rhs);
        dyn_fixed_detail::require_numeric_range(range_);
        return value_ <=> rhs.value_;
    }

    template <NativeInteger ShiftType>
    DynSfixed operator<<(ShiftType const& amount) const {
        DynSfixed result(*this);
        result <<= amount;
        return result;
    }

    template <NativeInteger ShiftType>
    DynSfixed operator>>(ShiftType const& amount) const {
        DynSfixed result(*this);
        result >>= amount;
        return result;
    }

    template <NativeInteger ShiftType>
    DynSfixed& operator<<=(ShiftType const& amount) {
        dyn_fixed_detail::require_numeric_range(range_);
        value_ <<= detail::normalize_shift_amount(amount, size());
        return *this;
    }

    template <NativeInteger ShiftType>
    DynSfixed& operator>>=(ShiftType const& amount) {
        dyn_fixed_detail::require_numeric_range(range_);
        value_ >>= detail::normalize_shift_amount(amount, size());
        return *this;
    }

    DynSfixed operator+() const {
        dyn_fixed_detail::require_downto(range_);
        return *this;
    }
    DynSfixed operator-() const {
        dyn_fixed_detail::require_downto(range_);
        Range result_range{
            dyn_fixed_detail::checked_add(range_.left, 1), Direction::DOWNTO, range_.right
        };
        return DynSfixed(-value_, result_range);
    }
    DynSfixed abs() const {
        dyn_fixed_detail::require_numeric_range(range_);
        Range result_range{
            dyn_fixed_detail::checked_add(range_.left, 1), Direction::DOWNTO, range_.right
        };
        auto magnitude = dyn_fixed_detail::unsigned_magnitude(value_);
        return DynSfixed(DynSInt(magnitude, result_range.length()), result_range);
    }

    DynSfixed operator+(DynSfixed const& rhs) const {
        Range const result_range = dyn_fixed_detail::add_range(range_, rhs.range_);
        size_t const lhs_shift =
            dyn_fixed_detail::index_distance(range_.right, result_range.right);
        size_t const rhs_shift =
            dyn_fixed_detail::index_distance(rhs.range_.right, result_range.right);
        auto lhs = dyn_fixed_detail::shift_left_widened(value_, lhs_shift);
        auto rhs_value = dyn_fixed_detail::shift_left_widened(rhs.value_, rhs_shift);
        return DynSfixed(DynSInt(lhs + rhs_value, result_range.length()), result_range);
    }
    DynSfixed operator-(DynSfixed const& rhs) const {
        Range const result_range = dyn_fixed_detail::add_range(range_, rhs.range_);
        size_t const lhs_shift =
            dyn_fixed_detail::index_distance(range_.right, result_range.right);
        size_t const rhs_shift =
            dyn_fixed_detail::index_distance(rhs.range_.right, result_range.right);
        auto lhs = dyn_fixed_detail::shift_left_widened(value_, lhs_shift);
        auto rhs_value = dyn_fixed_detail::shift_left_widened(rhs.value_, rhs_shift);
        return DynSfixed(DynSInt(lhs - rhs_value, result_range.length()), result_range);
    }
    DynSfixed operator*(DynSfixed const& rhs) const {
        Range const result_range = dyn_fixed_detail::multiply_range(range_, rhs.range_);
        return DynSfixed(value_ * rhs.value_, result_range);
    }

    std::pair<DynSfixed, DynSfixed> divrem(
        DynSfixed const& rhs,
        round_mode rounding = round_mode::round_to_even,
        size_t guard_bits = fixed_guard_bits
    ) const {
        return divide_impl(rhs, false, rounding, guard_bits);
    }
    std::pair<DynSfixed, DynSfixed> divmod(
        DynSfixed const& rhs,
        [[maybe_unused]] overflow_mode overflow = overflow_mode::saturate,
        round_mode rounding = round_mode::round_to_even,
        size_t guard_bits = fixed_guard_bits
    ) const {
        return divide_impl(rhs, true, rounding, guard_bits);
    }
    DynSfixed reciprocal(
        round_mode rounding = round_mode::round_to_even,
        size_t guard_bits = fixed_guard_bits
    ) const {
        Range const one_range{1, Direction::DOWNTO, 0};
        auto quotient = DynSfixed(1, one_range).divide(*this, rounding, guard_bits);
        Range const result_range{
            detail::dyn_fixed_detail::checked_add(
                detail::dyn_fixed_detail::checked_sub(0, range().right), 1
            ),
            Direction::DOWNTO,
            detail::dyn_fixed_detail::checked_sub(0, range().left)
        };
        return quotient.resize(result_range);
    }

    DynSfixed remainder(
        DynSfixed const& rhs,
        round_mode rounding = round_mode::round_to_even,
        size_t guard_bits = fixed_guard_bits
    ) const {
        return divrem(rhs, rounding, guard_bits).second;
    }

    DynSfixed rem(
        DynSfixed const& rhs,
        round_mode rounding = round_mode::round_to_even,
        size_t guard_bits = fixed_guard_bits
    ) const {
        return remainder(rhs, rounding, guard_bits);
    }

    DynSfixed modulo(
        DynSfixed const& rhs,
        overflow_mode overflow = overflow_mode::saturate,
        round_mode rounding = round_mode::round_to_even,
        size_t guard_bits = fixed_guard_bits
    ) const {
        return divmod(rhs, overflow, rounding, guard_bits).second;
    }

    DynSfixed mod(
        DynSfixed const& rhs,
        overflow_mode overflow = overflow_mode::saturate,
        round_mode rounding = round_mode::round_to_even,
        size_t guard_bits = fixed_guard_bits
    ) const {
        return modulo(rhs, overflow, rounding, guard_bits);
    }

    DynSfixed divide(
        DynSfixed const& rhs,
        round_mode rounding = round_mode::round_to_even,
        size_t guard_bits = fixed_guard_bits
    ) const {
        return divrem(rhs, rounding, guard_bits).first;
    }
    DynSfixed operator/(DynSfixed const& rhs) const { return divide(rhs); }
    DynSfixed operator%(DynSfixed const& rhs) const { return divrem(rhs).second; }

    DynSfixed& operator+=(DynSfixed const& rhs) {
        dyn_fixed_detail::require_downto(range_);
        dyn_fixed_detail::require_downto(rhs.range_);
        if (size() == 0) {
            return *this;
        }
        return *this = (*this + rhs)
                           .resize(range_, overflow_mode::wrap, round_mode::round_to_zero);
    }
    DynSfixed& operator-=(DynSfixed const& rhs) {
        dyn_fixed_detail::require_downto(range_);
        dyn_fixed_detail::require_downto(rhs.range_);
        if (size() == 0) {
            return *this;
        }
        return *this = (*this - rhs)
                           .resize(range_, overflow_mode::wrap, round_mode::round_to_zero);
    }
    DynSfixed& operator*=(DynSfixed const& rhs) {
        dyn_fixed_detail::require_downto(range_);
        dyn_fixed_detail::require_downto(rhs.range_);
        if (size() == 0) {
            return *this;
        }
        return *this = (*this * rhs)
                           .resize(range_, overflow_mode::wrap, round_mode::round_to_zero);
    }
    DynSfixed& operator/=(DynSfixed const& rhs) {
        dyn_fixed_detail::require_downto(range_);
        dyn_fixed_detail::require_downto(rhs.range_);
        if (!static_cast<bool>(rhs)) {
            throw std::domain_error("Division by zero");
        }
        if (size() == 0) {
            return *this;
        }
        return *this = (*this / rhs)
                           .resize(range_, overflow_mode::wrap, round_mode::round_to_zero);
    }
    DynSfixed& operator%=(DynSfixed const& rhs) {
        dyn_fixed_detail::require_downto(range_);
        dyn_fixed_detail::require_downto(rhs.range_);
        if (!static_cast<bool>(rhs)) {
            throw std::domain_error("Division by zero");
        }
        if (size() == 0) {
            return *this;
        }
        return *this = (*this % rhs)
                           .resize(range_, overflow_mode::wrap, round_mode::round_to_zero);
    }

    template <NativeInteger T>
    DynSfixed& operator+=(T rhs) {
        return *this += integer_operand(rhs);
    }
    template <NativeInteger T>
    DynSfixed& operator-=(T rhs) {
        return *this -= integer_operand(rhs);
    }
    template <NativeInteger T>
    DynSfixed& operator*=(T rhs) {
        return *this *= integer_operand(rhs);
    }
    template <NativeInteger T>
    DynSfixed& operator/=(T rhs) {
        return *this /= integer_operand(rhs);
    }
    template <NativeInteger T>
    DynSfixed& operator%=(T rhs) {
        return *this %= integer_operand(rhs);
    }

    DynSfixed& operator++() {
        *this += 1;
        return *this;
    }
    DynSfixed operator++(int) {
        auto copy = *this;
        ++*this;
        return copy;
    }
    DynSfixed& operator--() {
        *this -= 1;
        return *this;
    }
    DynSfixed operator--(int) {
        auto copy = *this;
        --*this;
        return copy;
    }

  private:
    std::pair<DynSfixed, DynSfixed> divide_impl(
        DynSfixed const& rhs, bool modulo, round_mode rounding, size_t guard_bits
    ) const {
        Range const quotient_range =
            dyn_fixed_detail::signed_quotient_range(range_, rhs.range_);
        Range::value_type const result_right = std::min(range_.right, rhs.range_.right);
        Range const remainder_range{
            modulo ? rhs.range_.left : std::min(range_.left, rhs.range_.left),
            Direction::DOWNTO,
            result_right
        };
        size_t const lhs_shift =
            dyn_fixed_detail::index_distance(range_.right, result_right);
        size_t const rhs_shift =
            dyn_fixed_detail::index_distance(rhs.range_.right, result_right);
        auto lhs = dyn_fixed_detail::shift_left_widened(value_, lhs_shift);
        auto divisor = dyn_fixed_detail::shift_left_widened(rhs.value_, rhs_shift);
        auto [quotient, remainder] = dyn_fixed_detail::divrem_signed_fixed(
            lhs,
            divisor,
            quotient_range.length(),
            quotient_range.right,
            modulo,
            rounding,
            guard_bits
        );
        return {
            DynSfixed(std::move(quotient), quotient_range),
            DynSfixed(DynSInt(remainder, remainder_range.length()), remainder_range)
        };
    }

    void require_same_range(DynSfixed const& rhs) const {
        if (range_ != rhs.range_) {
            throw std::invalid_argument("DynSfixed comparison requires equal ranges");
        }
    }

    friend class DynUfixed;
    friend struct storage_fn;

    Range range_;
    DynSInt value_;
};

inline DynUnsigned::DynUnsigned(DynSfixed const& source, Range range)
    : value_([&] {
          dyn_fixed_detail::require_downto(source.range());
          auto const& raw = storage(source);
          if (raw.size() != 0 && raw.is_negative()) {
              throw std::out_of_range("negative value in DynUnsigned construction");
          }
          return dyn_fixed_detail::convert_unsigned_magnitude(
              raw.logical_bits(), source.range().right, int_downto_range(range.length())
          );
      }()),
      range_(range) {
    require_downto_operands(range_);
}

inline DynSigned::DynSigned(DynSfixed const& source, Range range)
    : value_([&] {
          dyn_fixed_detail::require_downto(source.range());
          auto const& raw = storage(source);
          bool const negative = raw.size() != 0 && raw.is_negative();
          return dyn_fixed_detail::convert_signed_magnitude(
              dyn_fixed_detail::unsigned_magnitude(raw),
              negative,
              source.range().right,
              int_downto_range(range.length())
          );
      }()),
      range_(range) {
    require_downto_operands(range_);
}

template <Range R2>
DynUfixed::DynUfixed(Sfixed<R2> const& source, Range range)
    : range_(range), value_([&] {
          static_assert(
              R2.direction == Direction::DOWNTO,
              "by-value construction requires a DOWNTO source; a TO range has no numeric "
              "value"
          );
          auto const& raw = storage(source);
          if constexpr (R2.length() > 0) {
              if (raw.is_negative()) {
                  throw std::out_of_range("negative value in DynUfixed construction");
              }
          }
          return dyn_fixed_detail::convert_unsigned_magnitude(
              DynUInt(raw.logical_bits()), R2.right, range
          );
      }()) {}

inline DynUfixed::DynUfixed(DynSfixed const& source, Range range)
    : range_(range), value_([&] {
          dyn_fixed_detail::require_downto(source.range());
          auto const& raw = storage(source);
          if (raw.size() != 0 && raw.is_negative()) {
              throw std::out_of_range("negative value in DynUfixed construction");
          }
          return dyn_fixed_detail::convert_unsigned_magnitude(
              raw.logical_bits(), source.range().right, range
          );
      }()) {}

template <Range R>
Unsigned<R>::Unsigned(DynSfixed const& source) {
    require_downto_operands<R>();
    dyn_fixed_detail::require_downto(source.range());
    auto const& raw = storage(source);
    if (raw.size() != 0 && raw.is_negative()) {
        throw std::out_of_range("negative value in Unsigned construction");
    }
    value_ = UInt<R.length()>(dyn_fixed_detail::convert_unsigned_magnitude(
        raw.logical_bits(), source.range().right, int_downto_range(R.length())
    ));
}

template <Range R>
Signed<R>::Signed(DynSfixed const& source) {
    require_downto_operands<R>();
    dyn_fixed_detail::require_downto(source.range());
    auto const& raw = storage(source);
    bool const negative = raw.size() != 0 && raw.is_negative();
    value_ = SInt<R.length()>(dyn_fixed_detail::convert_signed_magnitude(
        dyn_fixed_detail::unsigned_magnitude(raw),
        negative,
        source.range().right,
        int_downto_range(R.length())
    ));
}

template <Range R>
Ufixed<R>::Ufixed(DynSfixed const& source) {
    static_assert(
        R.direction == Direction::DOWNTO,
        "by-value construction requires a DOWNTO destination; a TO range has no numeric "
        "value"
    );
    dyn_fixed_detail::require_downto(source.range());
    auto const& raw = storage(source);
    if (raw.size() != 0 && raw.is_negative()) {
        throw std::out_of_range("negative value in Ufixed construction");
    }
    value_ = UInt<R.length()>(dyn_fixed_detail::convert_unsigned_magnitude(
        raw.logical_bits(), source.range().right, R
    ));
}

template <Range R>
Sfixed<R>::Sfixed(DynUfixed const& source) {
    static_assert(
        R.direction == Direction::DOWNTO,
        "by-value construction requires a DOWNTO destination; a TO range has no numeric "
        "value"
    );
    dyn_fixed_detail::require_downto(source.range());
    value_ = SInt<R.length()>(dyn_fixed_detail::convert_signed_magnitude(
        storage(source), false, source.range().right, R
    ));
}

template <Range R>
template <typename SourceWrapper>
    requires std::same_as<std::remove_cvref_t<SourceWrapper>, DynUfixed>
Ufixed<R>::Ufixed(detail::auto_resized<SourceWrapper>&& wrapper) {
    auto [src, ovf, rnd] = std::move(wrapper).consume();
    *this = src.template resize<R>(ovf, rnd);
}

template <Range R>
template <typename SourceWrapper>
    requires std::same_as<std::remove_cvref_t<SourceWrapper>, DynSfixed>
Sfixed<R>::Sfixed(detail::auto_resized<SourceWrapper>&& wrapper) {
    auto [src, ovf, rnd] = std::move(wrapper).consume();
    *this = src.template resize<R>(ovf, rnd);
}

inline DynSfixed DynUfixed::operator+() const {
    dyn_fixed_detail::require_downto(range_);
    Range result_range{
        dyn_fixed_detail::checked_add(range_.left, 1), Direction::DOWNTO, range_.right
    };
    return DynSfixed(DynSInt(value_, result_range.length()), result_range);
}

inline DynSfixed DynUfixed::operator-() const {
    dyn_fixed_detail::require_downto(range_);
    Range result_range{
        dyn_fixed_detail::checked_add(range_.left, 1), Direction::DOWNTO, range_.right
    };
    return DynSfixed(-value_, result_range);
}

inline DynSfixed DynUfixed::operator-(DynUfixed const& rhs) const {
    Range const result_range = dyn_fixed_detail::add_range(range_, rhs.range_);
    size_t const lhs_shift =
        dyn_fixed_detail::index_distance(range_.right, result_range.right);
    size_t const rhs_shift =
        dyn_fixed_detail::index_distance(rhs.range_.right, result_range.right);
    auto lhs_raw = dyn_fixed_detail::shift_left_widened(value_, lhs_shift);
    auto rhs_raw = dyn_fixed_detail::shift_left_widened(rhs.value_, rhs_shift);
    DynSInt lhs(lhs_raw, result_range.length());
    DynSInt rhs_value(rhs_raw, result_range.length());
    return DynSfixed(DynSInt(lhs - rhs_value, result_range.length()), result_range);
}

inline DynUfixed& DynUfixed::operator-=(DynUfixed const& rhs) {
    dyn_fixed_detail::require_downto(range_);
    dyn_fixed_detail::require_downto(rhs.range_);
    if (size() == 0) {
        return *this;
    }
    auto difference = *this - rhs;
    if (storage(difference).is_negative()) {
        throw std::out_of_range(
            "Compound subtraction does not allow a negative DynUfixed result"
        );
    }
    value_ = dyn_fixed_detail::resize_unsigned_magnitude(
        storage(difference).logical_bits(),
        difference.range().right,
        range_,
        overflow_mode::wrap,
        round_mode::round_to_zero
    );
    return *this;
}

inline DynSfixed operator+(DynUfixed const& lhs, DynSfixed const& rhs) {
    return +lhs + rhs;
}
inline DynSfixed operator-(DynUfixed const& lhs, DynSfixed const& rhs) {
    return +lhs - rhs;
}
inline DynSfixed operator*(DynUfixed const& lhs, DynSfixed const& rhs) {
    return +lhs * rhs;
}
inline DynSfixed operator/(DynUfixed const& lhs, DynSfixed const& rhs) {
    return +lhs / rhs;
}
inline DynSfixed operator%(DynUfixed const& lhs, DynSfixed const& rhs) {
    return +lhs % rhs;
}
inline DynSfixed operator+(DynSfixed const& lhs, DynUfixed const& rhs) {
    return lhs + +rhs;
}
inline DynSfixed operator-(DynSfixed const& lhs, DynUfixed const& rhs) {
    return lhs - +rhs;
}
inline DynSfixed operator*(DynSfixed const& lhs, DynUfixed const& rhs) {
    return lhs * +rhs;
}
inline DynSfixed operator/(DynSfixed const& lhs, DynUfixed const& rhs) {
    return lhs / +rhs;
}
inline DynSfixed operator%(DynSfixed const& lhs, DynUfixed const& rhs) {
    return lhs % +rhs;
}

inline DynUfixed& operator+=(DynUfixed& lhs, DynSfixed const& rhs) {
    dyn_fixed_detail::require_downto(lhs.range());
    dyn_fixed_detail::require_downto(rhs.range());
    if (lhs.size() == 0) {
        return lhs;
    }
    auto result = +lhs + rhs;
    if (storage(result).is_negative()) {
        throw std::out_of_range(
            "Compound arithmetic does not allow a negative DynUfixed result"
        );
    }
    lhs = DynUfixed(result, result.range())
              .resize(lhs.range(), overflow_mode::wrap, round_mode::round_to_zero);
    return lhs;
}
inline DynUfixed& operator-=(DynUfixed& lhs, DynSfixed const& rhs) {
    dyn_fixed_detail::require_downto(lhs.range());
    dyn_fixed_detail::require_downto(rhs.range());
    if (lhs.size() == 0) {
        return lhs;
    }
    return lhs += -rhs;
}
inline DynUfixed& operator*=(DynUfixed& lhs, DynSfixed const& rhs) {
    dyn_fixed_detail::require_downto(lhs.range());
    dyn_fixed_detail::require_downto(rhs.range());
    if (lhs.size() == 0) {
        return lhs;
    }
    auto result = +lhs * rhs;
    if (storage(result).is_negative()) {
        throw std::out_of_range(
            "Compound arithmetic does not allow a negative DynUfixed result"
        );
    }
    lhs = DynUfixed(result, result.range())
              .resize(lhs.range(), overflow_mode::wrap, round_mode::round_to_zero);
    return lhs;
}
inline DynUfixed& operator/=(DynUfixed& lhs, DynSfixed const& rhs) {
    dyn_fixed_detail::require_downto(lhs.range());
    dyn_fixed_detail::require_downto(rhs.range());
    if (!static_cast<bool>(rhs)) {
        throw std::domain_error("Division by zero");
    }
    if (lhs.size() == 0) {
        return lhs;
    }
    auto result = +lhs / rhs;
    if (storage(result).is_negative()) {
        throw std::out_of_range(
            "Compound arithmetic does not allow a negative DynUfixed result"
        );
    }
    lhs = DynUfixed(result, result.range())
              .resize(lhs.range(), overflow_mode::wrap, round_mode::round_to_zero);
    return lhs;
}
inline DynUfixed& operator%=(DynUfixed& lhs, DynSfixed const& rhs) {
    dyn_fixed_detail::require_downto(lhs.range());
    dyn_fixed_detail::require_downto(rhs.range());
    if (!static_cast<bool>(rhs)) {
        throw std::domain_error("Division by zero");
    }
    if (lhs.size() == 0) {
        return lhs;
    }
    auto result = +lhs % rhs;
    if (storage(result).is_negative()) {
        throw std::out_of_range(
            "Compound arithmetic does not allow a negative DynUfixed result"
        );
    }
    lhs = DynUfixed(result, result.range())
              .resize(lhs.range(), overflow_mode::wrap, round_mode::round_to_zero);
    return lhs;
}

inline DynSfixed& operator+=(DynSfixed& lhs, DynUfixed const& rhs) {
    dyn_fixed_detail::require_downto(lhs.range());
    dyn_fixed_detail::require_downto(rhs.range());
    return lhs += +rhs;
}
inline DynSfixed& operator-=(DynSfixed& lhs, DynUfixed const& rhs) {
    dyn_fixed_detail::require_downto(lhs.range());
    dyn_fixed_detail::require_downto(rhs.range());
    return lhs -= +rhs;
}
inline DynSfixed& operator*=(DynSfixed& lhs, DynUfixed const& rhs) {
    dyn_fixed_detail::require_downto(lhs.range());
    dyn_fixed_detail::require_downto(rhs.range());
    return lhs *= +rhs;
}
inline DynSfixed& operator/=(DynSfixed& lhs, DynUfixed const& rhs) {
    dyn_fixed_detail::require_downto(lhs.range());
    dyn_fixed_detail::require_downto(rhs.range());
    return lhs /= +rhs;
}
inline DynSfixed& operator%=(DynSfixed& lhs, DynUfixed const& rhs) {
    dyn_fixed_detail::require_downto(lhs.range());
    dyn_fixed_detail::require_downto(rhs.range());
    return lhs %= +rhs;
}

template <typename T>
concept DynFixedOperand = std::same_as<std::remove_cvref_t<T>, DynUfixed>
                       || std::same_as<std::remove_cvref_t<T>, DynSfixed>;

template <typename T>
concept StaticFixedOperand = is_coconext_ufixed_v<std::remove_cvref_t<T>>
                          || is_coconext_sfixed_v<std::remove_cvref_t<T>>;

template <typename LHS, typename RHS>
concept MixedDynamicStaticFixed = (DynFixedOperand<LHS> && StaticFixedOperand<RHS>)
                               || (StaticFixedOperand<LHS> && DynFixedOperand<RHS>);

template <typename T>
concept DynIntegerOperand =
    std::same_as<std::remove_cvref_t<T>, DynUnsigned>
    || std::same_as<std::remove_cvref_t<T>, DynSigned>
    || std::same_as<std::remove_cvref_t<T>, Unsigned<std::remove_cvref_t<T>::static_range>>
    || std::same_as<std::remove_cvref_t<T>, Signed<std::remove_cvref_t<T>::static_range>>;

inline DynUfixed integer_as_fixed(DynUnsigned const& value) {
    require_downto_operands(value.range());
    return DynUfixed(DynUInt(storage(value), value.size()), int_downto_range(value.size()));
}

inline DynSfixed integer_as_fixed(DynSigned const& value) {
    require_downto_operands(value.range());
    return DynSfixed(DynSInt(storage(value), value.size()), int_downto_range(value.size()));
}

template <Range R>
DynUfixed integer_as_fixed(Unsigned<R> const& value) {
    require_downto_operands<R>();
    return DynUfixed(DynUInt(storage(value)), int_downto_range(R.length()));
}

template <Range R>
DynSfixed integer_as_fixed(Signed<R> const& value) {
    require_downto_operands<R>();
    return DynSfixed(DynSInt(storage(value)), int_downto_range(R.length()));
}

inline DynUfixed const& as_dynamic_fixed(DynUfixed const& value) { return value; }

inline DynSfixed const& as_dynamic_fixed(DynSfixed const& value) { return value; }

template <Range R>
DynUfixed as_dynamic_fixed(Ufixed<R> const& value) {
    return DynUfixed(DynUInt(storage(value)), R);
}

template <Range R>
DynSfixed as_dynamic_fixed(Sfixed<R> const& value) {
    return DynSfixed(DynSInt(storage(value)), R);
}

template <typename LHS, typename RHS>
    requires MixedDynamicStaticFixed<LHS, RHS>
auto operator+(LHS const& lhs, RHS const& rhs) {
    return as_dynamic_fixed(lhs) + as_dynamic_fixed(rhs);
}

template <typename LHS, typename RHS>
    requires MixedDynamicStaticFixed<LHS, RHS>
auto operator-(LHS const& lhs, RHS const& rhs) {
    return as_dynamic_fixed(lhs) - as_dynamic_fixed(rhs);
}

template <typename LHS, typename RHS>
    requires MixedDynamicStaticFixed<LHS, RHS>
auto operator*(LHS const& lhs, RHS const& rhs) {
    return as_dynamic_fixed(lhs) * as_dynamic_fixed(rhs);
}

template <typename LHS, typename RHS>
    requires MixedDynamicStaticFixed<LHS, RHS>
auto operator/(LHS const& lhs, RHS const& rhs) {
    return as_dynamic_fixed(lhs) / as_dynamic_fixed(rhs);
}

template <typename LHS, typename RHS>
    requires MixedDynamicStaticFixed<LHS, RHS>
auto operator%(LHS const& lhs, RHS const& rhs) {
    return as_dynamic_fixed(lhs) % as_dynamic_fixed(rhs);
}

template <StaticFixedOperand LHS, DynFixedOperand Result>
LHS& assign_dynamic_fixed_result(LHS& lhs, Result const& result) {
    using LhsType = std::remove_cvref_t<LHS>;
    using ResultType = std::remove_cvref_t<Result>;

    if constexpr (is_coconext_ufixed_v<LhsType> && std::same_as<ResultType, DynSfixed>) {
        if (result.size() != 0 && storage(result).is_negative()) {
            throw std::out_of_range(
                "compound arithmetic does not allow a negative Ufixed result"
            );
        }
    }

    auto resized = result.resize(
        LhsType::static_range, overflow_mode::wrap, round_mode::round_to_zero
    );
    std::ranges::copy(resized, lhs.begin());
    return lhs;
}

template <DynFixedOperand LHS, StaticFixedOperand RHS>
LHS& operator+=(LHS& lhs, RHS const& rhs) {
    return lhs += as_dynamic_fixed(rhs);
}

template <DynFixedOperand LHS, StaticFixedOperand RHS>
LHS& operator-=(LHS& lhs, RHS const& rhs) {
    return lhs -= as_dynamic_fixed(rhs);
}

template <DynFixedOperand LHS, StaticFixedOperand RHS>
LHS& operator*=(LHS& lhs, RHS const& rhs) {
    return lhs *= as_dynamic_fixed(rhs);
}

template <DynFixedOperand LHS, StaticFixedOperand RHS>
LHS& operator/=(LHS& lhs, RHS const& rhs) {
    return lhs /= as_dynamic_fixed(rhs);
}

template <DynFixedOperand LHS, StaticFixedOperand RHS>
LHS& operator%=(LHS& lhs, RHS const& rhs) {
    return lhs %= as_dynamic_fixed(rhs);
}

template <StaticFixedOperand LHS, DynFixedOperand RHS>
LHS& operator+=(LHS& lhs, RHS const& rhs) {
    if constexpr (std::remove_cvref_t<LHS>::size() == 0) {
        return lhs;
    } else {
        return assign_dynamic_fixed_result(lhs, lhs + rhs);
    }
}

template <StaticFixedOperand LHS, DynFixedOperand RHS>
LHS& operator-=(LHS& lhs, RHS const& rhs) {
    if constexpr (std::remove_cvref_t<LHS>::size() == 0) {
        return lhs;
    } else {
        return assign_dynamic_fixed_result(lhs, lhs - rhs);
    }
}

template <StaticFixedOperand LHS, DynFixedOperand RHS>
LHS& operator*=(LHS& lhs, RHS const& rhs) {
    if constexpr (std::remove_cvref_t<LHS>::size() == 0) {
        return lhs;
    } else {
        return assign_dynamic_fixed_result(lhs, lhs * rhs);
    }
}

template <StaticFixedOperand LHS, DynFixedOperand RHS>
LHS& operator/=(LHS& lhs, RHS const& rhs) {
    if (!static_cast<bool>(rhs)) {
        throw std::domain_error("Division by zero");
    }
    if constexpr (std::remove_cvref_t<LHS>::size() == 0) {
        return lhs;
    } else {
        return assign_dynamic_fixed_result(lhs, lhs / rhs);
    }
}

template <StaticFixedOperand LHS, DynFixedOperand RHS>
LHS& operator%=(LHS& lhs, RHS const& rhs) {
    if (!static_cast<bool>(rhs)) {
        throw std::domain_error("Division by zero");
    }
    if constexpr (std::remove_cvref_t<LHS>::size() == 0) {
        return lhs;
    } else {
        return assign_dynamic_fixed_result(lhs, lhs % rhs);
    }
}

template <DynFixedOperand Fixed, DynIntegerOperand Integer>
auto operator+(Fixed const& lhs, Integer const& rhs) {
    return lhs + integer_as_fixed(rhs);
}
template <DynIntegerOperand Integer, DynFixedOperand Fixed>
auto operator+(Integer const& lhs, Fixed const& rhs) {
    return integer_as_fixed(lhs) + rhs;
}
template <DynFixedOperand Fixed, DynIntegerOperand Integer>
auto operator-(Fixed const& lhs, Integer const& rhs) {
    return lhs - integer_as_fixed(rhs);
}
template <DynIntegerOperand Integer, DynFixedOperand Fixed>
auto operator-(Integer const& lhs, Fixed const& rhs) {
    return integer_as_fixed(lhs) - rhs;
}
template <DynFixedOperand Fixed, DynIntegerOperand Integer>
auto operator*(Fixed const& lhs, Integer const& rhs) {
    return lhs * integer_as_fixed(rhs);
}
template <DynIntegerOperand Integer, DynFixedOperand Fixed>
auto operator*(Integer const& lhs, Fixed const& rhs) {
    return integer_as_fixed(lhs) * rhs;
}
template <DynFixedOperand Fixed, DynIntegerOperand Integer>
auto operator/(Fixed const& lhs, Integer const& rhs) {
    return lhs / integer_as_fixed(rhs);
}
template <DynIntegerOperand Integer, DynFixedOperand Fixed>
auto operator/(Integer const& lhs, Fixed const& rhs) {
    return integer_as_fixed(lhs) / rhs;
}
template <DynFixedOperand Fixed, DynIntegerOperand Integer>
auto operator%(Fixed const& lhs, Integer const& rhs) {
    return lhs % integer_as_fixed(rhs);
}
template <DynIntegerOperand Integer, DynFixedOperand Fixed>
auto operator%(Integer const& lhs, Fixed const& rhs) {
    return integer_as_fixed(lhs) % rhs;
}

template <DynFixedOperand Fixed, DynIntegerOperand Integer>
Fixed& operator+=(Fixed& lhs, Integer const& rhs) {
    lhs += integer_as_fixed(rhs);
    return lhs;
}
template <DynFixedOperand Fixed, DynIntegerOperand Integer>
Fixed& operator-=(Fixed& lhs, Integer const& rhs) {
    lhs -= integer_as_fixed(rhs);
    return lhs;
}
template <DynFixedOperand Fixed, DynIntegerOperand Integer>
Fixed& operator*=(Fixed& lhs, Integer const& rhs) {
    lhs *= integer_as_fixed(rhs);
    return lhs;
}
template <DynFixedOperand Fixed, DynIntegerOperand Integer>
Fixed& operator/=(Fixed& lhs, Integer const& rhs) {
    lhs /= integer_as_fixed(rhs);
    return lhs;
}
template <DynFixedOperand Fixed, DynIntegerOperand Integer>
Fixed& operator%=(Fixed& lhs, Integer const& rhs) {
    lhs %= integer_as_fixed(rhs);
    return lhs;
}

template <NativeInteger T>
auto native_as_fixed(T value) {
    bool negative = false;
    auto magnitude = dyn_fixed_detail::native_magnitude(value, negative);
    Range const range = int_downto_range(magnitude.size());
    if constexpr (std::numeric_limits<T>::is_signed) {
        return DynSfixed(
            DynSInt(
                negative ? dyn_fixed_detail::wrapped_negate(magnitude) : magnitude,
                magnitude.size()
            ),
            range
        );
    } else {
        return DynUfixed(std::move(magnitude), range);
    }
}

template <DynFixedOperand Fixed, NativeInteger Integer>
auto operator+(Fixed const& lhs, Integer rhs) {
    return lhs + native_as_fixed(rhs);
}
template <NativeInteger Integer, DynFixedOperand Fixed>
auto operator+(Integer lhs, Fixed const& rhs) {
    return native_as_fixed(lhs) + rhs;
}
template <DynFixedOperand Fixed, NativeInteger Integer>
auto operator-(Fixed const& lhs, Integer rhs) {
    return lhs - native_as_fixed(rhs);
}
template <NativeInteger Integer, DynFixedOperand Fixed>
auto operator-(Integer lhs, Fixed const& rhs) {
    return native_as_fixed(lhs) - rhs;
}
template <DynFixedOperand Fixed, NativeInteger Integer>
auto operator*(Fixed const& lhs, Integer rhs) {
    return lhs * native_as_fixed(rhs);
}
template <NativeInteger Integer, DynFixedOperand Fixed>
auto operator*(Integer lhs, Fixed const& rhs) {
    return native_as_fixed(lhs) * rhs;
}
template <DynFixedOperand Fixed, NativeInteger Integer>
auto operator/(Fixed const& lhs, Integer rhs) {
    return lhs / native_as_fixed(rhs);
}
template <NativeInteger Integer, DynFixedOperand Fixed>
auto operator/(Integer lhs, Fixed const& rhs) {
    return native_as_fixed(lhs) / rhs;
}
template <DynFixedOperand Fixed, NativeInteger Integer>
auto operator%(Fixed const& lhs, Integer rhs) {
    return lhs % native_as_fixed(rhs);
}
template <NativeInteger Integer, DynFixedOperand Fixed>
auto operator%(Integer lhs, Fixed const& rhs) {
    return native_as_fixed(lhs) % rhs;
}

inline DynSfixed abs(DynSfixed const& value) { return value.abs(); }

}  // namespace coconext::types::detail

namespace coconext::types {

using DynSfixed = detail::DynSfixed;

using detail::abs;

template <>
inline constexpr bool is_fixed<detail::DynSfixed> = true;

}  // namespace coconext::types

template <>
struct std::formatter<coconext::types::detail::DynSfixed> {
    char presentation = 'd';

    constexpr auto parse(std::format_parse_context& ctx) {
        auto it = ctx.begin();
        if (it != ctx.end() && *it != '}') {
            presentation = *it++;
            if (presentation != 'd' && presentation != 'b') {
                throw std::format_error("Invalid format specifier for DynSfixed");
            }
        }
        if (it != ctx.end() && *it != '}') {
            throw std::format_error("Invalid format string");
        }
        return it;
    }

    auto format(
        coconext::types::detail::DynSfixed const& value, std::format_context& ctx
    ) const {
        using namespace coconext::types;
        if (presentation == 'd' && value.range().direction != Direction::DOWNTO) {
            throw std::format_error("Decimal format requires DOWNTO direction");
        }
        bool const negative = value.size() != 0 && detail::storage(value).is_negative();
        auto magnitude =
            detail::dyn_fixed_detail::unsigned_magnitude(detail::storage(value));
        std::string body = presentation == 'b'
                             ? detail::dyn_fixed_detail::fixed_binary_string(
                                   detail::storage(value).logical_bits(), value.range()
                               )
                             : detail::dyn_fixed_detail::fixed_decimal_string(
                                   std::move(magnitude), negative, value.range().right
                               );
        return std::format_to(ctx.out(), "DynSfixed{}{{{}}}", value.range(), body);
    }
};

template <>
struct std::hash<coconext::types::detail::DynSfixed> {
    size_t operator()(coconext::types::detail::DynSfixed const& value) const {
        using namespace coconext::types;
        return detail::hash_combine(
            std::string_view(typeid(value).name()),
            value.range(),
            detail::storage(value).to_binary_string()
        );
    }
};

#endif  // COCONEXT_DETAIL_DYN_SFIXED_HPP

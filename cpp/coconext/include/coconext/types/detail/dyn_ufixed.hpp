#ifndef COCONEXT_DETAIL_DYN_UFIXED_HPP
#define COCONEXT_DETAIL_DYN_UFIXED_HPP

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
#include <coconext/types/detail/dyn_fixed_base.hpp>
#include <coconext/types/detail/dyn_signed.hpp>
#include <coconext/types/detail/hash.hpp>
#include <coconext/types/detail/logic_array_ops.hpp>
#include <coconext/types/detail/ufixed.hpp>

namespace coconext::types::detail {

class DynUfixed {
    template <NativeInteger T>
    static DynUfixed integer_operand(T value) {
        bool negative = false;
        auto magnitude = dyn_fixed_detail::native_magnitude(value, negative);
        Range range = int_downto_range(magnitude.size());
        return DynUfixed(std::move(magnitude), range);
    }

    template <NativeInteger T>
    T to_native_int() const {
        dyn_fixed_detail::require_numeric_range(range_);
        constexpr size_t target_width = native_bit_length<T>;
        auto aligned =
            dyn_fixed_detail::align_magnitude(value_, range_.right, 0, target_width + 1);
        if (aligned.discarded) {
            throw std::out_of_range(
                "fixed-point value has a nonzero fraction; resize to an integer range first"
            );
        }
        bool const target_signed = std::numeric_limits<T>::is_signed;
        bool out_of_range = aligned.overflow;
        if (target_signed) {
            out_of_range = out_of_range || aligned.bits.get_bit(target_width - 1)
                        || aligned.bits.get_bit(target_width);
        } else {
            out_of_range = out_of_range || aligned.bits.get_bit(target_width);
        }
        if (out_of_range) {
            throw std::out_of_range("DynUfixed value does not fit destination integer");
        }
        return DynUInt(aligned.bits, target_width).template to_native_integer<T>();
    }

    template <std::floating_point T>
    T to_native_float() const {
        dyn_fixed_detail::require_numeric_range(range_);
        if (value_.size() == 0 || value_.popcount() == 0) {
            return T{0};
        }
        size_t const msb = value_.size() - value_.count_leading_zeros() - 1;
        size_t constexpr precision = std::numeric_limits<T>::digits;
        size_t const shift = msb >= precision ? msb - precision + 1 : 0;
        bool const round_bit = shift > 0 && value_.get_bit(shift - 1);
        bool const sticky = shift > 1 && value_.count_trailing_zeros() < shift - 1;
        std::uint64_t mantissa =
            value_.extract(shift, precision).to_native_integer<std::uint64_t>();
        if (round_bit && (sticky || (mantissa & 1))) {
            ++mantissa;
        }
        auto const exponent =
            static_cast<long double>(range_.right) + static_cast<long double>(shift);
        if (exponent > std::numeric_limits<int>::max()) {
            return std::numeric_limits<T>::infinity();
        }
        if (exponent < std::numeric_limits<int>::min()) {
            return T{0};
        }
        return std::ldexp(static_cast<T>(mantissa), static_cast<int>(exponent));
    }

  public:
    explicit DynUfixed(Range range) : range_(range), value_(range.length()) {}

    DynUfixed(DynUInt raw, Range range) : range_(range), value_(std::move(raw)) {
        dyn_fixed_detail::validate_storage(range_, value_.size());
    }

    template <NativeInteger T>
    DynUfixed(T value, Range range) : range_(range), value_(range.length()) {
        dyn_fixed_detail::require_numeric_range(range_);
        bool negative = false;
        auto magnitude = dyn_fixed_detail::native_magnitude(value, negative);
        if (negative) {
            throw std::out_of_range("Cannot construct DynUfixed from a negative integer");
        }
        value_ = dyn_fixed_detail::convert_unsigned_magnitude(magnitude, 0, range_);
    }

    template <std::floating_point T>
    explicit DynUfixed(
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
            value_ = value > T{0} ? ~DynUInt(size()) : DynUInt(size());
            return;
        }
        if (value < T{0}) {
            throw std::out_of_range("Cannot construct DynUfixed from a negative float");
        }
        auto aligned = dyn_fixed_detail::align_floating_magnitude(
            value, range_.right, dyn_fixed_detail::checked_size_add(size(), 1)
        );
        dyn_fixed_detail::round_magnitude(aligned, rounding, false);
        bool const out_of_range = aligned.overflow || aligned.bits.get_bit(size());
        if (out_of_range && overflow == overflow_mode::saturate) {
            value_ = ~DynUInt(size());
        } else {
            value_ = DynUInt(aligned.bits, size());
        }
    }

    // Construct by value from a numeric type of another kind. Throws std::out_of_range if
    // the value cannot be represented exactly.
    template <Range R2>
    DynUfixed(Unsigned<R2> const& source, Range range)
        : range_(range), value_(
                             dyn_fixed_detail::convert_unsigned_magnitude(
                                 DynUInt(storage(source)), 0, range
                             )
                         ) {
        static_assert(
            R2.direction == Direction::DOWNTO,
            "by-value construction requires a DOWNTO source; a TO range has no numeric "
            "value"
        );
    }

    template <Range R2>
    DynUfixed(Signed<R2> const& source, Range range)
        : range_(range), value_([&] {
              static_assert(
                  R2.direction == Direction::DOWNTO,
                  "by-value construction requires a DOWNTO source; a TO range has no "
                  "numeric value"
              );
              auto const& raw = storage(source);
              if constexpr (R2.length() > 0) {
                  if (raw.is_negative()) {
                      throw std::out_of_range("negative value in DynUfixed construction");
                  }
              }
              return dyn_fixed_detail::convert_unsigned_magnitude(
                  DynUInt(raw.logical_bits()), 0, range
              );
          }()) {}

    template <Range R2>
    DynUfixed(Sfixed<R2> const& source, Range range);

    DynUfixed(DynUnsigned const& source, Range range)
        : range_(range), value_([&] {
              dyn_fixed_detail::require_downto(source.range());
              return dyn_fixed_detail::convert_unsigned_magnitude(
                  storage(source), 0, range
              );
          }()) {}

    DynUfixed(DynSigned const& source, Range range)
        : range_(range), value_([&] {
              dyn_fixed_detail::require_downto(source.range());
              auto const& raw = storage(source);
              if (raw.size() != 0 && raw.is_negative()) {
                  throw std::out_of_range("negative value in DynUfixed construction");
              }
              return dyn_fixed_detail::convert_unsigned_magnitude(
                  raw.logical_bits(), 0, range
              );
          }()) {}

    DynUfixed(DynSfixed const& source, Range range);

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
        return Target(Int<Target::static_range.length(), false>(value_));
    }

    [[nodiscard]] auto as() const& noexcept {
        return reinterpreted<DynUfixed const&>(*this);
    }

    [[nodiscard]] auto as() && noexcept {
        return reinterpreted<DynUfixed>(std::move(*this));
    }

    [[nodiscard]] DynUfixed scalb(Range::value_type n) const {
        require_downto_operands(range_);
        return DynUfixed(value_, scaled_range(range_, n));
    }

    [[nodiscard]] DynUfixed resize(
        Range target,
        overflow_mode overflow = overflow_mode::saturate,
        round_mode rounding = round_mode::round_to_even
    ) const {
        dyn_fixed_detail::require_downto(range_);
        return DynUfixed(
            dyn_fixed_detail::resize_unsigned_magnitude(
                value_, range_.right, target, overflow, rounding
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
        return resize(target, overflow, rounding).template as<Ufixed<target>>();
    }

    [[nodiscard]] auto resize(
        overflow_mode overflow = overflow_mode::saturate,
        round_mode rounding = round_mode::round_to_even
    ) const& noexcept {
        return auto_resized<DynUfixed const&>(*this, overflow, rounding);
    }

    [[nodiscard]] auto resize(
        overflow_mode overflow = overflow_mode::saturate,
        round_mode rounding = round_mode::round_to_even
    ) && noexcept {
        return auto_resized<DynUfixed>(std::move(*this), overflow, rounding);
    }

    [[nodiscard]] auto resize(
        overflow_mode overflow = overflow_mode::saturate,
        round_mode rounding = round_mode::round_to_even
    ) const&& {
        return auto_resized<DynUfixed>(*this, overflow, rounding);
    }

    Range range() const noexcept { return range_; }
    size_t size() const noexcept { return range_.length(); }

    DynUfixed reverse() const {
        return DynUfixed(
            range().direction == Direction::TO ? value_.reverse() : value_,
            range().reverse()
        );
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

    std::string raw_decimal() const { return value_.to_decimal_string(); }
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

    DynUfixed& inplace_not() & {
        value_.inplace_not();
        return *this;
    }

    DynUfixed&& inplace_not() && {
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
            throw std::out_of_range("DynUfixed index out of bounds");
        }
        return value_[size() - 1 - *offset];
    }
    auto operator[](Range::value_type index) const {
        auto offset = range_.offset_of(index);
        if (!offset) {
            throw std::out_of_range("DynUfixed index out of bounds");
        }
        return value_[size() - 1 - *offset];
    }
    bool operator==(DynUfixed const& rhs) const noexcept {
        return range_ == rhs.range_ && value_ == rhs.value_;
    }
    std::strong_ordering operator<=>(DynUfixed const& rhs) const {
        require_same_range(rhs);
        dyn_fixed_detail::require_numeric_range(range_);
        return value_ <=> rhs.value_;
    }

    template <NativeInteger ShiftType>
    DynUfixed operator<<(ShiftType const& amount) const {
        DynUfixed result(*this);
        result <<= amount;
        return result;
    }

    template <NativeInteger ShiftType>
    DynUfixed operator>>(ShiftType const& amount) const {
        DynUfixed result(*this);
        result >>= amount;
        return result;
    }

    template <NativeInteger ShiftType>
    DynUfixed& operator<<=(ShiftType const& amount) {
        dyn_fixed_detail::require_numeric_range(range_);
        value_ <<= detail::normalize_shift_amount(amount, size());
        return *this;
    }

    template <NativeInteger ShiftType>
    DynUfixed& operator>>=(ShiftType const& amount) {
        dyn_fixed_detail::require_numeric_range(range_);
        value_ >>= detail::normalize_shift_amount(amount, size());
        return *this;
    }

    DynSfixed operator+() const;
    DynSfixed operator-() const;

    DynUfixed operator+(DynUfixed const& rhs) const {
        Range const result_range = dyn_fixed_detail::add_range(range_, rhs.range_);
        size_t const lhs_shift =
            dyn_fixed_detail::index_distance(range_.right, result_range.right);
        size_t const rhs_shift =
            dyn_fixed_detail::index_distance(rhs.range_.right, result_range.right);
        auto lhs = dyn_fixed_detail::shift_left_widened(value_, lhs_shift);
        auto rhs_value = dyn_fixed_detail::shift_left_widened(rhs.value_, rhs_shift);
        return DynUfixed(DynUInt(lhs + rhs_value, result_range.length()), result_range);
    }

    DynSfixed operator-(DynUfixed const& rhs) const;

    DynUfixed operator*(DynUfixed const& rhs) const {
        Range const result_range = dyn_fixed_detail::multiply_range(range_, rhs.range_);
        return DynUfixed(value_ * rhs.value_, result_range);
    }

    std::pair<DynUfixed, DynUfixed> divrem(
        DynUfixed const& rhs,
        round_mode rounding = round_mode::round_to_even,
        size_t guard_bits = fixed_guard_bits
    ) const {
        Range const quotient_range =
            dyn_fixed_detail::unsigned_quotient_range(range_, rhs.range_);
        Range::value_type const result_right = std::min(range_.right, rhs.range_.right);
        Range const remainder_range{
            std::min(range_.left, rhs.range_.left), Direction::DOWNTO, result_right
        };
        size_t const lhs_shift =
            dyn_fixed_detail::index_distance(range_.right, result_right);
        size_t const rhs_shift =
            dyn_fixed_detail::index_distance(rhs.range_.right, result_right);
        auto lhs = dyn_fixed_detail::shift_left_widened(value_, lhs_shift);
        auto divisor = dyn_fixed_detail::shift_left_widened(rhs.value_, rhs_shift);
        auto [quotient, remainder] = dyn_fixed_detail::divide_fixed_magnitudes(
            lhs,
            divisor,
            quotient_range.length(),
            quotient_range.right,
            false,
            rounding,
            guard_bits
        );
        return {
            DynUfixed(std::move(quotient), quotient_range),
            DynUfixed(DynUInt(remainder, remainder_range.length()), remainder_range)
        };
    }

    DynUfixed reciprocal(
        round_mode rounding = round_mode::round_to_even,
        size_t guard_bits = fixed_guard_bits
    ) const {
        Range const one_range{0, Direction::DOWNTO, 0};
        return DynUfixed(1, one_range).divide(*this, rounding, guard_bits);
    }

    DynUfixed remainder(
        DynUfixed const& rhs,
        round_mode rounding = round_mode::round_to_even,
        size_t guard_bits = fixed_guard_bits
    ) const {
        return divrem(rhs, rounding, guard_bits).second;
    }

    DynUfixed rem(
        DynUfixed const& rhs,
        round_mode rounding = round_mode::round_to_even,
        size_t guard_bits = fixed_guard_bits
    ) const {
        return remainder(rhs, rounding, guard_bits);
    }

    DynUfixed modulo(
        DynUfixed const& rhs,
        round_mode rounding = round_mode::round_to_even,
        size_t guard_bits = fixed_guard_bits
    ) const {
        return remainder(rhs, rounding, guard_bits);
    }

    DynUfixed mod(
        DynUfixed const& rhs,
        round_mode rounding = round_mode::round_to_even,
        size_t guard_bits = fixed_guard_bits
    ) const {
        return remainder(rhs, rounding, guard_bits);
    }

    std::pair<DynUfixed, DynUfixed> divmod(
        DynUfixed const& rhs,
        round_mode rounding = round_mode::round_to_even,
        size_t guard_bits = fixed_guard_bits
    ) const {
        return divrem(rhs, rounding, guard_bits);
    }

    DynUfixed divide(
        DynUfixed const& rhs,
        round_mode rounding = round_mode::round_to_even,
        size_t guard_bits = fixed_guard_bits
    ) const {
        return divrem(rhs, rounding, guard_bits).first;
    }

    DynUfixed operator/(DynUfixed const& rhs) const { return divide(rhs); }
    DynUfixed operator%(DynUfixed const& rhs) const { return divrem(rhs).second; }

    DynUfixed& operator+=(DynUfixed const& rhs) {
        dyn_fixed_detail::require_downto(range_);
        dyn_fixed_detail::require_downto(rhs.range_);
        if (size() == 0) {
            return *this;
        }
        if (rhs.range_.right >= range_.right) {
            dyn_fixed_detail::add_aligned<'+'>(
                value_,
                rhs.value_,
                dyn_fixed_detail::index_distance(rhs.range_.right, range_.right)
            );
            return *this;
        }
        return *this = (*this + rhs)
                           .resize(range_, overflow_mode::wrap, round_mode::round_to_zero);
    }
    DynUfixed& operator-=(DynUfixed const& rhs);
    DynUfixed& operator*=(DynUfixed const& rhs) {
        dyn_fixed_detail::require_downto(range_);
        dyn_fixed_detail::require_downto(rhs.range_);
        if (size() == 0) {
            return *this;
        }
        return *this = (*this * rhs)
                           .resize(range_, overflow_mode::wrap, round_mode::round_to_zero);
    }
    DynUfixed& operator/=(DynUfixed const& rhs) {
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
    DynUfixed& operator%=(DynUfixed const& rhs) {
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
    DynUfixed& operator+=(T rhs) {
        return add_integer<'+'>(rhs);
    }
    template <NativeInteger T>
    DynUfixed& operator-=(T rhs) {
        return add_integer<'-'>(rhs);
    }
    template <NativeInteger T>
    DynUfixed& operator*=(T rhs) {
        dyn_fixed_detail::require_downto(range_);
        if (dyn_fixed_detail::native_is_negative(rhs) && static_cast<bool>(*this)) {
            throw std::out_of_range(
                "Compound arithmetic does not allow a negative DynUfixed result"
            );
        }
        if (size() != 0) {
            value_ *= dyn_native_operand(rhs);
        }
        return *this;
    }
    template <NativeInteger T>
    DynUfixed& operator/=(T rhs) {
        bool negative = false;
        auto magnitude = dyn_fixed_detail::native_magnitude(rhs, negative);
        if (negative && static_cast<bool>(*this)) {
            throw std::out_of_range(
                "Compound arithmetic does not allow a negative DynUfixed result"
            );
        }
        auto const range = int_downto_range(magnitude.size());
        return *this /= DynUfixed(std::move(magnitude), range);
    }
    template <NativeInteger T>
    DynUfixed& operator%=(T rhs) {
        bool negative = false;
        auto magnitude = dyn_fixed_detail::native_magnitude(rhs, negative);
        auto const range = int_downto_range(magnitude.size());
        return *this %= DynUfixed(std::move(magnitude), range);
    }

    DynUfixed& operator++() {
        *this += 1;
        return *this;
    }
    DynUfixed operator++(int) {
        auto copy = *this;
        ++*this;
        return copy;
    }
    DynUfixed& operator--() {
        *this -= 1;
        return *this;
    }
    DynUfixed operator--(int) {
        auto copy = *this;
        --*this;
        return copy;
    }

  private:
    template <char Op, NativeInteger T>
    DynUfixed& add_integer(T rhs) {
        dyn_fixed_detail::require_downto(range_);
        bool const subtract = (Op == '-') != dyn_fixed_detail::native_is_negative(rhs);
        if (range_.right > 0) {
            bool negative = false;
            auto magnitude = dyn_fixed_detail::native_magnitude(rhs, negative);
            auto const range = int_downto_range(magnitude.size());
            DynUfixed operand(std::move(magnitude), range);
            return subtract ? *this -= operand : *this += operand;
        }
        if (size() == 0) {
            return *this;
        }
        size_t const shift = dyn_fixed_detail::index_distance(0, range_.right);
        if (subtract) {
            bool negative = false;
            dyn_fixed_detail::subtract_aligned_unsigned(
                value_, dyn_fixed_detail::native_magnitude(rhs, negative), shift
            );
        } else {
            dyn_fixed_detail::add_aligned<Op>(value_, dyn_native_operand(rhs), shift);
        }
        return *this;
    }

    void require_same_range(DynUfixed const& rhs) const {
        if (range_ != rhs.range_) {
            throw std::invalid_argument("DynUfixed comparison requires equal ranges");
        }
    }

    friend class DynSfixed;
    friend struct storage_fn;

    Range range_;
    DynUInt value_;
};

template <Range R>
bool operator==(DynUfixed const& lhs, Ufixed<R> const& rhs) {
    return lhs.range() == R && storage(lhs) == DynUInt(storage(rhs));
}

inline DynUnsigned::DynUnsigned(DynUfixed const& source, Range range)
    : value_([&] {
          dyn_fixed_detail::require_downto(source.range());
          return dyn_fixed_detail::convert_unsigned_magnitude(
              storage(source), source.range().right, int_downto_range(range.length())
          );
      }()),
      range_(range) {
    require_downto_operands(range_);
}

inline DynSigned::DynSigned(DynUfixed const& source, Range range)
    : value_([&] {
          dyn_fixed_detail::require_downto(source.range());
          return dyn_fixed_detail::convert_signed_magnitude(
              storage(source), false, source.range().right, int_downto_range(range.length())
          );
      }()),
      range_(range) {
    require_downto_operands(range_);
}

template <Range R>
Unsigned<R>::Unsigned(DynUfixed const& source) {
    require_downto_operands<R>();
    dyn_fixed_detail::require_downto(source.range());
    value_ = UInt<R.length()>(dyn_fixed_detail::convert_unsigned_magnitude(
        storage(source), source.range().right, int_downto_range(R.length())
    ));
}

template <Range R>
Signed<R>::Signed(DynUfixed const& source) {
    require_downto_operands<R>();
    dyn_fixed_detail::require_downto(source.range());
    value_ = SInt<R.length()>(dyn_fixed_detail::convert_signed_magnitude(
        storage(source), false, source.range().right, int_downto_range(R.length())
    ));
}

}  // namespace coconext::types::detail

namespace coconext::types {

using DynUfixed = detail::DynUfixed;

template <>
inline constexpr bool is_fixed<detail::DynUfixed> = true;

}  // namespace coconext::types

template <>
struct std::formatter<coconext::types::detail::DynUfixed> {
    char presentation = 'd';

    constexpr auto parse(std::format_parse_context& ctx) {
        auto it = ctx.begin();
        if (it != ctx.end() && *it != '}') {
            presentation = *it++;
            if (presentation != 'd' && presentation != 'b') {
                throw std::format_error("Invalid format specifier for DynUfixed");
            }
        }
        if (it != ctx.end() && *it != '}') {
            throw std::format_error("Invalid format string");
        }
        return it;
    }

    auto format(
        coconext::types::detail::DynUfixed const& value, std::format_context& ctx
    ) const {
        using namespace coconext::types;
        if (presentation == 'd' && value.range().direction != Direction::DOWNTO) {
            throw std::format_error("Decimal format requires DOWNTO direction");
        }
        std::string body = presentation == 'b'
                             ? detail::dyn_fixed_detail::fixed_binary_string(
                                   detail::storage(value), value.range()
                               )
                             : detail::dyn_fixed_detail::fixed_decimal_string(
                                   detail::storage(value), false, value.range().right
                               );
        return std::format_to(ctx.out(), "DynUfixed{}{{{}}}", value.range(), body);
    }
};

template <>
struct std::hash<coconext::types::detail::DynUfixed> {
    size_t operator()(coconext::types::detail::DynUfixed const& value) const {
        using namespace coconext::types;
        return detail::hash_combine(
            std::string_view(typeid(value).name()),
            value.range(),
            detail::storage(value).to_binary_string()
        );
    }
};

#endif  // COCONEXT_DETAIL_DYN_UFIXED_HPP

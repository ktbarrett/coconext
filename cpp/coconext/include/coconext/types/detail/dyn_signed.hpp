#ifndef COCONEXT_DETAIL_DYN_SIGNED_HPP
#define COCONEXT_DETAIL_DYN_SIGNED_HPP

#include <algorithm>
#include <optional>
#include <string_view>
#include <typeinfo>
#include <utility>

#include <coconext/types/detail/common_math.hpp>
#include <coconext/types/detail/dyn_bigint.hpp>
#include <coconext/types/detail/dyn_unsigned.hpp>

namespace coconext::types::detail {

class DynUnsigned;

class DynSigned {
    template <typename T>
    T to_native_int() const {
        require_numeric_operands(range_);
        return value_.template to_native_integer<T>();
    }

  public:
    explicit DynSigned(Range range) : value_(range.length()), range_(range) {}

    template <bool IsSigned>
    explicit DynSigned(DynInt<IsSigned> val)
        : value_(std::move(val)), range_(int_downto_range(value_.size())) {}

    template <bool IsSigned>
    DynSigned(DynInt<IsSigned> val, Range range) : value_(std::move(val)), range_(range) {
        if (value_.size() != range_.length()) {
            throw std::invalid_argument("Integer storage width does not match its range");
        }
    }

    DynSigned(std::string_view str, Range range)
        : value_(str, range.length()), range_(range) {
        require_downto_operands(range_);
    }

    explicit DynSigned(std::string_view str, size_t width)
        : DynSigned(str, int_downto_range(width)) {}

    Range range() const noexcept { return range_; }
    size_t size() const noexcept { return range_.length(); }

    Bit and_reduce() const { return value_.popcount() == size() ? Bit::_1 : Bit::_0; }

    Bit or_reduce() const { return value_.popcount() != 0 ? Bit::_1 : Bit::_0; }

    Bit xor_reduce() const { return value_.popcount() % 2 == 1 ? Bit::_1 : Bit::_0; }

    std::optional<Vector<Bit>> resolve(ResolveMethod = ResolveMethod::WEAK) const {
        return std::optional<Vector<Bit>>{std::in_place, value_, range_};
    }

    // Construct from a native integer. Range coordinates label bits, not powers of two.
    template <NativeInteger T>
    DynSigned(T v, Range range) : DynSigned(range) {
        require_downto_operands(range_);
        if (size() == 0) {
            throw std::invalid_argument("DynSigned(0) has no integer representation");
        }
        if (!native_value_fits<true>(size(), v)) {
            throw std::overflow_error("value does not fit in Signed width");
        }
        value_ = DynSInt(v, size());
    }

    template <NativeInteger T>
    DynSigned(T v, size_t width) : DynSigned(v, int_downto_range(width)) {}

    // Construct by value. Throws std::out_of_range if the value cannot be represented
    // exactly.
    template <Range R2>
    DynSigned(Unsigned<R2> const& source, Range range)
        : value_(
              dyn_fixed_detail::convert_signed_magnitude(
                  DynUInt(storage(source)), false, 0, int_downto_range(range.length())
              )
          ),
          range_(range) {
        require_downto_operands(range_);
        static_assert(
            R2.direction == Direction::DOWNTO,
            "by-value construction requires a DOWNTO source; a TO range has no numeric "
            "value"
        );
    }

    template <Range R2>
    DynSigned(Signed<R2> const& source, Range range)
        : value_([&] {
              static_assert(
                  R2.direction == Direction::DOWNTO,
                  "by-value construction requires a DOWNTO source; a TO range has no "
                  "numeric value"
              );
              DynSInt const raw(storage(source));
              bool const negative = raw.size() != 0 && raw.is_negative();
              return dyn_fixed_detail::convert_signed_magnitude(
                  dyn_fixed_detail::unsigned_magnitude(raw),
                  negative,
                  0,
                  int_downto_range(range.length())
              );
          }()),
          range_(range) {
        require_downto_operands(range_);
    }

    template <Range R2>
    DynSigned(Ufixed<R2> const& source, Range range)
        : value_(
              dyn_fixed_detail::convert_signed_magnitude(
                  DynUInt(storage(source)),
                  false,
                  R2.right,
                  int_downto_range(range.length())
              )
          ),
          range_(range) {
        require_downto_operands(range_);
        static_assert(
            R2.direction == Direction::DOWNTO,
            "by-value construction requires a DOWNTO source; a TO range has no numeric "
            "value"
        );
    }

    template <Range R2>
    DynSigned(Sfixed<R2> const& source, Range range)
        : value_([&] {
              static_assert(
                  R2.direction == Direction::DOWNTO,
                  "by-value construction requires a DOWNTO source; a TO range has no "
                  "numeric value"
              );
              DynSInt const raw(storage(source));
              bool const negative = raw.size() != 0 && raw.is_negative();
              return dyn_fixed_detail::convert_signed_magnitude(
                  dyn_fixed_detail::unsigned_magnitude(raw),
                  negative,
                  R2.right,
                  int_downto_range(range.length())
              );
          }()),
          range_(range) {
        require_downto_operands(range_);
    }

    DynSigned(DynUnsigned const& source, Range range)
        : value_([&] {
              dyn_fixed_detail::require_downto(source.range());
              return dyn_fixed_detail::convert_signed_magnitude(
                  storage(source), false, 0, int_downto_range(range.length())
              );
          }()),
          range_(range) {
        require_downto_operands(range_);
    }

    DynSigned(DynUfixed const& source, Range range);
    DynSigned(DynSfixed const& source, Range range);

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
        return reinterpreted<DynSigned const&>(*this);
    }

    [[nodiscard]] auto as() && noexcept {
        return reinterpreted<DynSigned>(std::move(*this));
    }

    [[nodiscard]] DynSigned resize(
        Range target,
        overflow_mode overflow = overflow_mode::wrap,
        round_mode = round_mode::truncate
    ) const {
        require_downto_operands(range_, target);
        size_t const width = target.length();
        if (overflow == overflow_mode::wrap) {
            return DynSigned(DynSInt(value_, width), target);
        }
        return DynSigned(value_.saturate_signed(width), target);
    }

    [[nodiscard]] DynSigned resize(
        size_t width,
        overflow_mode overflow = overflow_mode::wrap,
        round_mode rounding = round_mode::truncate
    ) const {
        return resize(int_downto_range(width), overflow, rounding);
    }

    template <auto... Args>
        requires(sizeof...(Args) > 0)
    [[nodiscard]] auto resize(
        overflow_mode overflow = overflow_mode::wrap,
        round_mode rounding = round_mode::truncate
    ) const {
        constexpr Range target = make_int_range<Args...>();
        require_downto_operands<target>();
        return resize(target, overflow, rounding).template as<Signed<target>>();
    }

    [[nodiscard]] auto resize(
        overflow_mode overflow = overflow_mode::wrap,
        round_mode rounding = round_mode::truncate
    ) const& noexcept {
        return auto_resized<DynSigned const&>(*this, overflow, rounding);
    }

    [[nodiscard]] auto resize(
        overflow_mode overflow = overflow_mode::wrap,
        round_mode rounding = round_mode::truncate
    ) && noexcept {
        return auto_resized<DynSigned>(std::move(*this), overflow, rounding);
    }

    [[nodiscard]] auto resize(
        overflow_mode overflow = overflow_mode::wrap,
        round_mode rounding = round_mode::truncate
    ) const&& {
        return auto_resized<DynSigned>(*this, overflow, rounding);
    }

    bool operator==(DynSigned const& rhs) const noexcept {
        return range_ == rhs.range_ && value_ == rhs.value_;
    }

    bool operator<(DynSigned const& rhs) const { return compare_value(rhs) < 0; }

    bool operator<=(DynSigned const& rhs) const { return compare_value(rhs) <= 0; }

    bool operator>(DynSigned const& rhs) const { return compare_value(rhs) > 0; }

    bool operator>=(DynSigned const& rhs) const { return compare_value(rhs) >= 0; }

    explicit operator bool() const noexcept { return value_.popcount() != 0; }

    explicit operator long long() const { return to_native_int<long long>(); }

    template <NativeInteger ShiftType>
    DynSigned operator<<(ShiftType const& amount) const {
        DynSigned result(*this);
        result <<= amount;
        return result;
    }

    template <NativeInteger ShiftType>
    DynSigned operator>>(ShiftType const& amount) const {
        DynSigned result(*this);
        result >>= amount;
        return result;
    }

    template <NativeInteger ShiftType>
    DynSigned& operator<<=(ShiftType const& amount) {
        require_numeric_operands(range_);
        value_ <<= detail::normalize_shift_amount(amount, size());
        return *this;
    }

    template <NativeInteger ShiftType>
    DynSigned& operator>>=(ShiftType const& amount) {
        require_numeric_operands(range_);
        value_ >>= detail::normalize_shift_amount(amount, size());
        return *this;
    }

    auto operator+() const {
        require_downto_operands(range_);
        return *this;
    }

    auto operator-() const {
        require_downto_operands(range_);
        return DynSigned(-value_);
    }

    auto operator+(DynSigned const& rhs) const {
        require_downto_operands(range_, rhs.range_);
        return DynSigned(value_ + rhs.value_);
    }

    auto operator-(DynSigned const& rhs) const {
        require_downto_operands(range_, rhs.range_);
        return DynSigned(value_ - rhs.value_);
    }

    auto operator*(DynSigned const& rhs) const {
        require_downto_operands(range_, rhs.range_);
        return DynSigned(value_ * rhs.value_);
    }

    auto operator/(DynSigned const& rhs) const {
        require_downto_operands(range_, rhs.range_);
        if (!static_cast<bool>(rhs)) {
            throw std::domain_error("Division by zero");
        }
        return DynSigned(value_ / rhs.value_);
    }

    auto operator%(DynSigned const& rhs) const {
        require_downto_operands(range_, rhs.range_);
        if (!static_cast<bool>(rhs)) {
            throw std::domain_error("Division by zero");
        }
        return DynSigned(value_ % rhs.value_, rhs.range_);
    }

    auto operator+=(DynSigned const& rhs) {
        require_downto_operands(range_, rhs.range_);
        value_ = DynSInt(value_ + rhs.value_, size());
        return *this;
    }

    auto operator-=(DynSigned const& rhs) {
        require_downto_operands(range_, rhs.range_);
        value_ = DynSInt(value_ - rhs.value_, size());
        return *this;
    }

    auto operator*=(DynSigned const& rhs) {
        require_downto_operands(range_, rhs.range_);
        value_ = DynSInt(value_ * rhs.value_, size());
        return *this;
    }

    auto operator/=(DynSigned const& rhs) {
        require_downto_operands(range_, rhs.range_);
        if (!static_cast<bool>(rhs)) {
            throw std::domain_error("Division by zero");
        }

        value_ = DynSInt(value_ / rhs.value_, size());
        return *this;
    }

    auto operator%=(DynSigned const& rhs) {
        require_downto_operands(range_, rhs.range_);
        if (!static_cast<bool>(rhs)) {
            throw std::domain_error("Division by zero");
        }

        value_ = DynSInt(value_ % rhs.value_, size());
        return *this;
    }

    template <NativeInteger T>
    auto operator+=(T const& rhs) {
        *this += DynSigned(rhs, std::numeric_limits<T>::digits);
        return *this;
    }

    template <NativeInteger T>
    auto operator-=(T const& rhs) {
        *this -= DynSigned(rhs, std::numeric_limits<T>::digits);
        return *this;
    }

    template <NativeInteger T>
    auto operator*=(T const& rhs) {
        *this *= DynSigned(rhs, std::numeric_limits<T>::digits);
        return *this;
    }

    template <NativeInteger T>
    auto operator/=(T const& rhs) {
        *this /= DynSigned(rhs, std::numeric_limits<T>::digits);
        return *this;
    }

    template <NativeInteger T>
    auto operator%=(T const& rhs) {
        *this %= DynSigned(rhs, std::numeric_limits<T>::digits);
        return *this;
    }

    DynSigned rem(DynSigned const& rhs) const { return *this % rhs; }

    DynSigned mod(DynSigned const& rhs) const {
        require_downto_operands(range_, rhs.range_);
        if (!static_cast<bool>(rhs)) {
            throw std::domain_error("Division by zero");
        }
        return DynSigned(value_.mod(storage(rhs)), rhs.range());
    }

    auto begin() noexcept { return value_.begin(); }
    auto begin() const noexcept { return value_.begin(); }
    auto end() noexcept { return value_.end(); }
    auto end() const noexcept { return value_.end(); }
    auto rbegin() noexcept { return value_.rbegin(); }
    auto rbegin() const noexcept { return value_.rbegin(); }
    auto rend() noexcept { return value_.rend(); }
    auto rend() const noexcept { return value_.rend(); }

    DynSigned& inplace_not() & {
        value_.inplace_not();
        return *this;
    }

    DynSigned&& inplace_not() && {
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
        auto const offset = range_.offset_of(index);
        if (!offset) {
            throw std::out_of_range("DynSigned index out of bounds");
        }
        return value_[size() - 1 - *offset];
    }

    auto operator[](Range::value_type index) const {
        auto const offset = range_.offset_of(index);
        if (!offset) {
            throw std::out_of_range("DynSigned index out of bounds");
        }
        return value_[size() - 1 - *offset];
    }

    bool index(Range::value_type index) const { return static_cast<bool>((*this)[index]); }

    friend DynSigned& operator+=(DynSigned& lhs, DynUnsigned const& rhs);
    friend DynSigned& operator-=(DynSigned& lhs, DynUnsigned const& rhs);
    friend DynSigned& operator*=(DynSigned& lhs, DynUnsigned const& rhs);
    friend DynSigned& operator/=(DynSigned& lhs, DynUnsigned const& rhs);
    friend DynSigned& operator%=(DynSigned& lhs, DynUnsigned const& rhs);

  private:
    int compare_value(DynSigned const& rhs) const {
        require_downto_operands(range_, rhs.range_);
        size_t const compare_width = std::max(size(), rhs.size());
        auto lhs_value = DynSInt(value_, compare_width);
        auto rhs_value = DynSInt(rhs.value_, compare_width);
        return lhs_value < rhs_value ? -1 : rhs_value < lhs_value ? 1 : 0;
    }

    friend struct storage_fn;
    DynSInt value_;
    Range range_;
};

template <Range R>
bool operator==(DynSigned const& lhs, Signed<R> const& rhs) {
    return lhs.range() == R && storage(lhs) == DynSInt(storage(rhs));
}

inline DynUnsigned::DynUnsigned(DynSigned const& source, Range range)
    : value_([&] {
          dyn_fixed_detail::require_downto(source.range());
          auto const& raw = storage(source);
          if (raw.size() != 0 && raw.is_negative()) {
              throw std::out_of_range("negative value in DynUnsigned construction");
          }
          return dyn_fixed_detail::convert_unsigned_magnitude(
              raw.logical_bits(), 0, int_downto_range(range.length())
          );
      }()),
      range_(range) {
    require_downto_operands(range_);
}

template <Range R>
Unsigned<R>::Unsigned(DynSigned const& source) {
    require_downto_operands<R>();
    dyn_fixed_detail::require_downto(source.range());
    auto const& raw = storage(source);
    if (raw.size() != 0 && raw.is_negative()) {
        throw std::out_of_range("negative value in Unsigned construction");
    }
    value_ = UInt<R.length()>(dyn_fixed_detail::convert_unsigned_magnitude(
        raw.logical_bits(), 0, int_downto_range(R.length())
    ));
}

template <Range R>
Signed<R>::Signed(DynSigned const& source) {
    require_downto_operands<R>();
    dyn_fixed_detail::require_downto(source.range());
    auto const& raw = storage(source);
    bool const negative = raw.size() != 0 && raw.is_negative();
    value_ = SInt<R.length()>(dyn_fixed_detail::convert_signed_magnitude(
        dyn_fixed_detail::unsigned_magnitude(raw), negative, 0, int_downto_range(R.length())
    ));
}

template <Range R>
template <typename SourceWrapper>
    requires std::same_as<std::remove_cvref_t<SourceWrapper>, DynSigned>
Signed<R>::Signed(detail::auto_resized<SourceWrapper>&& wrapper) {
    auto [src, ovf, rnd] = std::move(wrapper).consume();
    *this = src.template resize<R>(ovf, rnd);
}

template <Range R>
Ufixed<R>::Ufixed(DynSigned const& source) {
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
    value_ = UInt<R.length()>(
        dyn_fixed_detail::convert_unsigned_magnitude(raw.logical_bits(), 0, R)
    );
}

template <Range R>
Sfixed<R>::Sfixed(DynSigned const& source) {
    static_assert(
        R.direction == Direction::DOWNTO,
        "by-value construction requires a DOWNTO destination; a TO range has no numeric "
        "value"
    );
    dyn_fixed_detail::require_downto(source.range());
    auto const& raw = storage(source);
    bool const negative = raw.size() != 0 && raw.is_negative();
    value_ = SInt<R.length()>(dyn_fixed_detail::convert_signed_magnitude(
        dyn_fixed_detail::unsigned_magnitude(raw), negative, 0, R
    ));
}

// DynUnsigned Unary operators
inline DynSigned operator+(DynUnsigned const& lhs) {
    require_downto_operands(lhs.range());
    return DynSigned(DynSInt(storage(lhs), lhs.size() + 1));
}

inline DynSigned operator-(DynUnsigned const& lhs) {
    require_downto_operands(lhs.range());
    return DynSigned(-storage(lhs));
}

// DynUnsigned operator-
inline DynSigned operator-(DynUnsigned const& lhs, DynUnsigned const& rhs) {
    require_downto_operands(lhs.range(), rhs.range());
    return DynSigned(storage(lhs) - storage(rhs));
}

// DynUnsigned X DynSigned binary operators
inline DynSigned operator+(DynUnsigned const& lhs, DynSigned const& rhs) {
    return (+lhs) + rhs;
}

inline DynSigned operator-(DynUnsigned const& lhs, DynSigned const& rhs) {
    return (+lhs) - rhs;
}

inline DynSigned operator*(DynUnsigned const& lhs, DynSigned const& rhs) {
    return (+lhs) * rhs;
}

inline DynSigned operator/(DynUnsigned const& lhs, DynSigned const& rhs) {
    return (+lhs) / rhs;
}

inline DynSigned operator%(DynUnsigned const& lhs, DynSigned const& rhs) {
    return (+lhs) % rhs;
}

// DynSigned X DynUnsigned binary operators
inline DynSigned operator+(DynSigned const& lhs, DynUnsigned const& rhs) {
    return lhs + (+rhs);
}

inline DynSigned operator-(DynSigned const& lhs, DynUnsigned const& rhs) {
    return lhs - (+rhs);
}

inline DynSigned operator*(DynSigned const& lhs, DynUnsigned const& rhs) {
    return lhs * (+rhs);
}

inline DynSigned operator/(DynSigned const& lhs, DynUnsigned const& rhs) {
    return lhs / (+rhs);
}

inline DynSigned operator%(DynSigned const& lhs, DynUnsigned const& rhs) {
    return lhs % (+rhs);
}

// DynUnsigned X DynSigned compound operators
inline DynUnsigned& operator+=(DynUnsigned& lhs, DynSigned const& rhs) {
    require_downto_operands(lhs.range(), rhs.range());
    auto result = DynSInt(storage(lhs), lhs.size()) + storage(rhs);
    lhs.value_ = DynUInt(result, lhs.size());
    return lhs;
}

inline DynUnsigned& operator-=(DynUnsigned& lhs, DynSigned const& rhs) {
    require_downto_operands(lhs.range(), rhs.range());
    auto result = DynSInt(storage(lhs), lhs.size()) - storage(rhs);
    lhs.value_ = DynUInt(result, lhs.size());
    return lhs;
}

inline DynUnsigned& operator*=(DynUnsigned& lhs, DynSigned const& rhs) {
    require_downto_operands(lhs.range(), rhs.range());
    auto result = DynSInt(storage(lhs), lhs.size()) * storage(rhs);
    lhs.value_ = DynUInt(result, lhs.size());
    return lhs;
}

inline DynUnsigned& operator/=(DynUnsigned& lhs, DynSigned const& rhs) {
    require_downto_operands(lhs.range(), rhs.range());
    if (!static_cast<bool>(rhs)) {
        throw std::domain_error("Division by zero");
    }

    size_t safe_width = std::max(lhs.size() + 1, rhs.size());
    auto lhs_positive = DynSInt(storage(lhs), safe_width);

    auto quotient = lhs_positive / storage(rhs);
    lhs.value_ = DynUInt(quotient, lhs.size());

    return lhs;
}

inline DynUnsigned& operator%=(DynUnsigned& lhs, DynSigned const& rhs) {
    require_downto_operands(lhs.range(), rhs.range());
    if (!static_cast<bool>(rhs)) {
        throw std::domain_error("Division by zero");
    }

    size_t safe_width = std::max(lhs.size() + 1, rhs.size());
    auto lhs_positive = DynSInt(storage(lhs), safe_width);

    auto remainder = lhs_positive % storage(rhs);
    lhs.value_ = DynUInt(remainder, lhs.size());

    return lhs;
}

// DynSigned X DynUnsigned compound operators
inline DynSigned& operator+=(DynSigned& lhs, DynUnsigned const& rhs) {
    require_downto_operands(lhs.range(), rhs.range());
    auto rhs_positive = DynSInt(storage(rhs), rhs.size() + 1);
    auto result = storage(lhs) + rhs_positive;
    lhs.value_ = DynSInt(result, lhs.size());
    return lhs;
}

inline DynSigned& operator-=(DynSigned& lhs, DynUnsigned const& rhs) {
    require_downto_operands(lhs.range(), rhs.range());
    auto rhs_positive = DynSInt(storage(rhs), rhs.size() + 1);
    auto result = storage(lhs) - rhs_positive;
    lhs.value_ = DynSInt(result, lhs.size());
    return lhs;
}

inline DynSigned& operator*=(DynSigned& lhs, DynUnsigned const& rhs) {
    require_downto_operands(lhs.range(), rhs.range());
    auto rhs_positive = DynSInt(storage(rhs), rhs.size() + 1);
    auto result = storage(lhs) * rhs_positive;
    lhs.value_ = DynSInt(result, lhs.size());
    return lhs;
}

inline DynSigned& operator/=(DynSigned& lhs, DynUnsigned const& rhs) {
    require_downto_operands(lhs.range(), rhs.range());
    if (!static_cast<bool>(rhs)) {
        throw std::domain_error("Division by zero");
    }

    size_t safe_width = std::max(lhs.size() + 1, rhs.size());
    auto lhs_ext = DynSInt(storage(lhs), safe_width);
    auto rhs_positive = DynSInt(storage(rhs), rhs.size() + 1);

    auto quotient = lhs_ext / rhs_positive;
    lhs.value_ = DynSInt(quotient, lhs.size());

    return lhs;
}

inline DynSigned& operator%=(DynSigned& lhs, DynUnsigned const& rhs) {
    require_downto_operands(lhs.range(), rhs.range());
    if (!static_cast<bool>(rhs)) {
        throw std::domain_error("Division by zero");
    }

    size_t safe_width = std::max(lhs.size(), rhs.size()) + 1;

    auto lhs_ext = DynSInt(storage(lhs), safe_width);
    auto rhs_positive = DynSInt(storage(rhs), safe_width);

    auto remainder = lhs_ext % rhs_positive;
    lhs.value_ = DynSInt(remainder, lhs.size());

    return lhs;
}

}  // namespace coconext::types::detail

namespace coconext::types {

using DynSigned = detail::DynSigned;

}  // namespace coconext::types

template <>
struct std::hash<coconext::types::detail::DynSigned> {
    size_t operator()(coconext::types::detail::DynSigned const& value) const {
        using namespace coconext::types;
        return detail::hash_combine(
            std::string_view(typeid(value).name()),
            value.range(),
            detail::storage(value).to_binary_string()
        );
    }
};

#endif  // COCONEXT_DETAIL_DYN_SIGNED_HPP

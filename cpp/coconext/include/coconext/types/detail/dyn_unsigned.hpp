#ifndef COCONEXT_DETAIL_DYN_UNSIGNED_HPP
#define COCONEXT_DETAIL_DYN_UNSIGNED_HPP

#include <algorithm>
#include <cstddef>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <typeinfo>
#include <utility>

#include <coconext/types/detail/common_math.hpp>
#include <coconext/types/detail/concepts.hpp>
#include <coconext/types/detail/dyn_bigint.hpp>
#include <coconext/types/detail/dyn_fixed_base.hpp>
#include <coconext/types/detail/hash.hpp>
#include <coconext/types/detail/logic_array_ops.hpp>
#include <coconext/types/detail/sfixed.hpp>
#include <coconext/types/detail/signed.hpp>
#include <coconext/types/detail/ufixed.hpp>
#include <coconext/types/detail/unsigned.hpp>
#include <coconext/types/range.hpp>

namespace coconext::types::detail {

class DynSigned;

class DynUnsigned {
    template <typename T>
    T to_native_int() const {
        require_numeric_operands(range_);
        return value_.template to_native_integer<T>();
    }

  public:
    explicit DynUnsigned(Range range) : value_(range.length()), range_(range) {}

    template <bool IsSigned>
    explicit DynUnsigned(DynInt<IsSigned> val)
        : value_(std::move(val)), range_(int_downto_range(value_.size())) {}

    template <bool IsSigned>
    DynUnsigned(DynInt<IsSigned> val, Range range) : value_(std::move(val)), range_(range) {
        if (value_.size() != range_.length()) {
            throw std::invalid_argument("Integer storage width does not match its range");
        }
    }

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
    DynUnsigned(T v, Range range) : DynUnsigned(range) {
        require_downto_operands(range_);
        if (size() == 0) {
            throw std::invalid_argument("DynUnsigned(0) has no integer representation");
        }
        if (!native_value_fits<false>(size(), v)) {
            throw std::overflow_error("value does not fit in Unsigned width");
        }
        value_ = DynUInt(v, size());
    }

    template <NativeInteger T>
    DynUnsigned(T v, size_t width) : DynUnsigned(v, int_downto_range(width)) {}

    // Construct by value. Throws std::out_of_range if the value cannot be represented
    // exactly.
    template <Range R2>
    DynUnsigned(Unsigned<R2> const& source, Range range)
        : value_(
              dyn_fixed_detail::convert_unsigned_magnitude(
                  DynUInt(storage(source)), 0, int_downto_range(range.length())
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
    DynUnsigned(Signed<R2> const& source, Range range)
        : value_([&] {
              static_assert(
                  R2.direction == Direction::DOWNTO,
                  "by-value construction requires a DOWNTO source; a TO range has no "
                  "numeric value"
              );
              auto const& raw = storage(source);
              if constexpr (R2.length() > 0) {
                  if (raw.is_negative()) {
                      throw std::out_of_range("negative value in DynUnsigned construction");
                  }
              }
              return dyn_fixed_detail::convert_unsigned_magnitude(
                  DynUInt(raw.logical_bits()), 0, int_downto_range(range.length())
              );
          }()),
          range_(range) {
        require_downto_operands(range_);
    }

    template <Range R2>
    DynUnsigned(Ufixed<R2> const& source, Range range)
        : value_(
              dyn_fixed_detail::convert_unsigned_magnitude(
                  DynUInt(storage(source)), R2.right, int_downto_range(range.length())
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
    DynUnsigned(Sfixed<R2> const& source, Range range)
        : value_([&] {
              static_assert(
                  R2.direction == Direction::DOWNTO,
                  "by-value construction requires a DOWNTO source; a TO range has no "
                  "numeric value"
              );
              auto const& raw = storage(source);
              if constexpr (R2.length() > 0) {
                  if (raw.is_negative()) {
                      throw std::out_of_range("negative value in DynUnsigned construction");
                  }
              }
              return dyn_fixed_detail::convert_unsigned_magnitude(
                  DynUInt(raw.logical_bits()), R2.right, int_downto_range(range.length())
              );
          }()),
          range_(range) {
        require_downto_operands(range_);
    }

    DynUnsigned(DynSigned const& source, Range range);
    DynUnsigned(DynUfixed const& source, Range range);
    DynUnsigned(DynSfixed const& source, Range range);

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
        return reinterpreted<DynUnsigned const&>(*this);
    }

    [[nodiscard]] auto as() && noexcept {
        return reinterpreted<DynUnsigned>(std::move(*this));
    }

    [[nodiscard]] DynUnsigned resize(
        Range target,
        overflow_mode overflow = overflow_mode::wrap,
        round_mode = round_mode::truncate
    ) const {
        require_downto_operands(range_, target);
        size_t const width = target.length();
        if (overflow == overflow_mode::wrap) {
            return DynUnsigned(DynUInt(value_, width), target);
        }
        return DynUnsigned(value_.saturate_unsigned(width), target);
    }

    [[nodiscard]] DynUnsigned resize(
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
        return resize(target, overflow, rounding).template as<Unsigned<target>>();
    }

    [[nodiscard]] auto resize(
        overflow_mode overflow = overflow_mode::wrap,
        round_mode rounding = round_mode::truncate
    ) const& noexcept {
        return auto_resized<DynUnsigned const&>(*this, overflow, rounding);
    }

    [[nodiscard]] auto resize(
        overflow_mode overflow = overflow_mode::wrap,
        round_mode rounding = round_mode::truncate
    ) && noexcept {
        return auto_resized<DynUnsigned>(std::move(*this), overflow, rounding);
    }

    [[nodiscard]] auto resize(
        overflow_mode overflow = overflow_mode::wrap,
        round_mode rounding = round_mode::truncate
    ) const&& {
        return auto_resized<DynUnsigned>(*this, overflow, rounding);
    }

    bool operator==(DynUnsigned const& rhs) const noexcept {
        return range_ == rhs.range_ && value_ == rhs.value_;
    }

    bool operator<(DynUnsigned const& rhs) const { return compare_value(rhs) < 0; }

    bool operator<=(DynUnsigned const& rhs) const { return compare_value(rhs) <= 0; }

    bool operator>(DynUnsigned const& rhs) const { return compare_value(rhs) > 0; }

    bool operator>=(DynUnsigned const& rhs) const { return compare_value(rhs) >= 0; }

    explicit operator bool() const noexcept { return value_.popcount() != 0; }

    explicit operator long long() const { return to_native_int<long long>(); }
    explicit operator unsigned long long() const {
        return to_native_int<unsigned long long>();
    }

    template <NativeInteger ShiftType>
    DynUnsigned operator<<(ShiftType const& amount) const {
        DynUnsigned result(*this);
        result <<= amount;
        return result;
    }

    template <NativeInteger ShiftType>
    DynUnsigned operator>>(ShiftType const& amount) const {
        DynUnsigned result(*this);
        result >>= amount;
        return result;
    }

    template <NativeInteger ShiftType>
    DynUnsigned& operator<<=(ShiftType const& amount) {
        require_numeric_operands(range_);
        value_ <<= detail::normalize_shift_amount(amount, size());
        return *this;
    }

    template <NativeInteger ShiftType>
    DynUnsigned& operator>>=(ShiftType const& amount) {
        require_numeric_operands(range_);
        value_ >>= detail::normalize_shift_amount(amount, size());
        return *this;
    }

    auto operator+(DynUnsigned const& rhs) const {
        require_downto_operands(range_, rhs.range_);
        return DynUnsigned(value_ + rhs.value_);
    }

    auto operator*(DynUnsigned const& rhs) const {
        require_downto_operands(range_, rhs.range_);
        return DynUnsigned(value_ * rhs.value_);
    }

    auto operator/(DynUnsigned const& rhs) const {
        require_downto_operands(range_, rhs.range_);
        if (!static_cast<bool>(rhs)) {
            throw std::domain_error("Division by zero");
        }
        return DynUnsigned(value_ / rhs.value_);
    }

    auto operator%(DynUnsigned const& rhs) const {
        require_downto_operands(range_, rhs.range_);
        if (!static_cast<bool>(rhs)) {
            throw std::domain_error("Division by zero");
        }
        return DynUnsigned(value_ % rhs.value_, rhs.range_);
    }

    DynUnsigned& operator+=(DynUnsigned const& rhs) {
        require_downto_operands(range_, rhs.range_);
        value_ += rhs.value_;
        return *this;
    }

    DynUnsigned& operator-=(DynUnsigned const& rhs) {
        require_downto_operands(range_, rhs.range_);
        value_ -= rhs.value_;
        return *this;
    }

    DynUnsigned& operator*=(DynUnsigned const& rhs) {
        require_downto_operands(range_, rhs.range_);
        value_ *= rhs.value_;
        return *this;
    }

    DynUnsigned& operator/=(DynUnsigned const& rhs) {
        require_downto_operands(range_, rhs.range_);
        if (!static_cast<bool>(rhs)) {
            throw std::domain_error("Division by zero");
        }
        value_ /= rhs.value_;
        return *this;
    }

    DynUnsigned& operator%=(DynUnsigned const& rhs) {
        require_downto_operands(range_, rhs.range_);
        if (!static_cast<bool>(rhs)) {
            throw std::domain_error("Division by zero");
        }
        value_ %= rhs.value_;
        return *this;
    }

    template <NativeInteger T>
    DynUnsigned& operator+=(T const& rhs) {
        require_downto_operands(range_);
        value_ += dyn_native_operand(rhs);
        return *this;
    }

    template <NativeInteger T>
    DynUnsigned& operator-=(T const& rhs) {
        require_downto_operands(range_);
        value_ -= dyn_native_operand(rhs);
        return *this;
    }

    template <NativeInteger T>
    DynUnsigned& operator*=(T const& rhs) {
        require_downto_operands(range_);
        value_ *= dyn_native_operand(rhs);
        return *this;
    }

    template <NativeInteger T>
    DynUnsigned& operator/=(T const& rhs) {
        require_downto_operands(range_);
        value_ /= dyn_native_operand(rhs);
        return *this;
    }

    template <NativeInteger T>
    DynUnsigned& operator%=(T const& rhs) {
        require_downto_operands(range_);
        value_ %= dyn_native_operand(rhs);
        return *this;
    }

    DynUnsigned& operator++() {
        *this += 1;
        return *this;
    }
    DynUnsigned operator++(int) {
        auto copy = *this;
        ++*this;
        return copy;
    }
    DynUnsigned& operator--() {
        *this -= 1;
        return *this;
    }
    DynUnsigned operator--(int) {
        auto copy = *this;
        --*this;
        return copy;
    }

    friend DynUnsigned& operator+=(DynUnsigned& lhs, DynSigned const& rhs);
    friend DynUnsigned& operator-=(DynUnsigned& lhs, DynSigned const& rhs);
    friend DynUnsigned& operator*=(DynUnsigned& lhs, DynSigned const& rhs);
    friend DynUnsigned& operator/=(DynUnsigned& lhs, DynSigned const& rhs);
    friend DynUnsigned& operator%=(DynUnsigned& lhs, DynSigned const& rhs);

    auto begin() noexcept { return value_.begin(); }
    auto begin() const noexcept { return value_.begin(); }
    auto end() noexcept { return value_.end(); }
    auto end() const noexcept { return value_.end(); }
    auto rbegin() noexcept { return value_.rbegin(); }
    auto rbegin() const noexcept { return value_.rbegin(); }
    auto rend() noexcept { return value_.rend(); }
    auto rend() const noexcept { return value_.rend(); }

    DynUnsigned& inplace_not() & {
        value_.inplace_not();
        return *this;
    }

    DynUnsigned&& inplace_not() && {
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
            throw std::out_of_range("DynUnsigned index out of bounds");
        }
        return value_[size() - 1 - *offset];
    }

    auto operator[](Range::value_type index) const {
        auto const offset = range_.offset_of(index);
        if (!offset) {
            throw std::out_of_range("DynUnsigned index out of bounds");
        }
        return value_[size() - 1 - *offset];
    }

    bool index(Range::value_type index) const { return static_cast<bool>((*this)[index]); }

  private:
    int compare_value(DynUnsigned const& rhs) const {
        require_downto_operands(range_, rhs.range_);
        size_t const compare_width = std::max(size(), rhs.size());
        auto lhs_value = DynUInt(value_, compare_width);
        auto rhs_value = DynUInt(rhs.value_, compare_width);
        return lhs_value < rhs_value ? -1 : rhs_value < lhs_value ? 1 : 0;
    }

    friend struct storage_fn;
    DynUInt value_;
    Range range_;
};

template <Range R>
bool operator==(DynUnsigned const& lhs, Unsigned<R> const& rhs) {
    return lhs.range() == R && storage(lhs) == DynUInt(storage(rhs));
}

template <Range R>
Unsigned<R>::Unsigned(DynUnsigned const& source) {
    require_downto_operands<R>();
    dyn_fixed_detail::require_downto(source.range());
    value_ = UInt<R.length()>(dyn_fixed_detail::convert_unsigned_magnitude(
        storage(source), 0, int_downto_range(R.length())
    ));
}

template <Range R>
template <typename SourceWrapper>
    requires std::same_as<std::remove_cvref_t<SourceWrapper>, DynUnsigned>
Unsigned<R>::Unsigned(detail::auto_resized<SourceWrapper>&& wrapper) {
    auto [src, ovf, rnd] = std::move(wrapper).consume();
    *this = src.template resize<R>(ovf, rnd);
}

template <Range R>
Signed<R>::Signed(DynUnsigned const& source) {
    require_downto_operands<R>();
    dyn_fixed_detail::require_downto(source.range());
    value_ = SInt<R.length()>(dyn_fixed_detail::convert_signed_magnitude(
        storage(source), false, 0, int_downto_range(R.length())
    ));
}

template <Range R>
Ufixed<R>::Ufixed(DynUnsigned const& source) {
    static_assert(
        R.direction == Direction::DOWNTO,
        "by-value construction requires a DOWNTO destination; a TO range has no numeric "
        "value"
    );
    dyn_fixed_detail::require_downto(source.range());
    value_ = UInt<R.length()>(
        dyn_fixed_detail::convert_unsigned_magnitude(storage(source), 0, R)
    );
}

template <Range R>
Sfixed<R>::Sfixed(DynUnsigned const& source) {
    static_assert(
        R.direction == Direction::DOWNTO,
        "by-value construction requires a DOWNTO destination; a TO range has no numeric "
        "value"
    );
    dyn_fixed_detail::require_downto(source.range());
    value_ = SInt<R.length()>(
        dyn_fixed_detail::convert_signed_magnitude(storage(source), false, 0, R)
    );
}

}  // namespace coconext::types::detail

namespace coconext::types {

using DynUnsigned = detail::DynUnsigned;

}  // namespace coconext::types

template <>
struct std::hash<coconext::types::detail::DynUnsigned> {
    size_t operator()(coconext::types::detail::DynUnsigned const& value) const {
        using namespace coconext::types;
        return detail::hash_combine(
            std::string_view(typeid(value).name()),
            value.range(),
            detail::storage(value).to_binary_string()
        );
    }
};

#endif  // COCONEXT_DETAIL_DYN_UNSIGNED_HPP

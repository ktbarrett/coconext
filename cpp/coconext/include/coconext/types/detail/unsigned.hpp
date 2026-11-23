#ifndef COCONEXT_DETAIL_UNSIGNED_HPP
#define COCONEXT_DETAIL_UNSIGNED_HPP

#include <concepts>
#include <cstddef>
#include <format>
#include <functional>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <typeinfo>

#include <coconext/types/detail/bigint.hpp>
#include <coconext/types/detail/common_math.hpp>
#include <coconext/types/detail/concepts.hpp>
#include <coconext/types/detail/hash.hpp>
#include <coconext/types/detail/logic_array_ops.hpp>
#include <coconext/types/range.hpp>

namespace coconext::types {

namespace detail {

template <Range R>
class Signed;

template <Range R>
class Ufixed;

template <Range R>
class Sfixed;

class DynUnsigned;
class DynSigned;
class DynUfixed;
class DynSfixed;

template <Range R>
class Unsigned {
    static_assert(R.length() >= 0, "Unsigned width must not be negative");

    template <typename T>
    constexpr T to_native_int() const {
        require_downto_operands<R>();
        return value_.template to_native_integer<T>();
    }

  public:
    static constexpr Range static_range = R;
    static constexpr Range range() noexcept { return R; }
    static constexpr size_t size() noexcept { return R.length(); }

    constexpr Unsigned& inplace_not() & {
        value_ = ~value_;
        return *this;
    }

    constexpr Unsigned&& inplace_not() && {
        inplace_not();
        return std::move(*this);
    }

    constexpr std::optional<Range::value_type> index_of(Bit const& v) const {
        auto const it = std::ranges::find(*this, v);
        if (it == end()) {
            return std::nullopt;
        }
        return range()[static_cast<size_t>(std::ranges::distance(begin(), it))];
    }

    constexpr std::optional<Range::value_type> rindex_of(Bit const& v) const {
        auto const it = std::find(rbegin(), rend(), v);
        if (it == rend()) {
            return std::nullopt;
        }
        return range()
            [size() - 1 - static_cast<size_t>(std::ranges::distance(rbegin(), it))];
    }

    constexpr Bit and_reduce() const {
        return value_.popcount() == size() ? Bit::_1 : Bit::_0;
    }

    constexpr Bit or_reduce() const { return value_.popcount() != 0 ? Bit::_1 : Bit::_0; }

    constexpr Bit xor_reduce() const {
        return value_.popcount() % 2 == 1 ? Bit::_1 : Bit::_0;
    }

    constexpr std::optional<Array<Bit, R>> resolve(
        ResolveMethod = ResolveMethod::WEAK
    ) const {
        return std::optional<Array<Bit, R>>{std::in_place, value_};
    }

    // Allow different-width Unsigned instantiations to read our private value_
    // (required for resize and cross-width Unsigned constructor).
    template <Range R2>
    friend class Unsigned;

    constexpr Unsigned() noexcept = default;

    template <bool IsSigned>
    explicit constexpr Unsigned(Int<R.length(), IsSigned> const& val) : value_(val) {}

    // Construct from a native integer. Throws std::out_of_range if the value is
    // negative or does not fit in R.length() bits.
    template <NativeInteger T>
    explicit constexpr Unsigned(T v) {
        require_downto_operands<R>();
        static_assert(
            R.length() > 0, "Unsigned<0> has no integer representation; use Unsigned<0>{}"
        );
        if (!native_value_fits<R.length(), false>(v)) {
            throw std::out_of_range("value does not fit in Unsigned width");
        }
        value_ = v;
    }

    // Construct by value. Throws std::out_of_range if the value cannot be represented
    // exactly.
    template <Range R2>
    explicit constexpr Unsigned(Unsigned<R2> const& source) {
        require_downto_operands<R>();
        static_assert(
            R2.direction == Direction::DOWNTO,
            "by-value construction requires a DOWNTO source; a TO range has no numeric "
            "value"
        );
        if constexpr (R.length() >= R2.length()) {
            value_ = UInt<R.length()>(source.value_);
        } else if (source.value_ <= UInt<R2.length()>(~UInt<R.length()>{})) {
            value_ = UInt<R.length()>(source.value_);
        } else {
            throw std::out_of_range("value does not fit in Unsigned width");
        }
    }

    template <Range R2>
    explicit constexpr Unsigned(Signed<R2> const& source) {
        require_downto_operands<R>();
        static_assert(
            R2.direction == Direction::DOWNTO,
            "by-value construction requires a DOWNTO source; a TO range has no numeric "
            "value"
        );
        auto const& raw = storage(source);
        if constexpr (R2.length() > 0) {
            if (raw.is_negative()) {
                throw std::out_of_range("negative value in Unsigned construction");
            }
        }
        *this = Unsigned(Unsigned<R2>(raw.logical_bits()));
    }

    template <Range R2>
    explicit constexpr Unsigned(Ufixed<R2> const& source);

    template <Range R2>
    explicit constexpr Unsigned(Sfixed<R2> const& source);

    explicit Unsigned(DynUnsigned const& source);
    explicit Unsigned(DynSigned const& source);
    explicit Unsigned(DynUfixed const& source);
    explicit Unsigned(DynSfixed const& source);

    template <HasStaticStorage Target>
    [[nodiscard]] constexpr Target as() const& noexcept {
        static_assert(
            Target::static_range.length() == R.length(), "as() requires equal widths."
        );
        return Target(value_);
    }

    template <HasDynamicStorage Target>
    [[nodiscard]] Target as() const& {
        return Target(DynInt(value_), R);
    }

    [[nodiscard]] constexpr auto as() const& noexcept {
        return reinterpreted<Unsigned const&>(*this);
    }

    [[nodiscard]] constexpr auto as() && noexcept {
        return reinterpreted<Unsigned>(std::move(*this));
    }

    template <auto... Args>
        requires(sizeof...(Args) > 0)
    [[nodiscard]] constexpr auto resize(
        overflow_mode ovf = overflow_mode::wrap, round_mode rnd = round_mode::truncate
    ) const {
        return Unsigned<make_int_range<Args...>()>(resize(ovf, rnd));
    }

    [[nodiscard]] constexpr auto resize(
        overflow_mode ovf = overflow_mode::wrap, round_mode rnd = round_mode::truncate
    ) const& noexcept {
        return auto_resized<Unsigned const&>(*this, ovf, rnd);
    }

    [[nodiscard]] constexpr auto resize(
        overflow_mode ovf = overflow_mode::wrap, round_mode rnd = round_mode::truncate
    ) && noexcept {
        return auto_resized<Unsigned>(std::move(*this), ovf, rnd);
    }

    [[nodiscard]] constexpr auto resize(
        overflow_mode ovf = overflow_mode::wrap, round_mode rnd = round_mode::truncate
    ) const&& noexcept {
        return auto_resized<Unsigned>(*this, ovf, rnd);
    }

    template <typename SourceWrapper>
        requires std::same_as<
            std::remove_cvref_t<SourceWrapper>,
            Unsigned<std::remove_cvref_t<SourceWrapper>::static_range>>
    constexpr Unsigned(detail::auto_resized<SourceWrapper>&& wrapper) {
        auto [src, ovf, rnd] = std::move(wrapper).consume();
        using ActualSource = std::remove_cvref_t<SourceWrapper>;
        require_downto_operands<R, ActualSource::static_range>();

        constexpr size_t TargetW = R.length();
        constexpr size_t SourceW = ActualSource::size();

        if constexpr (TargetW >= SourceW) {
            // Widening (and the null cases) never lose information.
            value_ = UInt<TargetW>(src.value_);
        } else if (ovf == overflow_mode::wrap) {
            value_ = UInt<TargetW>(src.value_);
        } else {
            value_ = src.value_.template saturate_unsigned<TargetW>();
        }
    }

    template <typename SourceWrapper>
        requires std::same_as<
            std::remove_cvref_t<SourceWrapper>,
            Unsigned<std::remove_cvref_t<SourceWrapper>::static_range>>
    constexpr Unsigned& operator=(detail::auto_resized<SourceWrapper>&& wrapper) {
        *this = Unsigned(std::move(wrapper));
        return *this;
    }

    explicit constexpr operator bool() const noexcept {
        return this->value_ != detail::UInt<R.length()>{};
    }

    explicit constexpr operator signed char() const noexcept(
        R.length() <= std::numeric_limits<signed char>::digits
    ) {
        return to_native_int<signed char>();
    }
    explicit constexpr operator unsigned char() const noexcept(
        R.length() <= std::numeric_limits<unsigned char>::digits
    ) {
        return to_native_int<unsigned char>();
    }
    explicit constexpr operator short() const noexcept(
        R.length() <= std::numeric_limits<short>::digits
    ) {
        return to_native_int<short>();
    }
    explicit constexpr operator unsigned short() const noexcept(
        R.length() <= std::numeric_limits<unsigned short>::digits
    ) {
        return to_native_int<unsigned short>();
    }
    explicit constexpr operator int() const noexcept(
        R.length() <= std::numeric_limits<int>::digits
    ) {
        return to_native_int<int>();
    }
    explicit constexpr operator unsigned int() const noexcept(
        R.length() <= std::numeric_limits<unsigned int>::digits
    ) {
        return to_native_int<unsigned int>();
    }
    explicit constexpr operator long() const noexcept(
        R.length() <= std::numeric_limits<long>::digits
    ) {
        return to_native_int<long>();
    }
    explicit constexpr operator unsigned long() const noexcept(
        R.length() <= std::numeric_limits<unsigned long>::digits
    ) {
        return to_native_int<unsigned long>();
    }
    explicit constexpr operator long long() const noexcept(
        R.length() <= std::numeric_limits<long long>::digits
    ) {
        return to_native_int<long long>();
    }
    explicit constexpr operator unsigned long long() const noexcept(
        R.length() <= std::numeric_limits<unsigned long long>::digits
    ) {
        return to_native_int<unsigned long long>();
    }

#if defined(__SIZEOF_INT128__)
    explicit constexpr operator __int128_t() const noexcept(
        R.length() <= (__SIZEOF_INT128__ * 8) - 1
    ) {
        return to_native_int<__int128_t>();
    }
    explicit constexpr operator __uint128_t() const noexcept(
        R.length() <= (__SIZEOF_INT128__ * 8)
    ) {
        return to_native_int<__uint128_t>();
    }
#endif

    template <NativeInteger ShiftType>
    constexpr Unsigned<R> operator<<(ShiftType const& shift_amount) const {
        require_downto_operands<R>();
        size_t const safe_shift = detail::normalize_shift_amount(shift_amount, R.length());

        if (safe_shift >= R.length()) {
            return Unsigned<R>(0);
        }

        return Unsigned<R>(value_ << safe_shift);
    }

    template <NativeInteger ShiftType>
    constexpr Unsigned<R> operator>>(ShiftType const& shift_amount) const {
        require_downto_operands<R>();
        size_t const safe_shift = detail::normalize_shift_amount(shift_amount, R.length());

        if (safe_shift >= R.length()) {
            return Unsigned<R>(0);
        }

        return Unsigned<R>(value_ >> safe_shift);
    }

    template <NativeInteger ShiftType>
    constexpr Unsigned<R>& operator<<=(ShiftType const& shift_amount) {
        *this = *this << shift_amount;
        return *this;
    }

    template <NativeInteger ShiftType>
    constexpr Unsigned<R>& operator>>=(ShiftType const& shift_amount) {
        *this = *this >> shift_amount;
        return *this;
    }

    constexpr auto operator+() const {
        require_downto_operands<R>();
        constexpr Range R_res = detail::int_downto_range(R.length() + 1);
        return this->template resize<R_res.length()>().template as<Signed<R_res>>();
    }

    // The operand is unsigned, so it zero-extends into the wider result before
    // being negated: -Unsigned<8>(150) is -150, not -(-106).
    constexpr auto operator-() const {
        require_downto_operands<R>();
        constexpr size_t Wr = R.length() + 1;
        return Signed<detail::int_downto_range(Wr)>(-value_);
    }

    template <Range R2>
    constexpr auto operator+(Unsigned<R2> const& rhs) const {
        require_downto_operands<R, R2>();
        constexpr Range R_res =
            detail::int_downto_range(std::max(R.length(), R2.length()) + 1);
        return Unsigned<R_res>(value_ + rhs.value_);
    }

    // Unsigned subtraction can go below zero, so the result is Signed.
    template <Range R2>
    constexpr auto operator-(Unsigned<R2> const& rhs) const {
        require_downto_operands<R, R2>();
        constexpr Range R_res =
            detail::int_downto_range(std::max(R.length(), R2.length()) + 1);
        return Signed<R_res>(value_ - rhs.value_);
    }

    template <Range R2>
    constexpr auto operator*(Unsigned<R2> const& rhs) const {
        require_downto_operands<R, R2>();
        constexpr Range R_res = detail::int_downto_range(R.length() + R2.length());
        return Unsigned<R_res>(value_ * rhs.value_);
    }

    template <Range R2>
    constexpr auto operator/(Unsigned<R2> const& rhs) const {
        require_downto_operands<R, R2>();
        constexpr Range R_res = detail::int_downto_range(R.length() + 1);
        if (!static_cast<bool>(rhs)) {
            throw std::domain_error("Division by zero");
        }
        return Unsigned<R_res>(value_ / rhs.value_);
    }

    template <Range R2>
    constexpr auto operator%(Unsigned<R2> const& rhs) const {
        require_downto_operands<R, R2>();
        if (!static_cast<bool>(rhs)) {
            throw std::domain_error("Division by zero");
        }
        return Unsigned<R2>(value_ % rhs.value_);
    }

    template <Range R2>
    constexpr Unsigned& operator+=(Unsigned<R2> const& rhs) {
        *this = (*this + rhs).template resize<R.length()>();
        return *this;
    }

    template <Range R2>
    constexpr Unsigned& operator-=(Unsigned<R2> const& rhs) {
        auto res = (*this - rhs).template resize<R.length()>();
        *this = std::move(res).template as<Unsigned<R>>();
        return *this;
    }

    template <Range R2>
    constexpr Unsigned& operator*=(Unsigned<R2> const& rhs) {
        *this = (*this * rhs).template resize<R.length()>();
        return *this;
    }

    template <Range R2>
    constexpr Unsigned& operator/=(Unsigned<R2> const& rhs) {
        if (!static_cast<bool>(rhs)) {
            throw std::domain_error("Division by zero");
        }
        *this = (*this / rhs).template resize<R.length()>();
        return *this;
    }

    template <Range R2>
    constexpr Unsigned& operator%=(Unsigned<R2> const& rhs) {
        if (!static_cast<bool>(rhs)) {
            throw std::domain_error("Division by zero");
        }
        *this = (*this % rhs).template resize<R.length()>();
        return *this;
    }

    template <NativeInteger T>
    constexpr Unsigned& operator+=(T const& rhs) {
        if constexpr (R.length() > 0) {
            *this = (*this + Unsigned<make_int_range<R.length()>()>(rhs))
                        .template resize<R.length()>();
        }
        return *this;
    }

    template <NativeInteger T>
    constexpr Unsigned& operator-=(T const& rhs) {
        if constexpr (R.length() > 0) {
            auto res = (*this - Unsigned<make_int_range<R.length()>()>(rhs))
                           .template resize<R.length()>();
            *this = std::move(res).template as<Unsigned<R>>();
        }
        return *this;
    }

    template <NativeInteger T>
    constexpr Unsigned& operator*=(T const& rhs) {
        if constexpr (R.length() > 0) {
            *this = (*this * Unsigned<make_int_range<R.length()>()>(rhs))
                        .template resize<R.length()>();
        }
        return *this;
    }

    template <NativeInteger T>
    constexpr Unsigned& operator/=(T const& rhs) {
        if constexpr (R.length() > 0) {
            *this = (*this / Unsigned<make_int_range<R.length()>()>(rhs))
                        .template resize<R.length()>();
        }
        return *this;
    }

    template <NativeInteger T>
    constexpr Unsigned& operator%=(T const& rhs) {
        if constexpr (R.length() > 0) {
            *this = (*this % Unsigned<make_int_range<R.length()>()>(rhs))
                        .template resize<R.length()>();
        }
        return *this;
    }

    template <Range R2>
    constexpr Unsigned& operator+=(Signed<R2> const& rhs) {
        auto res = (+(*this) + rhs).template resize<R.length()>(overflow_mode::wrap);
        *this = std::move(res).template as<Unsigned<R>>();
        return *this;
    }

    template <Range R2>
    constexpr Unsigned& operator-=(Signed<R2> const& rhs) {
        auto res = (+(*this) - rhs).template resize<R.length()>(overflow_mode::wrap);
        *this = std::move(res).template as<Unsigned<R>>();
        return *this;
    }

    template <Range R2>
    constexpr Unsigned& operator*=(Signed<R2> const& rhs) {
        auto res = (+(*this) * rhs).template resize<R.length()>(overflow_mode::wrap);
        *this = std::move(res).template as<Unsigned<R>>();
        return *this;
    }

    template <Range R2>
    constexpr Unsigned& operator/=(Signed<R2> const& rhs) {
        if (!static_cast<bool>(rhs)) {
            throw std::domain_error("Division by zero");
        }
        auto res = (+(*this) / rhs).template resize<R.length()>(overflow_mode::wrap);
        *this = std::move(res).template as<Unsigned<R>>();
        return *this;
    }

    template <Range R2>
    constexpr Unsigned& operator%=(Signed<R2> const& rhs) {
        if (!static_cast<bool>(rhs)) {
            throw std::domain_error("Division by zero");
        }
        auto res = (+(*this) % rhs).template resize<R.length()>(overflow_mode::wrap);
        *this = std::move(res).template as<Unsigned<R>>();
        return *this;
    }

    constexpr Unsigned& operator++() {
        *this += 1;
        return *this;
    }

    constexpr Unsigned operator++(int) {
        Unsigned tmp = *this;
        *this += 1;
        return tmp;
    }

    constexpr Unsigned& operator--() {
        *this -= 1;
        return *this;
    }

    constexpr Unsigned operator--(int) {
        Unsigned tmp = *this;
        *this -= 1;
        return tmp;
    }

    constexpr auto begin() { return value_.begin(); }
    constexpr auto rbegin() { return value_.rbegin(); }
    constexpr auto begin() const { return value_.begin(); }
    constexpr auto rbegin() const { return value_.rbegin(); }

    constexpr auto end() { return value_.end(); }
    constexpr auto rend() { return value_.rend(); }
    constexpr auto end() const { return value_.end(); }
    constexpr auto rend() const { return value_.rend(); }

    constexpr auto operator[](Range::value_type idx) {
        auto const offset = R.offset_of(idx);
        if (!offset.has_value()) {
            throw std::out_of_range("Index out of bounds");
        }
        size_t bit_pos = R.length() - 1 - offset.value();

        return value_[bit_pos];
    }

    constexpr auto operator[](Range::value_type idx) const {
        auto const offset = R.offset_of(idx);
        if (!offset.has_value()) {
            throw std::out_of_range("Index out of bounds");
        }
        size_t bit_pos = R.length() - 1 - offset.value();

        return value_[bit_pos];
    }

    template <Range::value_type I>
    constexpr auto index() const {
        static_assert(R.contains(I), "index is out of range");
        return (*this)[I];
    }

    template <typename T, typename CharT>
    friend struct std::formatter;
    template <typename T>
    friend struct std::hash;

  private:
    friend struct storage_fn;

    UInt<R.length()> value_{};
};

template <Range R>
constexpr bool operator==(Unsigned<R> const& lhs, Unsigned<R> const& rhs) noexcept {
    return storage(lhs) == storage(rhs);
}

template <Range R>
constexpr auto operator<=>(Unsigned<R> const& lhs, Unsigned<R> const& rhs) noexcept {
    require_downto_operands<R>();
    return storage(lhs) <=> storage(rhs);
}

}  // namespace detail

// User-facing alias: accepts the same NTTP forms as Array<T, ...>, with HDL
// DOWNTO defaulting (see detail::make_int_range for the rules).
template <auto... Args>
using Unsigned = detail::Unsigned<detail::make_int_range<Args...>()>;

consteval Unsigned<8> u8(unsigned long long v) { return Unsigned<8>(v); }
consteval Unsigned<16> u16(unsigned long long v) { return Unsigned<16>(v); }
consteval Unsigned<32> u32(unsigned long long v) { return Unsigned<32>(v); }
consteval Unsigned<64> u64(unsigned long long v) { return Unsigned<64>(v); }

}  // namespace coconext::types

template <coconext::types::Range R>
struct std::formatter<coconext::types::detail::Unsigned<R>> {
    char presentation = 'd';

    constexpr auto parse(std::format_parse_context& ctx) {
        auto it = ctx.begin(), end = ctx.end();
        if (it != end && *it != '}') {
            presentation = *it++;
            if (presentation != 'd' && presentation != 'b' && presentation != 'o'
                && presentation != 'x')
            {
                throw std::format_error("Invalid format specifier for Unsigned");
            }
        }
        if (it != end && *it != '}') {
            throw std::format_error("Invalid format string");
        }
        if (presentation == 'd' && R.direction != coconext::types::Direction::DOWNTO) {
            throw std::format_error("Decimal format requires downto Direction");
        }
        return it;
    }

    auto format(
        coconext::types::detail::Unsigned<R> const& v, std::format_context& ctx
    ) const {
        std::string str_r;
        switch (presentation) {
        case 'b':
            str_r = v.value_.to_binary_string();
            break;
        case 'o':
            str_r = v.value_.to_octal_string();
            break;
        case 'x':
            str_r = v.value_.to_hexadecimal_string();
            break;
        default:
            str_r = v.value_.to_decimal_string();
        }
        return std::format_to(ctx.out(), "Unsigned{}{{{}}}", R, str_r);
    }
};

template <coconext::types::Range R>
struct std::hash<coconext::types::detail::Unsigned<R>> {
    size_t operator()(coconext::types::detail::Unsigned<R> const& v) const noexcept {
        std::string_view type_name = typeid(coconext::types::detail::Unsigned<R>).name();
        size_t unsigned_seed = std::hash<std::string_view>{}(type_name);
        return coconext::types::detail::hash_combine(
            unsigned_seed, R, v.value_.hash_value()
        );
    }
};

#endif  // COCONEXT_DETAIL_UNSIGNED_HPP

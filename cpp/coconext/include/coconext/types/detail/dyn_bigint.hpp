#ifndef COCONEXT_DETAIL_DYN_BIGINT_HPP
#define COCONEXT_DETAIL_DYN_BIGINT_HPP

#include <algorithm>
#include <array>
#include <charconv>
#include <climits>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include <coconext/types/detail/bigint.hpp>
#include <coconext/types/detail/bigint_common.hpp>

namespace coconext::types::detail {

// Runtime-width owning integer representation. Values up to 64 bits use an
// unsigned native scalar; larger values own a Word array. Storage, canonical
// extension, and all algorithms live together; only the storage-agnostic
// WordSpan kernels remain outside this class.
template <bool SignedRepresentation>
class DynInt {
    template <bool>
    friend class DynInt;
    template <size_t, bool>
    friend class Int;

  public:
    using NativeUInt = std::uint64_t;
    using NativeSInt = std::int64_t;

    static constexpr bool is_signed = SignedRepresentation;
    static constexpr size_t sbo_bits = std::numeric_limits<NativeUInt>::digits;

    static_assert(sizeof(NativeUInt) == sizeof(Word));
    static_assert(sizeof(NativeSInt) == sizeof(NativeUInt));

    explicit DynInt(size_t width) : width_(width) { initialize_storage(); }

    template <NativeInteger IntT>
    DynInt(IntT val, size_t width) : DynInt(width) {
        if (width == 0) {
            throw std::invalid_argument("DynInt(0) has no integer representation");
        }
        assert((native_value_fits<SignedRepresentation>(width, val)));
        if (is_native()) {
            storage_.native_ = native_from_value(val);
            return;
        }
#if defined(__SIZEOF_INT128__)
        if constexpr (sizeof(IntT) > sizeof(Word)) {
            if constexpr (std::is_signed_v<IntT>) {
                assign_int128(static_cast<__int128_t>(val));
            } else {
                assign_uint128(static_cast<__uint128_t>(val));
            }
        } else
#endif
        {
            assign_native(val);
        }
    }

#if defined(__SIZEOF_INT128__)
    DynInt(__int128_t val, size_t width) : DynInt(width) {
        assert((native_value_fits<SignedRepresentation>(width, val)));
        assign_int128(val);
    }
    DynInt(__uint128_t val, size_t width) : DynInt(width) {
        assert((native_value_fits<SignedRepresentation>(width, val)));
        assign_uint128(val);
    }
#endif

    DynInt(std::string_view bits, size_t width) : DynInt(width) {
        parse_bit_string(*this, width, bits);
    }

    template <size_t W, bool OtherSigned>
    explicit DynInt(Int<W, OtherSigned> const& src) : DynInt(W) {
        if constexpr (W > 0) {
            if constexpr (W <= sbo_bits) {
                storage_.native_ = native_from_logical_bits(
                    src.logical_bits().template to_native_integer<NativeUInt>()
                );
            } else if constexpr (Int<W, OtherSigned>::is_wide) {
                auto const& source = src.storage_;
                auto destination = heap_words();
                for (size_t i = 0; i < destination.size(); ++i) {
                    destination[i] = source[i];
                }
            } else {
#if defined(__SIZEOF_INT128__)
                if constexpr (sizeof(typename Int<W, OtherSigned>::IntType) > sizeof(Word))
                {
                    if constexpr (OtherSigned) {
                        assign_int128(src.template to_native_integer<__int128_t>());
                    } else {
                        assign_uint128(src.template to_native_integer<__uint128_t>());
                    }
                } else
#endif
                {
                    if constexpr (OtherSigned) {
                        using SourceSigned =
                            typename as_signed<typename Int<W, OtherSigned>::IntType>::type;
                        assign_native(src.template to_native_integer<SourceSigned>());
                    } else {
                        assign_native(src.template to_native_integer<
                                      typename Int<W, OtherSigned>::IntType>());
                    }
                }
            }
            if constexpr (W > sbo_bits && OtherSigned != SignedRepresentation) {
                canonicalize_padding_bits();
            }
        }
    }

    template <bool OtherSigned>
    explicit DynInt(DynInt<OtherSigned> const& other) : DynInt(other, other.size()) {}

    template <bool OtherSigned>
    DynInt(DynInt<OtherSigned> const& other, size_t width) : DynInt(width) {
        if (is_native()) {
            storage_.native_ =
                native_from_logical_bits(static_cast<NativeUInt>(other.low_word()));
        } else {
            auto destination = heap_words();
            Word extension = Word{0};
            if constexpr (OtherSigned) {
                extension = other.is_negative() ? ~Word{0} : Word{0};
            }
            for (size_t i = 0; i < destination.size(); ++i) {
                destination[i] = i < other.num_words() ? other.word(i) : extension;
            }
            if (width_ < other.width_ || OtherSigned != SignedRepresentation) {
                canonicalize_padding_bits();
            }
        }
    }

    DynInt(DynInt const& other) : DynInt(other.width_) {
        if (is_native()) {
            storage_.native_ = other.storage_.native_;
        } else {
            auto destination = heap_words();
            auto source = other.heap_words();
            for (size_t i = 0; i < destination.size(); ++i) {
                destination[i] = source[i];
            }
        }
    }

    DynInt(DynInt&& other) noexcept : width_(other.width_) {
        if (is_native()) {
            storage_.native_ = other.storage_.native_;
        } else {
            std::construct_at(&storage_.heap_, std::move(other.storage_.heap_));
            std::destroy_at(&other.storage_.heap_);
            other.width_ = 0;
            std::construct_at(&other.storage_.native_, NativeUInt{0});
        }
    }

    template <bool OtherSigned>
        requires(OtherSigned != SignedRepresentation)
    DynInt(DynInt<OtherSigned>&& other) noexcept : width_(other.width_) {
        if (is_native()) {
            storage_.native_ = native_from_logical_bits(other.logical_native_value());
        } else {
            std::construct_at(&storage_.heap_, std::move(other.storage_.heap_));
            std::destroy_at(&other.storage_.heap_);
            other.width_ = 0;
            std::construct_at(&other.storage_.native_, NativeUInt{0});
            canonicalize_padding_bits();
        }
    }

    DynInt& operator=(DynInt const& other) {
        if (this != &other) {
            DynInt tmp(other);
            *this = std::move(tmp);
        }
        return *this;
    }

    DynInt& operator=(DynInt&& other) noexcept {
        if (this != &other) {
            if (!is_native()) {
                std::destroy_at(&storage_.heap_);
                std::construct_at(&storage_.native_, NativeUInt{0});
            }
            width_ = other.width_;
            if (is_native()) {
                storage_.native_ = other.storage_.native_;
            } else {
                std::construct_at(&storage_.heap_, std::move(other.storage_.heap_));
                std::destroy_at(&other.storage_.heap_);
                other.width_ = 0;
                std::construct_at(&other.storage_.native_, NativeUInt{0});
            }
        }
        return *this;
    }

    ~DynInt() { destroy_storage(); }

    size_t size() const { return width_; }
    size_t num_words() const { return (width_ + word_bits - 1) / word_bits; }
    size_t physical_width() const {
        return width_ == 0 ? 0 : is_native() ? sbo_bits : num_words() * word_bits;
    }

    bool get_bit(size_t index) const {
        if (index >= width_) {
            throw std::out_of_range("Bit index out of bounds");
        }
        if (is_native()) {
            return (storage_.native_ >> index) & NativeUInt{1};
        }
        return (storage_.heap_[index / word_bits] >> (index % word_bits)) & Word{1};
    }

    Word word(size_t index) const {
        return is_native() ? native_physical_word() : storage_.heap_[index];
    }

    void set_word(size_t index, Word value) {
        if (is_native()) {
            storage_.native_ = native_from_logical_bits(value);
            return;
        }
        storage_.heap_[index] = value;
        if (index + 1 == num_words()) {
            canonicalize_padding_bits();
        }
    }

    bool is_negative() const noexcept
        requires SignedRepresentation
    {
        return width_ != 0
            && ((word((width_ - 1) / word_bits) >> ((width_ - 1) % word_bits)) & 1);
    }

    void set_bit(size_t index, bool val) {
        if (index >= width_) {
            throw std::out_of_range("Bit index out of bounds");
        }
        if (is_native()) {
            NativeUInt mask = NativeUInt{1} << index;
            storage_.native_ = val ? storage_.native_ | mask : storage_.native_ & ~mask;
            if constexpr (SignedRepresentation) {
                if (index == width_ - 1) {
                    storage_.native_ = native_from_logical_bits(storage_.native_);
                }
            }
        } else {
            Word mask = Word{1} << (index % word_bits);
            Word& target = storage_.heap_[index / word_bits];
            target = val ? target | mask : target & ~mask;
            if constexpr (SignedRepresentation) {
                if (index == width_ - 1) {
                    canonicalize_padding_bits();
                }
            }
        }
    }

    class BitReference {
        DynInt& parent_;
        size_t index_;

      public:
        BitReference(DynInt& parent, size_t index) : parent_(parent), index_(index) {}
        operator Bit() const { return parent_.get_bit(index_) ? Bit::_1 : Bit::_0; }
        explicit operator char() const { return parent_.get_bit(index_) ? '1' : '0'; }
        explicit operator bool() const { return parent_.get_bit(index_); }
        BitReference const& operator=(Bit val) const {
            parent_.set_bit(index_, static_cast<bool>(val));
            return *this;
        }
        BitReference const& operator=(BitReference const& other) const {
            parent_.set_bit(index_, static_cast<bool>(static_cast<Bit>(other)));
            return *this;
        }
    };

    template <bool IsConst>
    class IteratorImpl {
        using Parent = std::conditional_t<IsConst, DynInt const, DynInt>;
        Parent* parent_ = nullptr;
        size_t index_ = 0;

      public:
        using iterator_concept = std::random_access_iterator_tag;
        using iterator_category = std::random_access_iterator_tag;
        using value_type = Bit;
        using difference_type = std::ptrdiff_t;
        using pointer = void;
        using reference = std::conditional_t<IsConst, Bit, BitReference>;

        IteratorImpl() = default;
        IteratorImpl(Parent* parent, size_t index) : parent_(parent), index_(index) {}
        reference operator*() const {
            size_t bit_pos = parent_->size() > 0 ? parent_->size() - 1 - index_ : 0;
            if constexpr (IsConst) {
                return parent_->get_bit(bit_pos) ? Bit::_1 : Bit::_0;
            } else {
                return BitReference(*parent_, bit_pos);
            }
        }
        reference operator[](difference_type n) const { return *(*this + n); }
        IteratorImpl& operator++() {
            ++index_;
            return *this;
        }
        IteratorImpl operator++(int) {
            auto copy = *this;
            ++*this;
            return copy;
        }
        IteratorImpl& operator--() {
            --index_;
            return *this;
        }
        IteratorImpl operator--(int) {
            auto copy = *this;
            --*this;
            return copy;
        }
        IteratorImpl& operator+=(difference_type n) {
            index_ += n;
            return *this;
        }
        IteratorImpl& operator-=(difference_type n) {
            index_ -= n;
            return *this;
        }
        IteratorImpl operator+(difference_type n) const {
            return IteratorImpl(parent_, index_ + n);
        }
        IteratorImpl operator-(difference_type n) const {
            return IteratorImpl(parent_, index_ - n);
        }
        friend IteratorImpl operator+(difference_type n, IteratorImpl const& it) {
            return it + n;
        }
        difference_type operator-(IteratorImpl const& other) const {
            return static_cast<difference_type>(index_)
                 - static_cast<difference_type>(other.index_);
        }
        bool operator==(IteratorImpl const& other) const {
            return parent_ == other.parent_ && index_ == other.index_;
        }
        auto operator<=>(IteratorImpl const& other) const {
            return index_ <=> other.index_;
        }
    };

    auto begin() { return IteratorImpl<false>(this, 0); }
    auto begin() const { return IteratorImpl<true>(this, 0); }
    auto end() { return IteratorImpl<false>(this, width_); }
    auto end() const { return IteratorImpl<true>(this, width_); }
    auto rbegin() { return std::make_reverse_iterator(end()); }
    auto rbegin() const { return std::make_reverse_iterator(end()); }
    auto rend() { return std::make_reverse_iterator(begin()); }
    auto rend() const { return std::make_reverse_iterator(begin()); }

    BitReference operator[](size_t index) {
        if (index >= width_) {
            throw std::out_of_range("Bit index out of bounds");
        }
        return BitReference(*this, index);
    }
    Bit operator[](size_t index) const { return get_bit(index) ? Bit::_1 : Bit::_0; }

    DynInt<false> logical_bits() const { return DynInt<false>(*this, width_); }

    template <NativeInteger T>
    T to_native_integer() const {
        if (width_ == 0) {
            throw std::domain_error("zero-width DynInt has no native integer value");
        }

        constexpr size_t native_bits = native_bit_length<T>;
        constexpr bool target_signed = std::numeric_limits<T>::is_signed;
        bool negative = false;
        if constexpr (SignedRepresentation) {
            negative = is_negative();
        }

        Word const native_word = is_native() ? native_physical_word() : Word{0};
        WordConstSpan const view = is_native()
                                     ? WordConstSpan{std::span<Word const>{&native_word, 1}, width_}
                                     : logical_cref();
        bool const fits = target_signed
                            ? high_bits_equal(view, native_bits - 1, negative)
                            : !negative && high_bits_equal(view, native_bits, false);
        if (!fits) {
            throw std::out_of_range("Value outside destination native type range");
        }

        wide_uint bits = static_cast<wide_uint>(view.word(0));
#if defined(__SIZEOF_INT128__)
        if constexpr (native_bits > word_bits) {
            if (view.num_words() > 1) {
                bits |= static_cast<wide_uint>(view.word(1)) << word_bits;
            }
        }
#endif

        if constexpr (target_signed) {
            if (negative) {
                if (width_ < native_bits) {
                    bits |= ~wide_uint{0} << width_;
                }
                constexpr wide_uint target_mask = [] {
                    if constexpr (native_bits == sizeof(wide_uint) * CHAR_BIT) {
                        return ~wide_uint{0};
                    } else {
                        return (wide_uint{1} << native_bits) - 1;
                    }
                }();
                wide_uint const magnitude = (~bits + 1) & target_mask;
                if (magnitude == (wide_uint{1} << std::numeric_limits<T>::digits)) {
                    return std::numeric_limits<T>::min();
                }
                return static_cast<T>(-static_cast<wide_int>(magnitude));
            }
        }
        return static_cast<T>(bits);
    }

    size_t popcount() const {
        if (is_native()) {
            return std::popcount(logical_native_value());
        }
        size_t count = 0;
        auto data = heap_words();
        for (size_t i = 0; i < data.size(); ++i) {
            Word word = data[i];
            if (i + 1 == data.size() && width_ % word_bits != 0) {
                word &= (Word{1} << (width_ % word_bits)) - 1;
            }
            count += std::popcount(word);
        }
        return count;
    }

    size_t count_leading_zeros() const {
        if (is_native()) {
            NativeUInt value = logical_native_value();
            return value == 0 ? width_ : std::countl_zero(value) - (sbo_bits - width_);
        }
        auto data = heap_words();
        for (size_t i = data.size(); i > 0; --i) {
            Word word = data[i - 1];
            if (i == data.size() && width_ % word_bits != 0) {
                word &= (Word{1} << (width_ % word_bits)) - 1;
            }
            if (word != 0) {
                size_t unused = data.size() * word_bits - width_;
                return ((data.size() - i) * word_bits) + std::countl_zero(word) - unused;
            }
        }
        return width_;
    }

    size_t count_trailing_zeros() const {
        if (is_native()) {
            NativeUInt value = logical_native_value();
            return value == 0 ? width_ : std::countr_zero(value);
        }
        return detail::count_trailing_zeros(logical_cref());
    }

    bool operator==(DynInt const& other) const {
        if (width_ != other.width_) {
            return false;
        }
        if (is_native()) {
            return storage_.native_ == other.storage_.native_;
        }
        return words_equal(other);
    }

    std::strong_ordering operator<=>(DynInt const& other) const {
        check_same_width(other);
        if (less(other)) {
            return std::strong_ordering::less;
        }
        if (other.less(*this)) {
            return std::strong_ordering::greater;
        }
        return std::strong_ordering::equal;
    }

    template <char Op, bool OtherSigned>
    void assign_bitwise(DynInt<OtherSigned> const& other) {
        check_same_width(other);
        if (is_native()) {
            storage_.native_ = bitwise<Op>(storage_.native_, other.storage_.native_);
        } else {
            bitwise_assign<Op>(
                WordSpan{heap_words(), physical_width()},
                WordConstSpan{other.heap_words(), other.physical_width()}
            );
        }
        if constexpr (OtherSigned != SignedRepresentation) {
            canonicalize_padding_bits();
        }
    }

    template <char Op, size_t W, bool OtherSigned>
    void assign_bitwise(Int<W, OtherSigned> const& other) {
        if (width_ != W) {
            throw std::invalid_argument("bit width mismatch");
        }
        NativeBuffer buffer{};
        typename Int<W, OtherSigned>::NativeBuffer other_buffer{};
        auto dst = physical_mut(buffer);
        auto src = other.physical_wide_cref(other_buffer);
        bitwise_assign<Op>(dst, WordConstSpan{src.data(), dst.bit_width()});
        finish_output(buffer);
        canonicalize_padding_bits();
    }

    template <typename Other>
        requires requires(DynInt& self, Other const& other) {
            self.template assign_bitwise<'&'>(other);
        }
    DynInt& operator&=(Other const& other) {
        assign_bitwise<'&'>(other);
        return *this;
    }
    template <typename Other>
        requires requires(DynInt& self, Other const& other) {
            self.template assign_bitwise<'|'>(other);
        }
    DynInt& operator|=(Other const& other) {
        assign_bitwise<'|'>(other);
        return *this;
    }
    template <typename Other>
        requires requires(DynInt& self, Other const& other) {
            self.template assign_bitwise<'^'>(other);
        }
    DynInt& operator^=(Other const& other) {
        assign_bitwise<'^'>(other);
        return *this;
    }

    DynInt operator&(DynInt const& other) const {
        DynInt result(*this);
        result &= other;
        return result;
    }
    DynInt operator|(DynInt const& other) const {
        DynInt result(*this);
        result |= other;
        return result;
    }
    DynInt operator^(DynInt const& other) const {
        DynInt result(*this);
        result ^= other;
        return result;
    }
    DynInt reverse() const {
        DynInt result(width_);
        if (width_ == 0) {
            return result;
        }
        if (is_native()) {
            result.storage_.native_ = result.native_from_logical_bits(
                reverse_word(logical_native_value()) >> (word_bits - width_)
            );
        } else {
            reverse_bits_bigint(result.logical_mut(), logical_cref());
            result.canonicalize_padding_bits();
        }
        return result;
    }

    DynInt& inplace_not() {
        if (width_ == 0) {
            return *this;
        }
        if (is_native()) {
            storage_.native_ = ~storage_.native_;
            if constexpr (!SignedRepresentation) {
                storage_.native_ = native_from_logical_bits(storage_.native_);
            }
        } else {
            bitnot(WordSpan{heap_words(), physical_width()});
            if constexpr (!SignedRepresentation) {
                canonicalize_padding_bits();
            }
        }
        return *this;
    }

    DynInt operator~() const {
        DynInt result(*this);
        result.inplace_not();
        return result;
    }

    static DynInt wrapping_negate(DynInt value)
        requires(!SignedRepresentation)
    {
        if (value.width_ == 0) {
            return value;
        }
        if (value.is_native()) {
            value.storage_.native_ =
                value.native_from_logical_bits(NativeUInt{0} - value.storage_.native_);
        } else {
            detail::negate(WordSpan{value.heap_words(), value.physical_width()});
            value.canonicalize_padding_bits();
        }
        return value;
    }

    DynInt& operator<<=(size_t amount) {
        if (is_native()) {
            storage_.native_ = amount >= width_
                                 ? NativeUInt{0}
                                 : native_from_logical_bits(storage_.native_ << amount);
        } else {
            shift_left(WordSpan{heap_words(), physical_width()}, amount);
            canonicalize_padding_bits();
        }
        return *this;
    }

    DynInt& operator>>=(size_t amount) {
        if (is_native()) {
            if constexpr (SignedRepresentation) {
                storage_.native_ = static_cast<NativeUInt>(
                    static_cast<NativeSInt>(storage_.native_)
                    >> std::min(amount, sbo_bits - 1)
                );
            } else {
                storage_.native_ =
                    amount >= width_ ? NativeUInt{0} : storage_.native_ >> amount;
            }
        } else if constexpr (SignedRepresentation) {
            shift_right_arith(WordSpan{heap_words(), physical_width()}, amount);
        } else {
            shift_right_logical(WordSpan{heap_words(), physical_width()}, amount);
        }
        return *this;
    }

    DynInt operator<<(size_t amount) const {
        DynInt result(*this);
        result <<= amount;
        return result;
    }

    DynInt operator>>(size_t amount) const {
        DynInt result(*this);
        result >>= amount;
        return result;
    }

    template <char Op, bool OtherSigned>
    void assign_wrapping(DynInt<OtherSigned> const& other) {
        if (is_native()) {
            NativeUInt const rhs = other.is_native()
                                     ? other.template extended_native_value<NativeUInt>()
                                     : static_cast<NativeUInt>(other.storage_.heap_[0]);
            NativeUInt result;
            if constexpr (Op == '+') {
                result = storage_.native_ + rhs;
            } else if constexpr (Op == '-') {
                result = storage_.native_ - rhs;
            } else {
                result = storage_.native_ * rhs;
            }
            storage_.native_ = native_from_logical_bits(result);
            return;
        }
        typename DynInt<OtherSigned>::NativeBuffer other_buffer{};
        auto src = other.physical_cref(other_buffer);
        WordSpan dst{heap_words(), physical_width()};
        if constexpr (Op == '+') {
            add_extended<false, OtherSigned>(dst, dst, src);
        } else if constexpr (Op == '-') {
            sub_extended<false, OtherSigned>(dst, dst, src);
        } else {
            DynInt product(width_);
            multiply_extended<false, OtherSigned>(
                WordSpan{product.heap_words(), physical_width()}, dst, src
            );
            *this = std::move(product);
        }
        canonicalize_padding_bits();
    }

    template <bool Remainder, bool OtherSigned>
    void assign_divided(DynInt<OtherSigned> const& other) {
        if (is_native() && other.is_native()) {
            NativeUInt lhs = extended_native_value<NativeUInt>();
            NativeUInt rhs = other.template extended_native_value<NativeUInt>();
            bool lhs_negative = false;
            bool rhs_negative = false;
            if constexpr (SignedRepresentation) {
                lhs_negative = static_cast<NativeSInt>(lhs) < 0;
                if (lhs_negative) {
                    lhs = NativeUInt{0} - lhs;
                }
            }
            if constexpr (OtherSigned) {
                rhs_negative = static_cast<NativeSInt>(rhs) < 0;
                if (rhs_negative) {
                    rhs = NativeUInt{0} - rhs;
                }
            }
            if (rhs == 0) {
                throw std::domain_error("Division by zero");
            }
            NativeUInt result = Remainder ? lhs % rhs : lhs / rhs;
            if (Remainder ? lhs_negative : lhs_negative != rhs_negative) {
                result = NativeUInt{0} - result;
            }
            storage_.native_ = native_from_logical_bits(result);
            return;
        }
        auto [quotient, remainder] =
            DynInt < SignedRepresentation || OtherSigned > ::divide(*this, other, false);
        *this = DynInt(Remainder ? remainder : quotient, width_);
    }

    // The compound arithmetic operators keep the width of the left operand: the result is
    // the value of the binary operator, wrapped to that width.
    template <bool OtherSigned>
    DynInt& operator+=(DynInt<OtherSigned> const& other) {
        assign_wrapping<'+'>(other);
        return *this;
    }

    template <bool OtherSigned>
    DynInt& operator-=(DynInt<OtherSigned> const& other) {
        assign_wrapping<'-'>(other);
        return *this;
    }

    template <bool OtherSigned>
    DynInt& operator*=(DynInt<OtherSigned> const& other) {
        assign_wrapping<'*'>(other);
        return *this;
    }

    template <bool OtherSigned>
    DynInt& operator/=(DynInt<OtherSigned> const& other) {
        assign_divided<false>(other);
        return *this;
    }

    template <bool OtherSigned>
    DynInt& operator%=(DynInt<OtherSigned> const& other) {
        assign_divided<true>(other);
        return *this;
    }

    DynInt truncate(size_t target) const {
        if (target > width_) {
            throw std::invalid_argument("truncate cannot widen");
        }
        return DynInt(*this, target);
    }

    DynInt extract(size_t first, size_t width) const {
        DynInt result(width);
        if (width == 0 || first >= width_) {
            return result;
        }
        NativeBuffer source_buffer{};
        NativeBuffer result_buffer{};
        WordConstSpan const source{physical_cref(source_buffer).data(), width_};
        auto output = result.physical_mut(result_buffer);
        for (size_t i = 0; i < output.num_words(); ++i) {
            output.data()[i] = extract_bits(source, first + i * word_bits, word_bits);
        }
        result.finish_output(result_buffer);
        result.canonicalize_padding_bits();
        return result;
    }

    DynInt<false> saturate_unsigned(size_t target) const
        requires(!SignedRepresentation)
    {
        if (target >= width_) {
            return DynInt<false>(*this, target);
        }
        if (target == 0) {
            return DynInt<false>(0);
        }
        DynInt<false> maximum = ~DynInt<false>(target);
        return !maximum.less(*this) ? DynInt<false>(*this, target) : maximum;
    }

    DynInt<true> saturate_signed(size_t target) const
        requires SignedRepresentation
    {
        if (target >= width_) {
            return DynInt<true>(*this, target);
        }
        if (target == 0) {
            return DynInt<true>(0);
        }
        DynInt<true> minimum(target);
        minimum.set_bit(target - 1, true);
        DynInt<true> maximum = ~minimum;
        if (less(minimum)) {
            return minimum;
        }
        if (maximum.less(*this)) {
            return maximum;
        }
        return DynInt<true>(*this, target);
    }

    std::string to_binary_string() const {
        NativeBuffer buffer{};
        return format_power_of_two(logical_cref(buffer), 1, width_, [](uint8_t d) {
            return static_cast<char>('0' + d);
        });
    }
    std::string to_decimal_string() const {
        return to_decimal_string(SignedRepresentation);
    }
    std::string to_decimal_string(bool signed_value) const {
        if (is_native()) {
            if (width_ == 0) {
                return "";
            }
            std::array<char, 24> buffer{};
            char* const first = buffer.data();
            char* const last = first + buffer.size();
            char* const end =
                signed_value
                    ? std::to_chars(first, last, static_cast<NativeSInt>(storage_.native_))
                          .ptr
                    : std::to_chars(first, last, storage_.native_).ptr;
            return std::string(first, end);
        }
        return format_decimal(WordConstSpan{heap_words(), physical_width()}, signed_value);
    }
    std::string to_hexadecimal_string() const {
        NativeBuffer buffer{};
        char const digits[] = "0123456789abcdef";
        return format_power_of_two(
            logical_cref(buffer), 4, (width_ + 3) / 4, [&](uint8_t d) { return digits[d]; }
        );
    }
    std::string to_octal_string() const {
        NativeBuffer buffer{};
        return format_power_of_two(
            logical_cref(buffer), 3, (width_ + 2) / 3, [](uint8_t d) {
                return static_cast<char>('0' + d);
            }
        );
    }

    template <bool Sa, bool Sb>
    static DynInt arithmetic(
        DynInt<Sa> const& a, DynInt<Sb> const& b, size_t result_width, char operation
    ) {
        static_assert(Sa == Sb || SignedRepresentation);
        DynInt result(result_width);
        if (a.is_native() && b.is_native()) {
            if (result.is_native()) {
                if constexpr (SignedRepresentation) {
                    // The growing result width makes these operations
                    // representable in NativeSInt, so native signed arithmetic
                    // cannot overflow here.
                    NativeSInt lhs = a.template extended_native_value<NativeSInt>();
                    NativeSInt rhs = b.template extended_native_value<NativeSInt>();
                    if (operation == '+') {
                        result.storage_.native_ = static_cast<NativeUInt>(lhs + rhs);
                    } else if (operation == '-') {
                        result.storage_.native_ = static_cast<NativeUInt>(lhs - rhs);
                    } else {
                        result.storage_.native_ = static_cast<NativeUInt>(lhs * rhs);
                    }
                } else {
                    NativeUInt lhs = a.logical_native_value();
                    NativeUInt rhs = b.logical_native_value();
                    if (operation == '+') {
                        result.storage_.native_ = lhs + rhs;
                    } else if (operation == '-') {
                        result.storage_.native_ = lhs - rhs;
                    } else {
                        result.storage_.native_ = lhs * rhs;
                    }
                }
                return result;
            }
#if defined(__SIZEOF_INT128__)
            if constexpr (SignedRepresentation) {
                __int128_t lhs = a.template extended_native_value<__int128_t>();
                __int128_t rhs = b.template extended_native_value<__int128_t>();
                if (operation == '+') {
                    result.assign_int128(lhs + rhs);
                } else if (operation == '-') {
                    result.assign_int128(lhs - rhs);
                } else {
                    result.assign_int128(lhs * rhs);
                }
            } else {
                __uint128_t lhs = a.logical_native_value();
                __uint128_t rhs = b.logical_native_value();
                if (operation == '+') {
                    result.assign_uint128(lhs + rhs);
                } else if (operation == '-') {
                    result.assign_uint128(lhs - rhs);
                } else {
                    result.assign_uint128(lhs * rhs);
                }
            }
            return result;
#endif
        }

        NativeBuffer result_buffer{};
        typename DynInt<Sa>::NativeBuffer a_buffer{};
        typename DynInt<Sb>::NativeBuffer b_buffer{};
        auto output = result.physical_mut(result_buffer);
        auto lhs = a.physical_cref(a_buffer);
        auto rhs = b.physical_cref(b_buffer);
        if (operation == '+') {
            add_extended<Sa, Sb>(output, lhs, rhs);
        } else if (operation == '-') {
            sub_extended<Sa, Sb>(output, lhs, rhs);
        } else {
            multiply_extended<Sa, Sb>(output, lhs, rhs);
        }
        result.finish_output(result_buffer);
        return result;
    }

    std::pair<DynInt, DynInt> divrem(DynInt const& rhs) const {
        return divide(*this, rhs, false);
    }

    std::pair<DynInt, DynInt> divmod(DynInt const& rhs) const
        requires SignedRepresentation
    {
        return divide(*this, rhs, true);
    }

    DynInt mod(DynInt const& rhs) const
        requires SignedRepresentation
    {
        return divmod(rhs).second;
    }

    template <bool Sa, bool Sb>
    static std::pair<DynInt, DynInt> divide(
        DynInt<Sa> const& a, DynInt<Sb> const& b, bool modulo
    ) {
        static_assert(Sa == Sb ? Sa == SignedRepresentation : SignedRepresentation);
        size_t const quotient_width = a.width_ + ((Sa && !Sb) ? 0 : 1);
        // The remainder of a signed dividend and an unsigned divisor has a magnitude of up
        // to b.width_ bits and a sign.
        size_t const remainder_width = b.width_ + ((Sa && !Sb) ? 1 : 0);
        if (a.is_native() && b.is_native()) {
            if constexpr (Sa != Sb) {
                assert(!modulo);
                NativeUInt lhs = a.template extended_native_value<NativeUInt>();
                NativeUInt rhs = b.template extended_native_value<NativeUInt>();
                bool lhs_negative = false;
                bool rhs_negative = false;
                if constexpr (Sa) {
                    lhs_negative = static_cast<NativeSInt>(lhs) < 0;
                    if (lhs_negative) {
                        lhs = NativeUInt{0} - lhs;
                    }
                } else {
                    rhs_negative = static_cast<NativeSInt>(rhs) < 0;
                    if (rhs_negative) {
                        rhs = NativeUInt{0} - rhs;
                    }
                }
                if (rhs == 0) {
                    throw std::domain_error("Division by zero");
                }
                return {
                    from_magnitude(lhs / rhs, lhs_negative != rhs_negative, quotient_width),
                    from_magnitude(lhs % rhs, lhs_negative, remainder_width)
                };
            } else if constexpr (SignedRepresentation) {
                NativeSInt lhs = static_cast<NativeSInt>(a.storage_.native_);
                NativeSInt rhs = static_cast<NativeSInt>(b.storage_.native_);
                if (rhs == 0) {
                    throw std::domain_error("Division by zero");
                }
                if (lhs == std::numeric_limits<NativeSInt>::min() && rhs == -1) {
                    return {
                        DynInt(NativeUInt{1} << (sbo_bits - 1), a.width_ + 1),
                        DynInt(NativeSInt{0}, b.width_)
                    };
                }
                NativeSInt quotient = lhs / rhs;
                NativeSInt remainder = lhs % rhs;
                if (modulo && remainder != 0 && (lhs < 0) != (rhs < 0)) {
                    --quotient;
                    remainder += rhs;
                }
                return {DynInt(quotient, a.width_ + 1), DynInt(remainder, b.width_)};
            } else {
                NativeUInt lhs = a.logical_native_value();
                NativeUInt rhs = b.logical_native_value();
                if (rhs == 0) {
                    throw std::domain_error("Division by zero");
                }
                return {DynInt(lhs / rhs, a.width_ + 1), DynInt(lhs % rhs, b.width_)};
            }
        }
        size_t lhs_limbs = a.num_words() * limbs_per_word;
        size_t rhs_limbs = b.num_words() * limbs_per_word;
        DynInt quotient(quotient_width);
        DynInt remainder(remainder_width);
        OwnedDivScratch scratch = make_owned_div_scratch(lhs_limbs, rhs_limbs);
        NativeBuffer quotient_buffer{};
        NativeBuffer remainder_buffer{};
        typename DynInt<Sa>::NativeBuffer a_buffer{};
        typename DynInt<Sb>::NativeBuffer b_buffer{};
        auto quotient_view = quotient.physical_mut(quotient_buffer);
        auto remainder_view = remainder.physical_mut(remainder_buffer);
        auto lhs = a.physical_cref(a_buffer);
        auto rhs = b.physical_cref(b_buffer);
        if constexpr (Sa != Sb) {
            assert(!modulo);
            divide_signed<Sa, Sb>(quotient_view, remainder_view, lhs, rhs, scratch.view);
        } else if constexpr (SignedRepresentation) {
            if (modulo) {
                divide_modulo(quotient_view, remainder_view, lhs, rhs, scratch.view);
            } else {
                divide_signed(quotient_view, remainder_view, lhs, rhs, scratch.view);
            }
        } else {
            divide_unsigned(quotient_view, remainder_view, lhs, rhs, scratch.view);
        }
        quotient.finish_output(quotient_buffer);
        remainder.finish_output(remainder_buffer);
        return {std::move(quotient), std::move(remainder)};
    }

    template <bool SourceSigned>
    static DynInt growing_negate(DynInt<SourceSigned> const& value)
        requires SignedRepresentation
    {
        size_t result_width = value.width_ + 1;
        if (value.is_native()) {
            DynInt result(result_width);
            if (result.is_native()) {
                NativeSInt operand;
                if constexpr (SourceSigned) {
                    operand = static_cast<NativeSInt>(value.storage_.native_);
                } else {
                    operand = static_cast<NativeSInt>(value.logical_native_value());
                }
                result.storage_.native_ = static_cast<NativeUInt>(-operand);
                return result;
            }
#if defined(__SIZEOF_INT128__)
            __int128_t operand;
            if constexpr (SourceSigned) {
                operand = static_cast<NativeSInt>(value.storage_.native_);
            } else {
                operand = static_cast<__int128_t>(value.logical_native_value());
            }
            result.assign_int128(-operand);
            return result;
#endif
        }
        DynInt result(value, result_width);
        detail::negate(WordSpan{result.heap_words(), result.physical_width()});
        return result;
    }

  private:
    size_t width_;
    union Storage {
        NativeUInt native_;
        std::unique_ptr<Word[]> heap_;

        constexpr Storage() : native_(0) {}
        ~Storage() {}
    } storage_;

    using NativeBuffer = std::array<Word, 1>;

    bool is_native() const { return width_ <= sbo_bits; }

    void initialize_storage() {
        if (is_native()) {
            storage_.native_ = 0;
        } else {
            std::construct_at(&storage_.heap_, std::make_unique<Word[]>(num_words()));
        }
    }

    void destroy_storage() {
        if (!is_native()) {
            std::destroy_at(&storage_.heap_);
        }
    }

    std::span<Word> heap_words() {
        assert(!is_native());
        return {storage_.heap_.get(), num_words()};
    }
    std::span<Word const> heap_words() const {
        assert(!is_native());
        return {storage_.heap_.get(), num_words()};
    }

    Word low_word() const { return width_ == 0 ? Word{0} : word(0); }

    NativeUInt native_mask() const {
        return width_ == 0        ? NativeUInt{0}
             : width_ == sbo_bits ? ~NativeUInt{0}
                                  : (NativeUInt{1} << width_) - 1;
    }

    NativeUInt logical_native_value() const { return storage_.native_ & native_mask(); }

    template <typename Target>
    Target extended_native_value() const {
        if constexpr (SignedRepresentation) {
            return static_cast<Target>(static_cast<NativeSInt>(storage_.native_));
        } else {
            return static_cast<Target>(logical_native_value());
        }
    }

    static DynInt from_magnitude(NativeUInt magnitude, bool negative, size_t width)
        requires SignedRepresentation
    {
        DynInt result(width);
        NativeUInt const low = negative ? NativeUInt{0} - magnitude : magnitude;
        if (result.is_native()) {
            result.storage_.native_ = low;
        } else {
            auto words = result.heap_words();
            words[0] = low;
            Word const extension = negative && magnitude != 0 ? ~Word{0} : Word{0};
            for (size_t i = 1; i < words.size(); ++i) {
                words[i] = extension;
            }
        }
        return result;
    }

    template <typename IntT>
    static NativeUInt native_from_value(IntT value) {
        if constexpr (SignedRepresentation) {
            return static_cast<NativeUInt>(static_cast<NativeSInt>(value));
        } else {
            return static_cast<NativeUInt>(value);
        }
    }

    NativeUInt native_from_logical_bits(NativeUInt value) const {
        NativeUInt const mask = native_mask();
        value &= mask;
        if constexpr (SignedRepresentation) {
            if (width_ != 0 && width_ != sbo_bits) {
                NativeUInt const sign = NativeUInt{1} << (width_ - 1);
                value = (value ^ sign) - sign;
            }
        }
        return value;
    }

    Word native_physical_word() const {
        if constexpr (SignedRepresentation) {
            return static_cast<Word>(static_cast<NativeSInt>(storage_.native_));
        } else {
            return static_cast<Word>(storage_.native_);
        }
    }

    template <typename IntT>
        requires(std::is_integral_v<IntT> && sizeof(IntT) <= sizeof(Word))
    void assign_native(IntT value) {
        if (is_native()) {
            storage_.native_ = native_from_value(value);
            return;
        }
        storage_.heap_[0] = static_cast<Word>(value);
        Word extension = 0;
        if constexpr (std::is_signed_v<IntT>) {
            extension = value < 0 ? ~Word{0} : Word{0};
        }
        for (size_t i = 1; i < num_words(); ++i) {
            storage_.heap_[i] = extension;
        }
    }

#if defined(__SIZEOF_INT128__)
    void assign_int128(__int128_t value) {
        if (is_native()) {
            storage_.native_ = native_from_value(value);
            return;
        }
        storage_.heap_[0] = static_cast<Word>(value);
        if (num_words() > 1) {
            storage_.heap_[1] =
                static_cast<Word>(static_cast<__uint128_t>(value) >> word_bits);
        }
        Word extension = value < 0 ? ~Word{0} : Word{0};
        for (size_t i = 2; i < num_words(); ++i) {
            storage_.heap_[i] = extension;
        }
    }

    void assign_uint128(__uint128_t value) {
        if (is_native()) {
            storage_.native_ = native_from_value(value);
            return;
        }
        storage_.heap_[0] = static_cast<Word>(value);
        if (num_words() > 1) {
            storage_.heap_[1] = static_cast<Word>(value >> word_bits);
        }
        for (size_t i = 2; i < num_words(); ++i) {
            storage_.heap_[i] = 0;
        }
    }
#endif

    WordConstSpan logical_cref() const { return WordConstSpan{heap_words(), width_}; }
    WordConstSpan logical_cref(NativeBuffer& buffer) const {
        return WordConstSpan{physical_cref(buffer).data(), width_};
    }
    WordSpan logical_mut() { return WordSpan{heap_words(), width_}; }

    WordConstSpan physical_cref(NativeBuffer& buffer) const {
        if (is_native()) {
            buffer[0] = width_ == 0 ? Word{0} : native_physical_word();
            return WordConstSpan{
                std::span<Word const>{buffer}.first(num_words()), physical_width()
            };
        }
        return WordConstSpan{heap_words(), physical_width()};
    }

    WordSpan physical_mut(NativeBuffer& buffer) {
        if (is_native()) {
            buffer[0] = width_ == 0 ? Word{0} : native_physical_word();
            return WordSpan{std::span<Word>{buffer}.first(num_words()), physical_width()};
        }
        return WordSpan{heap_words(), physical_width()};
    }

    void finish_output(NativeBuffer const& buffer) {
        if (is_native() && width_ != 0) {
            storage_.native_ = static_cast<NativeUInt>(buffer[0]);
        }
    }

    void canonicalize_padding_bits() {
        if (is_native()) {
            storage_.native_ = native_from_logical_bits(storage_.native_);
            return;
        }
        if (width_ == physical_width()) {
            return;
        }
        unsigned valid_bits = width_ % word_bits;
        Word mask = (Word{1} << valid_bits) - 1;
        Word& top = storage_.heap_[num_words() - 1];
        if constexpr (SignedRepresentation) {
            Word extension = Word{0} - ((top >> (valid_bits - 1)) & Word{1});
            top = (top & mask) | (extension & ~mask);
        } else {
            top &= mask;
        }
    }

    bool less(DynInt const& other) const {
        if (is_native() && other.is_native()) {
            if constexpr (SignedRepresentation) {
                return static_cast<NativeSInt>(storage_.native_)
                     < static_cast<NativeSInt>(other.storage_.native_);
            } else {
                return storage_.native_ < other.storage_.native_;
            }
        }
        NativeBuffer a_buffer{};
        NativeBuffer b_buffer{};
        auto a = physical_cref(a_buffer);
        auto b = other.physical_cref(b_buffer);
        if constexpr (SignedRepresentation) {
            return scompare(a, b) < 0;
        } else {
            return ucompare(a, b) < 0;
        }
    }

    bool words_equal(DynInt const& other) const {
        auto a = heap_words();
        auto b = other.heap_words();
        for (size_t i = 0; i < a.size(); ++i) {
            if (a[i] != b[i]) {
                return false;
            }
        }
        return true;
    }

    template <bool OtherSigned>
    void check_same_width(DynInt<OtherSigned> const& other) const {
        if (width_ != other.width_) {
            throw std::invalid_argument("bit width mismatch");
        }
    }
};

template <size_t W, bool SignedRepresentation>
DynInt(Int<W, SignedRepresentation> const&) -> DynInt<SignedRepresentation>;

template <size_t W, bool SignedRepresentation>
template <char Op, bool OtherSigned>
void Int<W, SignedRepresentation>::assign_bitwise(DynInt<OtherSigned> const& other) {
    if (other.width_ != W) {
        throw std::invalid_argument("bit width mismatch");
    }
    NativeBuffer buffer{};
    if constexpr (!is_wide && W > 0) {
        buffer = native_word_array();
    }
    typename DynInt<OtherSigned>::NativeBuffer other_buffer{};
    auto dst = physical_mut(buffer);
    auto src = other.physical_cref(other_buffer);
    bitwise_assign<Op>(dst, WordConstSpan{src.data(), dst.bit_width()});
    finish_output(buffer);
    canonicalize_padding();
}

template <size_t W, bool SignedRepresentation>
template <bool OtherSigned>
Int<W, SignedRepresentation>::Int(DynInt<OtherSigned> const& other) {
    if (other.width_ != W) {
        throw std::invalid_argument("bit width mismatch");
    }
    NativeBuffer buffer{};
    typename DynInt<OtherSigned>::NativeBuffer other_buffer{};
    auto dst = physical_mut(buffer);
    auto src = other.physical_cref(other_buffer);
    copy_bits(dst, WordConstSpan{src.data(), dst.bit_width()});
    finish_output(buffer);
    canonicalize_padding();
}

using DynUInt = DynInt<false>;
using DynSInt = DynInt<true>;

template <NativeInteger T>
DynInt<std::is_signed_v<T>> dyn_native_operand(T value) {
    return {value, native_bit_length<T>};
}

inline DynUInt operator+(DynUInt const& a, DynUInt const& b) {
    return DynUInt::arithmetic(a, b, std::max(a.size(), b.size()) + 1, '+');
}
inline DynSInt operator+(DynSInt const& a, DynSInt const& b) {
    return DynSInt::arithmetic(a, b, std::max(a.size(), b.size()) + 1, '+');
}
inline DynSInt operator-(DynUInt const& a, DynUInt const& b) {
    return DynSInt::arithmetic(a, b, std::max(a.size(), b.size()) + 1, '-');
}
inline DynSInt operator-(DynSInt const& a, DynSInt const& b) {
    return DynSInt::arithmetic(a, b, std::max(a.size(), b.size()) + 1, '-');
}
inline DynUInt operator*(DynUInt const& a, DynUInt const& b) {
    return DynUInt::arithmetic(a, b, a.size() + b.size(), '*');
}
inline DynSInt operator*(DynSInt const& a, DynSInt const& b) {
    return DynSInt::arithmetic(a, b, a.size() + b.size(), '*');
}

inline DynUInt operator/(DynUInt const& a, DynUInt const& b) { return a.divrem(b).first; }
inline DynSInt operator/(DynSInt const& a, DynSInt const& b) { return a.divrem(b).first; }
inline DynUInt operator%(DynUInt const& a, DynUInt const& b) { return a.divrem(b).second; }
inline DynSInt operator%(DynSInt const& a, DynSInt const& b) { return a.divrem(b).second; }

inline DynSInt operator+(DynUInt const& a, DynSInt const& b) {
    return DynSInt::arithmetic(a, b, std::max(a.size() + 1, b.size()) + 1, '+');
}
inline DynSInt operator+(DynSInt const& a, DynUInt const& b) {
    return DynSInt::arithmetic(a, b, std::max(a.size(), b.size() + 1) + 1, '+');
}
inline DynSInt operator-(DynUInt const& a, DynSInt const& b) {
    return DynSInt::arithmetic(a, b, std::max(a.size() + 1, b.size()) + 1, '-');
}
inline DynSInt operator-(DynSInt const& a, DynUInt const& b) {
    return DynSInt::arithmetic(a, b, std::max(a.size(), b.size() + 1) + 1, '-');
}
inline DynSInt operator*(DynUInt const& a, DynSInt const& b) {
    return DynSInt::arithmetic(a, b, a.size() + b.size(), '*');
}
inline DynSInt operator*(DynSInt const& a, DynUInt const& b) {
    return DynSInt::arithmetic(a, b, a.size() + b.size(), '*');
}
inline DynSInt operator/(DynUInt const& a, DynSInt const& b) {
    return DynSInt::divide(a, b, false).first;
}
inline DynSInt operator/(DynSInt const& a, DynUInt const& b) {
    return DynSInt::divide(a, b, false).first;
}
inline DynSInt operator%(DynUInt const& a, DynSInt const& b) {
    return DynSInt::divide(a, b, false).second;
}
inline DynSInt operator%(DynSInt const& a, DynUInt const& b) {
    return DynSInt::divide(a, b, false).second;
}

inline DynSInt operator-(DynSInt const& a) { return DynSInt::growing_negate(a); }
inline DynSInt operator-(DynUInt const& a) { return DynSInt::growing_negate(a); }

inline DynSInt abs(DynSInt const& a) {
    return a.is_negative() ? -a : DynSInt(a, a.size() + 1);
}

}  // namespace coconext::types::detail

#endif  // COCONEXT_DETAIL_DYN_BIGINT_HPP

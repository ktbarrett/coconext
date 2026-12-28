// LCOV_EXCL_BR_START
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <ranges>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_set>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include <coconext/types/dyn_signed.hpp>
#include <coconext/types/signed.hpp>
#include <coconext/types/unsigned.hpp>

using coconext::types::Bit;
using coconext::types::BitArray;
using coconext::types::BitVector;
using coconext::types::Direction;
using coconext::types::DynSigned;
using coconext::types::DynUnsigned;
using coconext::types::Range;
using coconext::types::Signed;
using coconext::types::Unsigned;
using coconext::types::detail::DynSInt;
using coconext::types::detail::DynUInt;
namespace detail = coconext::types::detail;

template <typename T>
class DynIntegerIteration : public testing::Test {};

using DynIntegerTypes = testing::Types<DynUnsigned, DynSigned>;
TYPED_TEST_SUITE(DynIntegerIteration, DynIntegerTypes);

TYPED_TEST(DynIntegerIteration, forward_reverse_and_mutation) {
    static_assert(std::ranges::random_access_range<TypeParam>);
    static_assert(std::ranges::random_access_range<TypeParam const>);
    static_assert(std::ranges::sized_range<TypeParam>);
    static_assert(std::same_as<std::ranges::range_value_t<TypeParam>, Bit>);

    for (size_t width : {8u, 65u, 129u}) {
        SCOPED_TRACE(width);
        TypeParam value(10, width);
        std::string const expected = std::string(width - 4, '0') + "1010";
        std::string forward;
        for (auto bit : value) {
            forward += static_cast<char>(bit);
        }
        EXPECT_EQ(forward, expected);
        forward.clear();
        for (auto bit : std::as_const(value)) {
            forward += static_cast<char>(bit);
        }
        EXPECT_EQ(forward, expected);
        std::string reverse;
        for (auto it = value.rbegin(); it != value.rend(); ++it) {
            reverse += static_cast<char>(*it);
        }
        EXPECT_EQ(reverse, std::string(expected.rbegin(), expected.rend()));
        reverse.clear();
        for (auto it = std::as_const(value).rbegin(); it != std::as_const(value).rend();
             ++it)
        {
            reverse += static_cast<char>(*it);
        }
        EXPECT_EQ(reverse, std::string(expected.rbegin(), expected.rend()));
        EXPECT_EQ(value.end() - value.begin(), static_cast<std::ptrdiff_t>(width));
        EXPECT_EQ(static_cast<Bit>(value.begin()[width - 4]), Bit::_1);
        *value.begin() = Bit::_1;
        *value.rbegin() = Bit::_1;
        EXPECT_TRUE(value.index(width - 1));
        EXPECT_TRUE(value.index(0));
        EXPECT_EQ(value.size(), width);
    }
}

TYPED_TEST(DynIntegerIteration, empty) {
    TypeParam empty{DynUInt(0)};
    EXPECT_EQ(empty.begin(), empty.end());
    EXPECT_EQ(empty.rbegin(), empty.rend());
    EXPECT_EQ(std::as_const(empty).begin(), std::as_const(empty).end());
    EXPECT_EQ(std::as_const(empty).rbegin(), std::as_const(empty).rend());
}

TYPED_TEST(DynIntegerIteration, stored_ranges_and_indexing) {
    static_assert(coconext::types::RangedSequence<TypeParam, Bit>);
    static_assert(coconext::types::RangedSequence<TypeParam const, Bit>);
    for (Range range :
         {
             Range{12, Direction::DOWNTO, 5},
             Range{-4, Direction::TO,     3}
    })
    {
        auto value = BitVector("00001010", range).as<TypeParam>();
        EXPECT_EQ(value.range(), range);
        EXPECT_EQ(value.size(), 8u);
        std::string bits;
        for (auto index : range) {
            bits += static_cast<char>(std::as_const(value)[index]);
        }
        EXPECT_EQ(bits, "00001010");
        EXPECT_EQ(coconext::types::to_string(value), bits);
        value[range.left] = Bit::_1;
        value[range.right] = Bit::_1;
        EXPECT_EQ(coconext::types::to_string(value), "10001011");
        EXPECT_TRUE(value.index(range.left));
        EXPECT_THROW((void)value[100], std::out_of_range);
        EXPECT_THROW((void)std::as_const(value)[100], std::out_of_range);

        TypeParam copy = value;
        copy[range.left] = Bit::_0;
        EXPECT_EQ(copy.range(), range);
        EXPECT_EQ(value[range.left], Bit::_1);
        TypeParam assigned(0, 1);
        assigned = value;
        EXPECT_EQ(assigned.range(), range);
        EXPECT_EQ(coconext::types::to_string(assigned), "10001011");
        auto restored = std::move(assigned).template as<BitVector>();
        EXPECT_EQ(restored.range(), range);
        EXPECT_EQ(coconext::types::to_string(restored), "10001011");
        auto round_trip = std::move(restored).template as<TypeParam>();
        EXPECT_EQ(round_trip.range(), range);
    }
    Range const empty_range{3, Direction::DOWNTO, 4};
    TypeParam empty(empty_range);
    EXPECT_EQ(empty.range(), empty_range);
    EXPECT_EQ(empty.size(), 0u);
    EXPECT_EQ(empty.begin(), empty.end());
    EXPECT_EQ(TypeParam(10, 8).range(), (Range{7, Direction::DOWNTO, 0}));
    EXPECT_THROW((TypeParam(DynUInt(1, 7), Range{7, 0})), std::invalid_argument);
    EXPECT_THROW((TypeParam(1, empty_range)), std::invalid_argument);

    Range const ascending{-4, Direction::TO, 3};
    EXPECT_THROW((TypeParam(10, ascending)), std::invalid_argument);
    EXPECT_THROW((TypeParam(Unsigned<4>(1), ascending)), std::invalid_argument);
}

TYPED_TEST(DynIntegerIteration, operations_preserve_operand_ranges) {
    Range const range{3, Direction::DOWNTO, -4};
    TypeParam value(10, range);
    TypeParam rhs(3, Range{12, Direction::DOWNTO, 5});
    EXPECT_EQ((value << 1).range(), range);
    EXPECT_EQ((value >> 1).range(), range);
    EXPECT_EQ((value << 10).range(), range);
    EXPECT_EQ((value >> 10).range(), range);
    EXPECT_EQ((value % rhs).range(), rhs.range());
    EXPECT_EQ((value + rhs).range(), (Range{8, Direction::DOWNTO, 0}));
    EXPECT_EQ((value * rhs).range(), (Range{15, Direction::DOWNTO, 0}));
    value += rhs;
    value -= rhs;
    value *= rhs;
    value /= rhs;
    value %= rhs;
    value <<= 1;
    value >>= 1;
    EXPECT_EQ(value.range(), range);
    EXPECT_EQ(static_cast<long long>(value), 1);
}

TYPED_TEST(DynIntegerIteration, bitwise_operations_return_bit_vector) {
    auto value = BitVector("00001010", Range{-4, Direction::TO, 3}).as<TypeParam>();
    TypeParam rhs(3, Range{12, Direction::DOWNTO, 5});
    static_assert(std::same_as<decltype(value | rhs), BitVector>);
    static_assert(std::same_as<decltype(value & rhs), BitVector>);
    static_assert(std::same_as<decltype(value ^ rhs), BitVector>);
    static_assert(std::same_as<decltype(~value), BitVector>);
    EXPECT_EQ(value | rhs, BitVector("00001011"));
    EXPECT_EQ(value & rhs, BitVector("00000010"));
    EXPECT_EQ(value ^ rhs, BitVector("00001001"));
    EXPECT_EQ(~value, BitVector("11110101"));
}

TEST(DynInt, wide_integer_reinterpretation_preserves_range) {
    for (Range range :
         {
             Range{65,  Direction::DOWNTO, -64},
             Range{-64, Direction::TO,     65 }
    })
    {
        std::string const pattern = "1" + std::string(125, '0') + "1010";
        auto signed_value = BitVector(pattern, range).as<DynSigned>();
        EXPECT_EQ(signed_value.range(), range);
        EXPECT_EQ(coconext::types::to_string(signed_value), pattern);
        auto unsigned_value = std::move(signed_value).as<DynUnsigned>();
        EXPECT_EQ(unsigned_value.range(), range);
        EXPECT_EQ(coconext::types::to_string(unsigned_value), pattern);
        auto restored = std::move(unsigned_value).as<BitVector>();
        EXPECT_EQ(restored.range(), range);
        EXPECT_EQ(coconext::types::to_string(restored), pattern);
    }
}

TEST(DynInt, signed_iteration_preserves_twos_complement) {
    for (size_t width : {8u, 65u, 129u}) {
        DynSigned const value(-10, width);
        std::string bits;
        for (auto bit : value) {
            bits += static_cast<char>(bit);
        }
        EXPECT_EQ(bits, std::string(width - 4, '1') + "0110");
    }
}

template <typename Target, typename Source>
concept CanReinterpret =
    requires(Source&& source) { std::move(source).template as<Target>(); };

template <typename Target, typename Source>
concept CanReinterpretLvalue = requires(Source& source) { source.template as<Target>(); };

template <typename Source>
concept CanDeferLvalue = requires(Source& source) { source.as(); };

static_assert(CanReinterpret<DynUnsigned, BitVector>);
static_assert(CanReinterpret<BitVector, DynSigned>);
static_assert(CanReinterpret<BitArray<65>, BitVector>);
static_assert(CanReinterpret<BitVector, BitArray<65>>);
static_assert(CanReinterpretLvalue<DynUnsigned, BitVector>);
static_assert(CanDeferLvalue<BitVector>);
static_assert(std::is_convertible_v<decltype(std::declval<BitVector>().as()), DynUnsigned>);
static_assert(
    std::is_convertible_v<decltype(std::declval<BitVector>().as()), BitArray<65>>
);
static_assert(!std::is_constructible_v<DynUnsigned, BitVector>);
static_assert(!detail::HasStorage<int>);
static_assert(detail::HasStaticStorage<BitArray<65>>);
static_assert(!detail::HasDynamicStorage<BitArray<65>>);
static_assert(detail::HasDynamicStorage<BitVector>);
static_assert(detail::HasDynamicStorage<DynUnsigned>);
static_assert(
    std::same_as<decltype(std::declval<BitVector>().as<DynUnsigned>()), DynUnsigned>
);

TEST(DynInt, runtime_width_storage_and_formatting) {
    static_assert(std::is_same_v<DynUInt::NativeUInt, std::uint64_t>);
    static_assert(std::is_same_v<DynUInt::NativeSInt, std::int64_t>);
    static_assert(DynUInt::sbo_bits == 64);
    static_assert(DynSInt::sbo_bits == 64);
    static_assert(sizeof(DynUInt) == sizeof(size_t) + sizeof(uint64_t));
    static_assert(std::is_nothrow_constructible_v<DynUInt, DynSInt&&>);
    static_assert(std::is_nothrow_constructible_v<DynSInt, DynUInt&&>);

    DynUInt native_value(uint64_t{12345}, DynUInt::sbo_bits);
    DynUInt heap_value(uint64_t{12345}, DynUInt::sbo_bits + 1);
    EXPECT_EQ(native_value.to_decimal_string(), "12345");
    EXPECT_EQ(heap_value.to_decimal_string(), "12345");
    EXPECT_EQ(native_value.popcount(), heap_value.popcount());

    DynUInt wide(
        "0000_0000_0000_0000_0000_0000_0000_0000_0000_0000_0001_0010"
        "0011_0100_0101_0110_0111_1000_1001_0000_1010_1011_1100_1101"
        "1110_1111_0001_0001_0010_0010_0011_0011_0100_0100_0101_0101"
        "0110_0110_0111_0111_1000_1000_1010_1010_1011_1011_1100_1100"
        "1101_1101",
        200
    );
    EXPECT_EQ(
        wide.to_hexadecimal_string(), "00000000001234567890abcdef1122334455667788aabbccdd"
    );
    EXPECT_EQ(wide.to_decimal_string(), "103929005307927756724023193881144724129310297309");
    EXPECT_EQ(DynSInt(std::string(200, '1'), 200).to_decimal_string(), "-1");

    EXPECT_EQ(DynSInt(-1, 12).popcount(), 12u);
    EXPECT_EQ(DynSInt(-1, 12).count_leading_zeros(), 0u);
    EXPECT_EQ(DynUInt(1, DynUInt::sbo_bits + 1).count_leading_zeros(), DynUInt::sbo_bits);

    EXPECT_FALSE(DynSInt(0).is_negative());
    EXPECT_FALSE(DynSInt(0, 12).is_negative());
    EXPECT_TRUE(DynSInt(-1, 12).is_negative());
    EXPECT_FALSE(DynSInt(1, 200).is_negative());
    EXPECT_TRUE(DynSInt(-1, 200).is_negative());
}

TEST(DynInt, word_access_canonicalizes_padding) {
    DynUInt narrow(5);
    narrow.set_word(0, ~detail::Word{0});
    EXPECT_EQ(narrow.word(0), 0x1f);

    DynUInt wide(66);
    wide.set_word(0, 0x123456789abcdef0);
    wide.set_word(1, ~detail::Word{0});
    EXPECT_EQ(wide.word(0), 0x123456789abcdef0);
    EXPECT_EQ(wide.word(1), 3);

    DynSInt negative(66);
    negative.set_word(1, 2);
    EXPECT_EQ(negative.word(1), ~detail::Word{0} - 1);
}

TEST(DynInt, native_tier_handles_full_64_bit_values) {
    using NativeUInt = DynUInt::NativeUInt;
    using NativeSInt = DynSInt::NativeSInt;
    constexpr NativeUInt unsigned_max = std::numeric_limits<NativeUInt>::max();
    constexpr NativeSInt signed_min = std::numeric_limits<NativeSInt>::min();

    DynUInt u(unsigned_max, DynUInt::sbo_bits);
    EXPECT_EQ(u.to_decimal_string(), std::to_string(unsigned_max));
    EXPECT_EQ(u.to_hexadecimal_string(), std::string(DynUInt::sbo_bits / 4, 'f'));
    EXPECT_EQ((u >> (DynUInt::sbo_bits - 1)).to_decimal_string(), "1");

    DynSInt s(signed_min, DynSInt::sbo_bits);
    EXPECT_EQ(s.to_decimal_string(), std::to_string(signed_min));
    EXPECT_EQ((s >> (DynSInt::sbo_bits - 1)).to_decimal_string(), "-1");
    EXPECT_LT(s, DynSInt(NativeSInt{-1}, DynSInt::sbo_bits));
}

TEST(DynInt, native_operands_produce_wide_results_without_losing_bits) {
    constexpr uint64_t unsigned_max = std::numeric_limits<uint64_t>::max();

    auto sum = DynUInt(unsigned_max, 64) + DynUInt(uint64_t{1}, 64);
    EXPECT_EQ(sum.size(), 65u);
    EXPECT_EQ(sum.to_decimal_string(), "18446744073709551616");

    auto difference = DynUInt(uint64_t{0}, 64) - DynUInt(unsigned_max, 64);
    EXPECT_EQ(difference.size(), 65u);
    EXPECT_EQ(difference.to_decimal_string(), "-18446744073709551615");

    auto product = DynUInt(unsigned_max, 64) * DynUInt(unsigned_max, 64);
    EXPECT_EQ(product.size(), 128u);
    EXPECT_EQ(product.to_decimal_string(), "340282366920938463426481119284349108225");

    auto quotient = DynUInt(unsigned_max, 64) / DynUInt(uint64_t{3}, 64);
    EXPECT_EQ(quotient.size(), 65u);
    EXPECT_EQ(quotient.to_decimal_string(), "6148914691236517205");

    auto signed_overflow_quotient =
        DynSInt(std::numeric_limits<int64_t>::min(), 64) / DynSInt(int64_t{-1}, 64);
    EXPECT_EQ(signed_overflow_quotient.size(), 65u);
    EXPECT_EQ(signed_overflow_quotient.to_decimal_string(), "9223372036854775808");

    auto signed_sum =
        DynSInt(std::numeric_limits<int64_t>::max(), 64) + DynSInt(int64_t{1}, 64);
    EXPECT_EQ(signed_sum.size(), 65u);
    EXPECT_EQ(signed_sum.to_decimal_string(), "9223372036854775808");

    auto signed_product =
        DynSInt(std::numeric_limits<int64_t>::min(), 64) * DynSInt(int64_t{-1}, 64);
    EXPECT_EQ(signed_product.size(), 128u);
    EXPECT_EQ(signed_product.to_decimal_string(), "9223372036854775808");
}

TEST(DynInt, copy_move_and_conversion_cross_native_boundary) {
    using NativeUInt = DynUInt::NativeUInt;
    constexpr NativeUInt unsigned_max = std::numeric_limits<NativeUInt>::max();
    size_t const native_width = DynUInt::sbo_bits;
    size_t const wide_width = native_width + 1;

    DynUInt native(unsigned_max, native_width);
    DynUInt wide(native, wide_width);
    EXPECT_EQ(wide.to_decimal_string(), std::to_string(unsigned_max));
    EXPECT_FALSE(wide.get_bit(native_width));

    DynUInt wide_copy(wide);
    wide_copy.set_bit(0, false);
    EXPECT_TRUE(wide.get_bit(0));
    EXPECT_FALSE(wide_copy.get_bit(0));
    DynUInt wide_move(std::move(wide_copy));
    EXPECT_EQ(wide_move.to_decimal_string(), std::to_string(unsigned_max - 1));

    DynUInt native_copy(wide, native_width);
    DynUInt native_move(std::move(native_copy));
    EXPECT_EQ(native_move.to_decimal_string(), std::to_string(unsigned_max));

    DynUInt assigned_native(uint64_t{0}, wide_width);
    assigned_native = DynUInt(uint64_t{17}, native_width);
    EXPECT_EQ(assigned_native.size(), native_width);
    EXPECT_EQ(assigned_native.to_decimal_string(), "17");

    DynUInt assigned_wide(uint64_t{0}, native_width);
    assigned_wide = DynUInt(unsigned_max, wide_width);
    EXPECT_EQ(assigned_wide.size(), wide_width);
    EXPECT_EQ(assigned_wide.to_decimal_string(), std::to_string(unsigned_max));

    DynSInt signed_native(DynSInt::NativeSInt{-1}, native_width);
    DynSInt signed_wide(signed_native, wide_width);
    EXPECT_EQ(signed_wide.to_decimal_string(), "-1");
    EXPECT_EQ(DynSInt(signed_wide, native_width).to_decimal_string(), "-1");
}

TEST(DynInt, cross_signed_heap_move_canonicalizes_aligned_and_unaligned_storage) {
    size_t const unaligned_width = DynUInt::sbo_bits + 1;
    DynUInt unaligned_source(uint64_t{1}, unaligned_width);
    DynSInt unaligned_target(std::move(unaligned_source));
    EXPECT_EQ(unaligned_source.size(), 0u);
    EXPECT_EQ(unaligned_target.to_decimal_string(), "1");

    DynSInt unaligned_signed_source(-1, unaligned_width);
    DynUInt unaligned_unsigned_target(std::move(unaligned_signed_source));
    EXPECT_EQ(unaligned_signed_source.size(), 0u);
    EXPECT_EQ(unaligned_unsigned_target.popcount(), unaligned_width);

    size_t const aligned_width = DynUInt::sbo_bits * 2;
    DynUInt aligned_source(uint64_t{1}, aligned_width);
    DynSInt aligned_target(std::move(aligned_source));
    EXPECT_EQ(aligned_source.size(), 0u);
    EXPECT_EQ(aligned_target.to_decimal_string(), "1");

    DynSInt aligned_signed_source(-1, aligned_width);
    DynUInt aligned_unsigned_target(std::move(aligned_signed_source));
    EXPECT_EQ(aligned_signed_source.size(), 0u);
    EXPECT_EQ(aligned_unsigned_target.popcount(), aligned_width);
}

TEST(DynInt, bitwise_shift_compare_and_truncate) {
    DynUInt a(0x5F3F4AE, 29);
    DynUInt b(0x4FAA413, 29);
    EXPECT_EQ((a & b).to_hexadecimal_string(), "04f2a402");
    EXPECT_EQ((a | b).to_hexadecimal_string(), "05fbf4bf");
    EXPECT_EQ((a ^ b).to_hexadecimal_string(), "010950bd");
    EXPECT_EQ((a >> 9).to_decimal_string(), "195066");

    DynSInt negative(-268435398, 29);
    EXPECT_EQ((negative >> 9).to_decimal_string(), "-524288");
    EXPECT_LT(DynUInt(1, 8), DynUInt(2, 8));
    EXPECT_LT(DynSInt(-1, 8), DynSInt(1, 8));
    EXPECT_NE(DynUInt(1, 8), DynUInt(1, 200));
    EXPECT_THROW(static_cast<void>(DynUInt(1, 8) < DynUInt(2, 200)), std::invalid_argument);
    EXPECT_THROW(
        static_cast<void>(DynSInt(-1, 8) < DynSInt(1, 200)), std::invalid_argument
    );

    EXPECT_EQ(
        DynUInt(uint64_t{0x1234567890ABCDEF}, 200).truncate(32).to_hexadecimal_string(),
        "90abcdef"
    );
    EXPECT_THROW(DynUInt(1, 8).truncate(200), std::invalid_argument);
}

TEST(DynInt, native_operations_preserve_extension_without_signed_overflow) {
    using NativeSInt = DynSInt::NativeSInt;
    constexpr size_t width = DynSInt::sbo_bits - 1;
    constexpr NativeSInt magnitude = NativeSInt{1} << (width - 1);
    constexpr NativeSInt signed_max = magnitude - 1;
    constexpr NativeSInt signed_min = -magnitude;

    auto growing_positive = DynSInt(signed_max, width) + DynSInt(NativeSInt{1}, width);
    EXPECT_EQ(growing_positive.size(), DynSInt::sbo_bits);
    EXPECT_EQ(growing_positive.to_decimal_string(), std::to_string(magnitude));

    auto growing_negative = DynSInt(signed_min, width) + DynSInt(NativeSInt{-1}, width);
    EXPECT_EQ(growing_negative.size(), DynSInt::sbo_bits);
    EXPECT_EQ(growing_negative.to_decimal_string(), std::to_string(signed_min - 1));

    auto shifted_sign = DynSInt(magnitude >> 1, width) << 1;
    EXPECT_EQ(shifted_sign.to_decimal_string(), std::to_string(signed_min));
}

TEST(DynInt, saturation_compares_across_the_storage_boundary) {
    using NativeUInt = DynUInt::NativeUInt;
    using NativeSInt = DynSInt::NativeSInt;
    size_t const native_width = DynUInt::sbo_bits;
    size_t const wide_width = native_width + 1;

    DynUInt wide_unsigned(std::numeric_limits<NativeUInt>::max(), wide_width);
    EXPECT_EQ(
        wide_unsigned.saturate_unsigned(native_width).to_decimal_string(),
        std::to_string(std::numeric_limits<NativeUInt>::max())
    );

    DynSInt wide_positive(std::numeric_limits<NativeUInt>::max(), wide_width);
    EXPECT_EQ(
        wide_positive.saturate_signed(native_width).to_decimal_string(),
        std::to_string(std::numeric_limits<NativeSInt>::max())
    );

    DynSInt below_native_min = DynSInt(std::numeric_limits<NativeSInt>::min(), native_width)
                             - DynSInt(NativeSInt{1}, native_width);
    EXPECT_EQ(
        below_native_min.saturate_signed(native_width).to_decimal_string(),
        std::to_string(std::numeric_limits<NativeSInt>::min())
    );
}

// Growing arithmetic handles differing widths natively -- that is the whole
// point -- so mismatched operands are ordinary here, not an error.
TEST(DynInt, growing_arithmetic_accepts_mixed_widths) {
    DynUInt a(uint64_t{200}, 8);
    DynUInt b(uint64_t{1000}, 16);

    auto sum = a + b;
    EXPECT_EQ(sum.size(), 17u);
    EXPECT_EQ(sum.to_decimal_string(), "1200");

    auto prod = a * b;
    EXPECT_EQ(prod.size(), 24u);
    EXPECT_EQ(prod.to_decimal_string(), "200000");

    // Unsigned subtraction borrows into the extra bit instead of wrapping.
    EXPECT_EQ((a - b).to_decimal_string(true), "-800");

    auto [quotient, remainder] = a.divrem(DynUInt(uint64_t{3}, 200));
    EXPECT_EQ(quotient.size(), 9u);
    EXPECT_EQ(remainder.size(), 200u);
    EXPECT_EQ(quotient.to_decimal_string(), "66");
    EXPECT_EQ(remainder.to_decimal_string(), "2");
}

TEST(DynInt, signed_growing_arithmetic) {
    DynSInt neg(int8_t{-56}, 8);
    DynSInt pos(int8_t{100}, 8);
    DynSInt neg3(int8_t{-3}, 8);
    DynSInt pos56(int8_t{56}, 8);

    EXPECT_EQ((neg + pos).to_decimal_string(true), "44");
    EXPECT_EQ((neg * pos).to_decimal_string(true), "-5600");
    EXPECT_EQ((-neg).to_decimal_string(true), "56");
    EXPECT_EQ(detail::abs(neg).to_decimal_string(true), "56");

    // rem follows the dividend's sign, mod the divisor's.
    EXPECT_EQ((neg % pos).to_decimal_string(true), "-56");
    EXPECT_EQ(neg.mod(pos).to_decimal_string(true), "44");
    EXPECT_EQ((pos56 % neg3).to_decimal_string(true), "2");
    EXPECT_EQ(pos56.mod(neg3).to_decimal_string(true), "-1");

    DynSInt wide_neg(int64_t{-17}, 200);
    auto [truncated, rem] = wide_neg.divrem(DynSInt(int64_t{5}, 8));
    auto [floored, mod] = wide_neg.divmod(DynSInt(int64_t{5}, 8));
    EXPECT_EQ(truncated.to_decimal_string(true), "-3");
    EXPECT_EQ(rem.to_decimal_string(true), "-2");
    EXPECT_EQ(floored.to_decimal_string(true), "-4");
    EXPECT_EQ(mod.to_decimal_string(true), "3");

    auto [negative_divisor_q, negative_divisor_r] = DynSInt(17, 200).divrem(DynSInt(-5, 8));
    EXPECT_EQ(negative_divisor_q.to_decimal_string(true), "-3");
    EXPECT_EQ(negative_divisor_r.to_decimal_string(true), "2");

    auto [both_negative_q, both_negative_r] = DynSInt(-17, 200).divrem(DynSInt(-5, 8));
    EXPECT_EQ(both_negative_q.to_decimal_string(true), "3");
    EXPECT_EQ(both_negative_r.to_decimal_string(true), "-2");

    auto [smaller_q, smaller_r] = DynSInt(-5, 8).divrem(DynSInt(-17, 200));
    EXPECT_EQ(smaller_q.to_decimal_string(true), "0");
    EXPECT_EQ(smaller_r.to_decimal_string(true), "-5");

    auto [equal_q, equal_r] = DynSInt(-5, 8).divrem(DynSInt(-5, 200));
    EXPECT_EQ(equal_q.to_decimal_string(true), "1");
    EXPECT_EQ(equal_r.to_decimal_string(true), "0");

    // The extra quotient bit keeps signed_min / -1 representable.
    DynSInt min_val(int8_t{-128}, 8);
    DynSInt minus_one(int8_t{-1}, 8);
    EXPECT_EQ((min_val / minus_one).to_decimal_string(true), "128");
}

TEST(DynInt, signed_and_unsigned_have_distinct_values) {
    static_assert(!std::is_same_v<DynUInt, DynSInt>);
    static_assert(sizeof(DynUInt) == sizeof(DynSInt));

    DynUInt unsigned_negative_pattern(0x1FF, 9);
    DynSInt signed_negative_pattern(-1, 9);
    EXPECT_EQ(unsigned_negative_pattern.to_decimal_string(), "511");
    EXPECT_EQ(signed_negative_pattern.to_decimal_string(), "-1");

    DynUInt wide_unsigned(DynSInt(-1, 129), 129);
    DynSInt wide_signed(-1, 129);
    EXPECT_EQ(wide_unsigned, ~DynUInt(129));
    EXPECT_EQ(wide_signed.to_decimal_string(), "-1");

    DynUInt converted_wide_unsigned(DynUInt(0xFF, 8), 129);
    DynSInt converted_wide_signed(DynSInt(-1, 8), 129);
    EXPECT_EQ(converted_wide_unsigned.to_decimal_string(), "255");
    EXPECT_EQ(converted_wide_signed.to_decimal_string(), "-1");

    DynSInt sign_bit(0, 9);
    sign_bit.set_bit(8, true);
    EXPECT_EQ(sign_bit.to_decimal_string(), "-256");
    sign_bit.set_bit(8, false);
    EXPECT_EQ(sign_bit.to_decimal_string(), "0");
    EXPECT_THROW(sign_bit.set_bit(9, true), std::out_of_range);

    size_t const heap_width = DynSInt::sbo_bits + 1;
    DynSInt heap_sign_bit(0, heap_width);
    heap_sign_bit.set_bit(heap_width - 1, true);
    EXPECT_TRUE(heap_sign_bit.get_bit(heap_width - 1));
    EXPECT_EQ((heap_sign_bit >> (heap_width - 1)).to_decimal_string(), "-1");
    heap_sign_bit.set_bit(heap_width - 1, false);
    EXPECT_EQ(heap_sign_bit.to_decimal_string(), "0");

    DynUInt heap_bit(0, heap_width);
    heap_bit.set_bit(heap_width - 1, true);
    EXPECT_TRUE(heap_bit.get_bit(heap_width - 1));
    heap_bit.set_bit(heap_width - 1, false);
    EXPECT_EQ(heap_bit.to_decimal_string(), "0");
}

TEST(DynInt, native_static_and_parsed_construction_preserve_values) {
    DynUInt native_unsigned(0x1FF, 9);
    DynSInt native_signed(-1, 9);
    EXPECT_EQ(native_unsigned.to_decimal_string(), "511");
    EXPECT_EQ(native_signed.to_decimal_string(), "-1");

    DynUInt two_word_unsigned(~uint64_t{0}, 65);
    DynSInt two_word_signed(-1, 65);
    EXPECT_EQ(two_word_unsigned.to_decimal_string(), std::to_string(~uint64_t{0}));
    EXPECT_EQ(two_word_signed.to_decimal_string(), "-1");

    DynUInt from_native_static(detail::UInt<9>(0x1FF));
    DynSInt from_native_static_signed(detail::SInt<9>(-1));
    DynUInt from_wide_static(detail::UInt<129>(detail::SInt<129>(-1)));
    DynSInt from_wide_static_signed(detail::SInt<129>(-1));
    EXPECT_EQ(from_native_static.to_decimal_string(), "511");
    EXPECT_EQ(from_native_static_signed.to_decimal_string(), "-1");
    EXPECT_EQ(from_wide_static, ~DynUInt(129));
    EXPECT_EQ(from_wide_static_signed.to_decimal_string(), "-1");

    DynUInt parsed_unsigned("1_1111_1111", 9);
    DynSInt parsed_signed("1_1111_1111", 9);
    EXPECT_EQ(parsed_unsigned.to_decimal_string(), "511");
    EXPECT_EQ(parsed_signed.to_decimal_string(), "-1");

    // Exercise the heap-storage assignment path with a narrow signed source.
    DynSInt from_narrow_signed(int8_t{-1}, 200);
    EXPECT_EQ(from_narrow_signed.to_decimal_string(), "-1");
}

TEST(DynInt, binary_strings_are_exact_width) {
    using namespace coconext::types::literals;
    EXPECT_EQ("1111_1011"_b.as<DynSigned>(), DynSigned(-5, 8));

    EXPECT_THROW(DynUInt("0b000001", 8), std::invalid_argument);
    EXPECT_THROW(DynUInt("00000102", 8), std::invalid_argument);
    EXPECT_THROW(DynUInt(std::string(129, '1'), 130), std::invalid_argument);
    EXPECT_THROW(DynUInt(std::string(130, '1'), 129), std::invalid_argument);
    EXPECT_EQ(DynUInt("", 0), DynUInt(0));
}

TEST(DynInt, runtime_formatting_and_error_paths) {
    DynUInt value(uint16_t{0xABCD}, 16);
    EXPECT_EQ(value.to_binary_string(), "1010101111001101");
    EXPECT_EQ(value.to_octal_string(), "125715");
    EXPECT_THROW(value.get_bit(16), std::out_of_range);
    EXPECT_THROW(value.set_bit(16, true), std::out_of_range);

    DynUInt null_value(0);
    EXPECT_EQ(null_value.to_binary_string(), "");
    EXPECT_EQ(null_value.to_decimal_string(), "");
    EXPECT_EQ(null_value.to_hexadecimal_string(), "");
    EXPECT_EQ(null_value.to_octal_string(), "");
    EXPECT_THROW(null_value.to_native_integer<uint8_t>(), std::domain_error);
    EXPECT_THROW(DynUInt(uint64_t{1}, 0), std::invalid_argument);

    DynUInt dividend(uint64_t{5}, 200);
    DynUInt zero(200);
    EXPECT_THROW(dividend / zero, std::domain_error);
    EXPECT_THROW(dividend % zero, std::domain_error);
    EXPECT_EQ(dividend / DynUInt(uint64_t{7}, 200), DynUInt(uint64_t{0}, 201));
    EXPECT_EQ(dividend / dividend, DynUInt(uint64_t{1}, 201));

    EXPECT_EQ((dividend << 200).to_decimal_string(), "0");
    EXPECT_EQ((dividend >> 200).to_decimal_string(), "0");
    EXPECT_EQ((DynSInt(-1, 200) >> 200).to_decimal_string(), "-1");

    EXPECT_EQ(DynUInt(uint64_t{42}, 200).saturate_unsigned(8).to_decimal_string(), "42");
    EXPECT_EQ(DynSInt(int64_t{42}, 200).saturate_signed(8).to_decimal_string(), "42");
    EXPECT_EQ(DynUInt(uint64_t{42}, 8).saturate_unsigned(16).to_decimal_string(), "42");
    EXPECT_EQ(DynSInt(int64_t{42}, 8).saturate_signed(16).to_decimal_string(), "42");
    EXPECT_EQ(DynUInt(uint64_t{42}, 8).saturate_unsigned(0).size(), 0u);
    EXPECT_EQ(DynSInt(int64_t{42}, 8).saturate_signed(0).size(), 0u);

    EXPECT_EQ(DynUInt(uint64_t{255}, 200).to_native_integer<uint8_t>(), 255);
    EXPECT_EQ(DynSInt(int64_t{-128}, 200).to_native_integer<int8_t>(), -128);
    EXPECT_THROW(
        DynUInt(uint64_t{256}, 200).to_native_integer<uint8_t>(), std::out_of_range
    );
    EXPECT_THROW(DynSInt(int64_t{-1}, 200).to_native_integer<uint8_t>(), std::out_of_range);
}

TEST(DynInt, growing_arithmetic_preserves_the_result_invariant) {
    auto unsigned_sum = DynUInt(200, 8) + DynUInt(100, 8);
    auto unsigned_difference = DynUInt(5, 8) - DynUInt(7, 8);
    auto signed_sum = DynSInt(-56, 8) + DynSInt(100, 8);
    auto signed_product = DynSInt(-3, 8) * DynSInt(7, 8);

    EXPECT_EQ(unsigned_sum.size(), 9);
    EXPECT_EQ(unsigned_sum.to_decimal_string(), "300");
    EXPECT_EQ(unsigned_difference.to_decimal_string(), "-2");
    EXPECT_EQ(signed_sum.to_decimal_string(), "44");
    EXPECT_EQ(signed_product.to_decimal_string(), "-21");

    auto [quotient, remainder] = DynSInt(-17, 8).divrem(DynSInt(5, 8));
    EXPECT_EQ(quotient.to_decimal_string(), "-3");
    EXPECT_EQ(remainder.to_decimal_string(), "-2");
}

TEST(DynSigned, remainder_and_modulo_are_distinct) {
    DynSigned negative(-17, 8);
    DynSigned positive(5, 4);
    DynSigned negative_divisor(-5, 4);

    EXPECT_EQ(static_cast<long long>(negative % positive), -2);
    EXPECT_EQ(static_cast<long long>(negative.rem(positive)), -2);
    EXPECT_EQ(static_cast<long long>(negative.mod(positive)), 3);

    EXPECT_EQ(static_cast<long long>(DynSigned(17, 8) % negative_divisor), 2);
    EXPECT_EQ(static_cast<long long>(DynSigned(17, 8).rem(negative_divisor)), 2);
    EXPECT_EQ(static_cast<long long>(DynSigned(17, 8).mod(negative_divisor)), -3);

    negative %= positive;
    EXPECT_EQ(static_cast<long long>(negative), -2);
    EXPECT_EQ(negative.size(), 8u);

    EXPECT_THROW(static_cast<void>(negative.rem(DynSigned(0, 4))), std::domain_error);
    EXPECT_THROW(static_cast<void>(negative.mod(DynSigned(0, 4))), std::domain_error);
}

TEST(DynInt, bit_vector_reinterpretation) {
    BitVector bits("10000000000000000000000000000000000000000000000000000000000000001");

    DynSigned signed_value = std::move(bits).as();
    EXPECT_EQ(signed_value.size(), 65U);
    EXPECT_EQ(detail::storage(signed_value).popcount(), 2U);
    EXPECT_EQ(static_cast<long long>(signed_value >> 64), -1);

    DynUnsigned unsigned_value = std::move(signed_value).as<DynUnsigned>();
    EXPECT_EQ(unsigned_value.size(), 65U);
    EXPECT_EQ(detail::storage(unsigned_value).popcount(), 2U);

    BitVector restored = std::move(unsigned_value).as();
    EXPECT_EQ(
        restored,
        BitVector("10000000000000000000000000000000000000000000000000000000000000001")
    );

    auto direct_unsigned = BitVector("10100101").as<DynUnsigned>();
    EXPECT_EQ(detail::storage(direct_unsigned).to_binary_string(), "10100101");
}

TEST(DynInt, static_int_from_dynamic_int) {
    EXPECT_EQ(detail::UInt<12>(DynSInt(-1, 12)), detail::UInt<12>(4095));
    EXPECT_EQ(detail::SInt<12>(DynUInt(4095, 12)), detail::SInt<12>(-1));
    EXPECT_EQ(detail::SInt<70>(~DynUInt(70)), detail::SInt<70>(-1));
    EXPECT_EQ(detail::UInt<70>(DynSInt(-1, 70)), ~detail::UInt<70>{});
    EXPECT_EQ(detail::UInt<200>(DynSInt(-1, 200)), ~detail::UInt<200>{});
    EXPECT_EQ(detail::SInt<200>(DynSInt(-5, 200)), detail::SInt<200>(-5));
    EXPECT_EQ(detail::UInt<0>(DynUInt(0)), detail::UInt<0>{});
    EXPECT_THROW(detail::UInt<12>(DynUInt(1, 13)), std::invalid_argument);

    EXPECT_EQ(static_cast<int>(DynSigned(-1, 12).as<Unsigned<12>>()), 4095);
    EXPECT_EQ(static_cast<int>(DynUnsigned(4095, 12).as<Signed<12>>()), -1);
    EXPECT_EQ(static_cast<long long>(Signed<12>(-1).as<DynUnsigned>()), 4095);
    EXPECT_EQ(static_cast<long long>(Unsigned<12>(4095).as<DynSigned>()), -1);
}

// Exercise each operation with native, aligned heap, and partial-word heap
// operands on both sides. DynInt is not constexpr, so these already run at runtime.
template <typename T>
class DynIntStorage : public ::testing::Test {};

using DynIntStorageTypes = ::testing::Types<DynUInt, DynSInt>;
TYPED_TEST_SUITE(DynIntStorage, DynIntStorageTypes);

TYPED_TEST(DynIntStorage, arithmetic_across_storage_tiers) {
    for (size_t lhs_width : {9u, 64u, 65u, 128u, 129u}) {
        for (size_t rhs_width : {9u, 64u, 65u, 128u, 129u}) {
            SCOPED_TRACE(::testing::Message() << lhs_width << ", " << rhs_width);
            TypeParam a(TypeParam::is_signed ? -201 : 201, lhs_width);
            TypeParam b(7, rhs_width);
            auto sum = a + b;
            auto difference = a - b;
            auto product = a * b;
            auto [quotient, remainder] = a.divrem(b);
            EXPECT_EQ(sum.size(), std::max(lhs_width, rhs_width) + 1);
            EXPECT_EQ(difference.size(), sum.size());
            EXPECT_EQ(product.size(), lhs_width + rhs_width);
            EXPECT_EQ(quotient.size(), lhs_width + 1);
            EXPECT_EQ(remainder.size(), rhs_width);
            EXPECT_EQ(sum.to_decimal_string(), TypeParam::is_signed ? "-194" : "208");
            EXPECT_EQ(
                difference.to_decimal_string(), TypeParam::is_signed ? "-208" : "194"
            );
            EXPECT_EQ(product.to_decimal_string(), TypeParam::is_signed ? "-1407" : "1407");
            EXPECT_EQ(quotient.to_decimal_string(), TypeParam::is_signed ? "-28" : "28");
            EXPECT_EQ(remainder.to_decimal_string(), TypeParam::is_signed ? "-5" : "5");
            EXPECT_EQ((-a).size(), lhs_width + 1);
            EXPECT_EQ((-a).to_decimal_string(), TypeParam::is_signed ? "201" : "-201");
        }
    }
}

template <size_t W>
void check_inplace_bitwise_across_storage_kinds() {
    DynUInt u(2, W);
    u |= DynSInt(-3, W);
    EXPECT_EQ(u, ~DynUInt(W));
    u &= detail::SInt<W>(-2);
    EXPECT_EQ(u, ~DynUInt(1, W));

    DynSInt negative(5, W);
    negative.set_bit(W - 1, true);
    DynSInt s(5, W);
    s |= detail::UInt<W>(1) << (W - 1);
    EXPECT_EQ(s, negative);
    s ^= DynUInt(1, W) << (W - 1);
    EXPECT_EQ(s, DynSInt(5, W));

    detail::UInt<W> static_u(2);
    static_u |= DynSInt(-3, W);
    EXPECT_EQ(static_u, ~detail::UInt<W>{});
    detail::SInt<W> static_s(5);
    static_s |= DynUInt(1, W) << (W - 1);
    EXPECT_TRUE(static_s.is_negative());
    static_s ^= DynUInt(1, W) << (W - 1);
    EXPECT_EQ(static_s, detail::SInt<W>(5));

    EXPECT_THROW(u &= DynSInt(1, W + 1), std::invalid_argument);
    EXPECT_THROW(u &= detail::UInt<W + 1>(1), std::invalid_argument);
    EXPECT_THROW(static_u &= DynUInt(1, W + 1), std::invalid_argument);
}

TEST(DynInt, inplace_bitwise_operations) {
    check_inplace_bitwise_across_storage_kinds<5>();
    check_inplace_bitwise_across_storage_kinds<64>();
    check_inplace_bitwise_across_storage_kinds<65>();
    check_inplace_bitwise_across_storage_kinds<128>();
    check_inplace_bitwise_across_storage_kinds<200>();
}

TYPED_TEST(DynIntStorage, bitwise_shifts_and_formatting_across_storage_tiers) {
    for (size_t width : {8u, 64u, 65u, 128u, 129u}) {
        SCOPED_TRACE(width);
        TypeParam a(0x55, width);
        TypeParam b(0x33, width);
        EXPECT_EQ((a & b).template to_native_integer<int>(), 0x11);
        EXPECT_EQ((a | b).template to_native_integer<int>(), 0x77);
        EXPECT_EQ((a ^ b).template to_native_integer<int>(), 0x66);
        EXPECT_EQ((a << 1).logical_bits().template to_native_integer<unsigned>(), 0xAAu);
        EXPECT_EQ((a >> 1).template to_native_integer<int>(), 0x2A);
        EXPECT_EQ(a.to_binary_string(), std::string(width - 8, '0') + "01010101");
        EXPECT_EQ(a.to_octal_string(), std::string((width + 2) / 3 - 3, '0') + "125");

        TypeParam sign_bit(width);
        sign_bit.set_bit(width - 1, true);
        EXPECT_EQ(sign_bit.popcount(), 1u);
        EXPECT_EQ(sign_bit.count_leading_zeros(), 0u);
        EXPECT_EQ(sign_bit.count_trailing_zeros(), width - 1);
        EXPECT_EQ((sign_bit << 1).popcount(), 0u);
        EXPECT_EQ((sign_bit >> width).popcount(), TypeParam::is_signed ? width : 0u);
        EXPECT_EQ(
            (sign_bit >> (width - 1)).to_decimal_string(), TypeParam::is_signed ? "-1" : "1"
        );
        EXPECT_EQ(TypeParam(width).count_leading_zeros(), width);
        EXPECT_EQ(TypeParam(width).count_trailing_zeros(), width);
        EXPECT_EQ((~TypeParam(width)).popcount(), width);

        TypeParam wrong_width(width + 1);
        EXPECT_THROW(a & wrong_width, std::invalid_argument);
        EXPECT_THROW(a | wrong_width, std::invalid_argument);
        EXPECT_THROW(a ^ wrong_width, std::invalid_argument);
    }
}

TYPED_TEST(DynIntStorage, bit_proxies_and_random_access_iterators) {
    for (size_t width : {8u, 65u, 129u}) {
        SCOPED_TRACE(width);
        TypeParam value(0, width);
        value[0] = Bit::_1;
        value[width - 1] = value[0];
        EXPECT_TRUE(static_cast<bool>(value[width - 1]));
        EXPECT_EQ(static_cast<char>(value[0]), '1');
        EXPECT_EQ(static_cast<char>(value[1]), '0');
        EXPECT_EQ(std::as_const(value)[0], Bit::_1);
        EXPECT_THROW(static_cast<void>(value[width]), std::out_of_range);
        EXPECT_THROW(static_cast<void>(std::as_const(value)[width]), std::out_of_range);

        auto it = value.begin();
        EXPECT_EQ(static_cast<Bit>(*it++), Bit::_1);
        EXPECT_EQ(static_cast<Bit>(*it), Bit::_0);
        EXPECT_EQ(static_cast<Bit>(*--it), Bit::_1);
        it += width - 1;
        EXPECT_EQ(static_cast<Bit>(*it--), Bit::_1);
        EXPECT_EQ(static_cast<Bit>(*it), Bit::_0);
        it -= width - 2;
        EXPECT_EQ(it, value.begin());
        EXPECT_EQ(value.end() - it, static_cast<std::ptrdiff_t>(width));
        EXPECT_EQ(1 + it, it + 1);
        EXPECT_EQ(value.end() - 1, it + (width - 1));
        EXPECT_LT(it, value.end());
        EXPECT_EQ(static_cast<Bit>(it[width - 1]), Bit::_1);
        *it = Bit::_0;
        EXPECT_FALSE(value.get_bit(width - 1));

        std::string forward;
        for (auto bit : std::as_const(value)) {
            forward += static_cast<char>(bit);
        }
        EXPECT_EQ(forward, std::string(width - 1, '0') + '1');
        std::string reverse;
        for (auto rit = std::as_const(value).rbegin(); rit != std::as_const(value).rend();
             ++rit)
        {
            reverse += static_cast<char>(*rit);
        }
        EXPECT_EQ(reverse, '1' + std::string(width - 1, '0'));
        *value.rbegin() = Bit::_0;
        EXPECT_EQ(
            std::distance(value.rbegin(), value.rend()), static_cast<std::ptrdiff_t>(width)
        );
        EXPECT_EQ(value.popcount(), 0u);
    }
}

TYPED_TEST(DynIntStorage, zero_width_and_division_errors) {
    TypeParam empty(0);
    EXPECT_EQ(empty.begin(), empty.end());
    EXPECT_EQ(empty.rbegin(), empty.rend());
    EXPECT_EQ(empty.popcount(), 0u);
    EXPECT_EQ(empty.count_leading_zeros(), 0u);
    EXPECT_EQ(empty.count_trailing_zeros(), 0u);
    EXPECT_EQ((~empty).size(), 0u);
    EXPECT_EQ((empty << 1).size(), 0u);
    EXPECT_EQ((empty >> 1).size(), 0u);
    EXPECT_EQ((empty + empty).to_decimal_string(), "0");
    EXPECT_EQ((empty * TypeParam(42, 8)).to_decimal_string(), "0");
    for (size_t width : {8u, 65u, 129u}) {
        SCOPED_TRACE(width);
        TypeParam one(1, width);
        TypeParam zero(width);
        EXPECT_THROW(one.divrem(zero), std::domain_error);
        EXPECT_THROW(one / empty, std::domain_error);
    }
}

TEST(DynInt, heap_arithmetic_preserves_high_words) {
    DynUInt const high = DynUInt(1, 129) << 100;
    DynUInt low(7, 65);
    EXPECT_EQ((high + low).to_decimal_string(), "1267650600228229401496703205383");
    EXPECT_EQ((high - low).to_decimal_string(), "1267650600228229401496703205369");
    EXPECT_EQ((high * low).to_decimal_string(), "8873554201597605810476922437632");
    EXPECT_EQ((-high).to_decimal_string(), "-1267650600228229401496703205376");
    DynSInt const negative = DynSInt(-1, 129) << 100;
    DynSInt seven(7, 65);
    EXPECT_EQ((negative + seven).to_decimal_string(), "-1267650600228229401496703205369");
    EXPECT_EQ((negative - seven).to_decimal_string(), "-1267650600228229401496703205383");
    EXPECT_EQ((negative * seven).to_decimal_string(), "-8873554201597605810476922437632");
    EXPECT_EQ(detail::abs(negative).to_decimal_string(), high.to_decimal_string());
    EXPECT_EQ(
        (-DynSInt(std::numeric_limits<int64_t>::min(), 64)).to_decimal_string(),
        "9223372036854775808"
    );
}

#if defined(__SIZEOF_INT128__)
TEST(DynInt, int128_construction_covers_native_and_heap_storage) {
    __uint128_t const high = __uint128_t{1} << 100;
    for (size_t width : {8u, 64u, 65u, 128u, 129u, 200u}) {
        SCOPED_TRACE(width);
        EXPECT_EQ(DynUInt(__uint128_t{42}, width).to_native_integer<int>(), 42);
        EXPECT_EQ(DynSInt(__int128_t{-42}, width).to_native_integer<int>(), -42);
    }
    for (size_t width : {128u, 129u, 200u}) {
        SCOPED_TRACE(width);
        DynUInt positive(high + 7, width);
        DynSInt negative(-static_cast<__int128_t>(high) - 7, width);
        EXPECT_EQ(positive.to_native_integer<__uint128_t>(), high + 7);
        EXPECT_EQ(
            negative.to_native_integer<__int128_t>(), -static_cast<__int128_t>(high) - 7
        );
        EXPECT_EQ(positive.to_decimal_string(), "1267650600228229401496703205383");
        EXPECT_EQ(negative.to_decimal_string(), "-1267650600228229401496703205383");
    }
}
#endif

TEST(DynInt, wrapper_construction_and_shift_errors) {
    EXPECT_THROW(DynUnsigned(0, 0), std::invalid_argument);
    EXPECT_THROW(DynSigned(0, 0), std::invalid_argument);
    EXPECT_THROW(DynUnsigned(256, 8), std::overflow_error);
    EXPECT_THROW(DynUnsigned(-1, 8), std::overflow_error);
    EXPECT_THROW(DynSigned(128, 8), std::overflow_error);
    EXPECT_THROW(DynSigned(-129, 8), std::overflow_error);
    DynSigned negative(-16, 8);
    EXPECT_EQ(
        static_cast<long long>(negative >> static_cast<long long>(DynSigned(2, 65))), -4
    );
    EXPECT_EQ(
        static_cast<long long>(
            negative >> static_cast<unsigned long long>(DynUnsigned(2, 65))
        ),
        -4
    );
    EXPECT_THROW(negative >> -1, std::invalid_argument);
    EXPECT_THROW(
        negative >> static_cast<long long>(DynSigned(-1, 65)), std::invalid_argument
    );
    EXPECT_THROW(negative /= DynSigned(0, 8), std::domain_error);
    EXPECT_EQ(static_cast<long long>(DynSigned(5, 8) >> 8), 0);
    EXPECT_EQ(static_cast<long long>(DynSigned(5, 80) >> 100), 0);
    EXPECT_EQ(static_cast<long long>(negative >> 100), -1);
    DynUnsigned null_unsigned(Range{-1, Direction::DOWNTO, 0});
    DynSigned null_signed(Range{-1, Direction::DOWNTO, 0});
    EXPECT_THROW(null_unsigned << 1, std::invalid_argument);
    EXPECT_THROW(null_unsigned >>= 1, std::invalid_argument);
    EXPECT_THROW(null_signed >> 1, std::invalid_argument);
    EXPECT_THROW(null_signed <<= 1, std::invalid_argument);
    EXPECT_THROW(
        static_cast<void>(static_cast<long long>(null_unsigned)), std::invalid_argument
    );
    EXPECT_THROW(
        static_cast<void>(static_cast<long long>(null_signed)), std::invalid_argument
    );
}

TEST(DynInt, native_conversion_checks_each_high_bit) {
    EXPECT_THROW(
        static_cast<void>((DynUInt(1, 200) << 199).to_native_integer<unsigned long long>()),
        std::out_of_range
    );
    EXPECT_THROW(
        static_cast<void>(
            DynSInt(std::uint64_t{1} << 63, 65).to_native_integer<long long>()
        ),
        std::out_of_range
    );
    EXPECT_EQ(
        DynSInt(std::numeric_limits<long long>::min(), 65).to_native_integer<long long>(),
        std::numeric_limits<long long>::min()
    );
}

TEST(DynInt, reverse_sign_extends_the_new_top_bit) {
    EXPECT_EQ(DynSInt(1, 7).reverse(), DynSInt(-64, 7));
    EXPECT_EQ(DynSInt(1, 129).reverse(), DynSInt(1, 129) << 128);
    EXPECT_EQ(DynUInt(1, 129).reverse(), DynUInt(1, 129) << 128);
}

TEST(DynInt, width_above_range_limit_throws) {
    constexpr size_t limit =
        static_cast<size_t>(std::numeric_limits<Range::value_type>::max());
    EXPECT_EQ(detail::int_downto_range(limit).length(), limit);
    EXPECT_THROW((void)detail::int_downto_range(limit + 1), std::length_error);
    EXPECT_THROW(DynUnsigned(0U, limit + 1), std::length_error);
    EXPECT_THROW(DynSigned(0, limit + 1), std::length_error);
}

template <size_t UW, size_t SW>
void check_mixed_signedness_matches_static(unsigned long long u_value, long long s_value) {
    Unsigned<UW> const su(u_value);
    Signed<SW> const ss(s_value);
    DynUnsigned const du(u_value, UW);
    DynSigned const ds(s_value, SW);

    auto const check = [](DynSigned const& dynamic, auto const& fixed) {
        EXPECT_EQ(dynamic.range(), fixed.range());
        EXPECT_EQ(detail::storage(dynamic), DynSInt(detail::storage(fixed)));
    };
    check(du + ds, su + ss);
    check(du - ds, su - ss);
    check(du * ds, su * ss);
    check(ds + du, ss + su);
    check(ds - du, ss - su);
    check(ds * du, ss * su);
    if (s_value != 0) {
        check(du / ds, su / ss);
        check(du % ds, su % ss);
    } else {
        EXPECT_THROW(du / ds, std::domain_error);
        EXPECT_THROW(du % ds, std::domain_error);
    }
    if (u_value != 0) {
        check(ds / du, ss / su);
        check(ds % du, ss % su);
    } else {
        EXPECT_THROW(ds / du, std::domain_error);
        EXPECT_THROW(ds % du, std::domain_error);
    }
}

TEST(DynInt, mixed_signedness_binary_operators) {
    for (unsigned long long u = 0; u < 16; ++u) {
        for (long long s = -8; s < 8; ++s) {
            check_mixed_signedness_matches_static<4, 4>(u, s);
        }
    }
    check_mixed_signedness_matches_static<8, 5>(10, -5);
    check_mixed_signedness_matches_static<3, 7>(7, -64);
    // The unsigned operand gets one more bit, so 64 bits go above the native storage.
    check_mixed_signedness_matches_static<64, 8>(
        std::numeric_limits<uint64_t>::max(), -128
    );
    check_mixed_signedness_matches_static<8, 64>(255, std::numeric_limits<int64_t>::min());
    check_mixed_signedness_matches_static<70, 70>(
        std::numeric_limits<uint64_t>::max(), std::numeric_limits<int64_t>::min()
    );
}

template <size_t UW, size_t SW>
void check_mixed_signedness_compound_matches_static(
    unsigned long long u_value, long long s_value
) {
    auto const check = [](auto const& dynamic, auto const& fixed) {
        EXPECT_EQ(dynamic.range(), fixed.range());
        EXPECT_EQ(
            detail::storage(dynamic),
            std::remove_cvref_t<decltype(detail::storage(dynamic))>(detail::storage(fixed))
        );
    };
    auto const apply = [&](auto op) {
        DynUnsigned du(u_value, UW);
        Unsigned<UW> su(u_value);
        op(du, DynSigned(s_value, SW));
        op(su, Signed<SW>(s_value));
        check(du, su);

        DynSigned ds(s_value, SW);
        Signed<SW> ss(s_value);
        op(ds, DynUnsigned(u_value, UW));
        op(ss, Unsigned<UW>(u_value));
        check(ds, ss);
    };
    apply([](auto& lhs, auto const& rhs) { lhs += rhs; });
    apply([](auto& lhs, auto const& rhs) { lhs -= rhs; });
    apply([](auto& lhs, auto const& rhs) { lhs *= rhs; });
    if (s_value != 0) {
        DynUnsigned du(u_value, UW);
        Unsigned<UW> su(u_value);
        du /= DynSigned(s_value, SW);
        su /= Signed<SW>(s_value);
        check(du, su);
        du = DynUnsigned(u_value, UW);
        su = Unsigned<UW>(u_value);
        du %= DynSigned(s_value, SW);
        su %= Signed<SW>(s_value);
        check(du, su);
    } else {
        DynUnsigned du(u_value, UW);
        EXPECT_THROW(du /= DynSigned(s_value, SW), std::domain_error);
        EXPECT_THROW(du %= DynSigned(s_value, SW), std::domain_error);
    }
    if (u_value != 0) {
        DynSigned ds(s_value, SW);
        Signed<SW> ss(s_value);
        ds /= DynUnsigned(u_value, UW);
        ss /= Unsigned<UW>(u_value);
        check(ds, ss);
        ds = DynSigned(s_value, SW);
        ss = Signed<SW>(s_value);
        ds %= DynUnsigned(u_value, UW);
        ss %= Unsigned<UW>(u_value);
        check(ds, ss);
    } else {
        DynSigned ds(s_value, SW);
        EXPECT_THROW(ds /= DynUnsigned(u_value, UW), std::domain_error);
        EXPECT_THROW(ds %= DynUnsigned(u_value, UW), std::domain_error);
    }
}

TEST(DynInt, mixed_signedness_compound_operators) {
    for (unsigned long long u = 0; u < 16; ++u) {
        for (long long s = -8; s < 8; ++s) {
            check_mixed_signedness_compound_matches_static<4, 4>(u, s);
        }
    }
    for (unsigned long long u = 0; u < 8; ++u) {
        for (long long s = -32; s < 32; ++s) {
            check_mixed_signedness_compound_matches_static<3, 6>(u, s);
        }
    }
    for (unsigned long long u = 0; u < 64; ++u) {
        for (long long s = -4; s < 4; ++s) {
            check_mixed_signedness_compound_matches_static<6, 3>(u, s);
        }
    }
    check_mixed_signedness_compound_matches_static<63, 8>((1ULL << 63) - 1, -1);
    check_mixed_signedness_compound_matches_static<129, 8>(0, -1);
    check_mixed_signedness_compound_matches_static<8, 129>(255, -1);
    check_mixed_signedness_compound_matches_static<64, 8>(
        std::numeric_limits<uint64_t>::max(), -128
    );
    check_mixed_signedness_compound_matches_static<8, 64>(
        255, std::numeric_limits<int64_t>::min()
    );
    check_mixed_signedness_compound_matches_static<70, 70>(
        std::numeric_limits<uint64_t>::max(), std::numeric_limits<int64_t>::min()
    );
    check_mixed_signedness_compound_matches_static<65, 3>(
        std::numeric_limits<uint64_t>::max(), -4
    );
    check_mixed_signedness_compound_matches_static<3, 65>(
        7, std::numeric_limits<int64_t>::min()
    );
}

// Check every value of two small types against native arithmetic. This shows that the
// minimum result widths hold the extreme results.
template <size_t UW, size_t SW>
void check_mixed_signedness_matches_native() {
    constexpr size_t sum_width = std::max(UW + 1, SW) + 1;
    static_assert(
        std::is_same_v<decltype(Unsigned<UW>{} + Signed<SW>{}), Signed<sum_width>>
    );
    static_assert(
        std::is_same_v<decltype(Signed<SW>{} + Unsigned<UW>{}), Signed<sum_width>>
    );
    static_assert(
        std::is_same_v<decltype(Unsigned<UW>{} - Signed<SW>{}), Signed<sum_width>>
    );
    static_assert(
        std::is_same_v<decltype(Signed<SW>{} - Unsigned<UW>{}), Signed<sum_width>>
    );
    static_assert(std::is_same_v<decltype(Unsigned<UW>{} * Signed<SW>{}), Signed<UW + SW>>);
    static_assert(std::is_same_v<decltype(Signed<SW>{} * Unsigned<UW>{}), Signed<UW + SW>>);
    static_assert(std::is_same_v<decltype(Unsigned<UW>{} / Signed<SW>{}), Signed<UW + 1>>);
    static_assert(std::is_same_v<decltype(Signed<SW>{} / Unsigned<UW>{}), Signed<SW>>);
    static_assert(std::is_same_v<decltype(Unsigned<UW>{} % Signed<SW>{}), Signed<SW>>);
    static_assert(std::is_same_v<decltype(Signed<SW>{} % Unsigned<UW>{}), Signed<UW + 1>>);

    auto const check = [](auto const& fixed, DynSigned const& dynamic, long long expected) {
        EXPECT_EQ(dynamic.range(), fixed.range());
        EXPECT_EQ(static_cast<long long>(fixed), expected);
        EXPECT_EQ(static_cast<long long>(dynamic), expected);
    };
    for (long long u = 0; u < (1LL << UW); ++u) {
        for (long long s = -(1LL << (SW - 1)); s < (1LL << (SW - 1)); ++s) {
            SCOPED_TRACE(::testing::Message() << "u=" << u << " s=" << s);
            Unsigned<UW> const su(u);
            Signed<SW> const ss(s);
            DynUnsigned const du(u, UW);
            DynSigned const ds(s, SW);
            check(su + ss, du + ds, u + s);
            check(ss + su, ds + du, s + u);
            check(su - ss, du - ds, u - s);
            check(ss - su, ds - du, s - u);
            check(su * ss, du * ds, u * s);
            check(ss * su, ds * du, s * u);
            if (s != 0) {
                check(su / ss, du / ds, u / s);
                check(su % ss, du % ds, u % s);
            }
            if (u != 0) {
                check(ss / su, ds / du, s / u);
                check(ss % su, ds % du, s % u);
            }
        }
    }
}

TEST(DynInt, mixed_signedness_minimum_widths_hold_every_value) {
    check_mixed_signedness_matches_native<1, 1>();
    check_mixed_signedness_matches_native<1, 2>();
    check_mixed_signedness_matches_native<1, 5>();
    check_mixed_signedness_matches_native<2, 1>();
    check_mixed_signedness_matches_native<2, 2>();
    check_mixed_signedness_matches_native<3, 4>();
    check_mixed_signedness_matches_native<4, 3>();
    check_mixed_signedness_matches_native<5, 1>();
    check_mixed_signedness_matches_native<5, 5>();
}

template <size_t W, bool IsSigned>
std::vector<detail::Int<W, IsSigned>> mixed_signedness_boundary_values() {
    using Value = detail::Int<W, IsSigned>;
    Value one;
    one.set_bit(0, true);
    Value top_bit;
    top_bit.set_bit(W - 1, true);
    std::string pattern(W, '0');
    for (size_t i = 0; i < W; i += 3) {
        pattern[i] = '1';
    }
    return {Value{}, one, ~Value{}, top_bit, ~top_bit, Value(std::string_view(pattern))};
}

// The reference is the same-sign operator after the unsigned operand is converted by value
// to a signed type with one more bit.
template <size_t UW, size_t SW>
void check_mixed_signedness_matches_widened_operand() {
    using detail::SInt;
    using detail::UInt;
    constexpr size_t sum_width = std::max(UW + 1, SW) + 1;
    static_assert(std::is_same_v<decltype(UInt<UW>{} + SInt<SW>{}), SInt<sum_width>>);
    static_assert(std::is_same_v<decltype(SInt<SW>{} - UInt<UW>{}), SInt<sum_width>>);
    static_assert(std::is_same_v<decltype(UInt<UW>{} * SInt<SW>{}), SInt<UW + SW>>);
    static_assert(std::is_same_v<decltype(UInt<UW>{} / SInt<SW>{}), SInt<UW + 1>>);
    static_assert(std::is_same_v<decltype(SInt<SW>{} / UInt<UW>{}), SInt<SW>>);
    static_assert(std::is_same_v<decltype(UInt<UW>{} % SInt<SW>{}), SInt<SW>>);
    static_assert(std::is_same_v<decltype(SInt<SW>{} % UInt<UW>{}), SInt<UW + 1>>);

    auto const check =
        [](auto const& fixed, auto const& reference, DynSInt const& dynamic) {
            EXPECT_EQ(fixed.to_decimal_string(), reference.to_decimal_string());
            EXPECT_EQ(dynamic.size(), fixed.width);
            EXPECT_EQ(dynamic, DynSInt(fixed));
        };
    for (auto const& u : mixed_signedness_boundary_values<UW, false>()) {
        SInt<UW + 1> const widened(u);
        DynUInt const du(u);
        for (auto const& s : mixed_signedness_boundary_values<SW, true>()) {
            SCOPED_TRACE(
                ::testing::Message()
                << "u=" << u.to_decimal_string() << " s=" << s.to_decimal_string()
            );
            DynSInt const ds(s);
            check(u + s, widened + s, du + ds);
            check(s + u, s + widened, ds + du);
            check(u - s, widened - s, du - ds);
            check(s - u, s - widened, ds - du);
            check(u * s, widened * s, du * ds);
            check(s * u, s * widened, ds * du);
            if (s != SInt<SW>{}) {
                check(u / s, widened / s, du / ds);
                check(u % s, widened % s, du % ds);
            } else {
                EXPECT_THROW(u / s, std::domain_error);
                EXPECT_THROW(u % s, std::domain_error);
                EXPECT_THROW(du / ds, std::domain_error);
                EXPECT_THROW(du % ds, std::domain_error);
            }
            if (u != UInt<UW>{}) {
                check(s / u, s / widened, ds / du);
                check(s % u, s % widened, ds % du);
            } else {
                EXPECT_THROW(s / u, std::domain_error);
                EXPECT_THROW(s % u, std::domain_error);
                EXPECT_THROW(ds / du, std::domain_error);
                EXPECT_THROW(ds % du, std::domain_error);
            }
        }
    }
}

template <size_t UW>
void check_mixed_signedness_across_storage_tiers() {
    check_mixed_signedness_matches_widened_operand<UW, 8>();
    check_mixed_signedness_matches_widened_operand<UW, 63>();
    check_mixed_signedness_matches_widened_operand<UW, 64>();
    check_mixed_signedness_matches_widened_operand<UW, 65>();
    check_mixed_signedness_matches_widened_operand<UW, 128>();
    check_mixed_signedness_matches_widened_operand<UW, 129>();
}

TEST(DynInt, mixed_signedness_across_storage_tiers) {
    check_mixed_signedness_across_storage_tiers<8>();
    check_mixed_signedness_across_storage_tiers<63>();
    check_mixed_signedness_across_storage_tiers<64>();
    check_mixed_signedness_across_storage_tiers<65>();
    check_mixed_signedness_across_storage_tiers<128>();
    check_mixed_signedness_across_storage_tiers<129>();
}

template <bool IsSigned>
std::vector<detail::DynInt<IsSigned>> compound_boundary_values(size_t width) {
    using Value = detail::DynInt<IsSigned>;
    Value one(width);
    one.set_bit(0, true);
    Value top_bit(width);
    top_bit.set_bit(width - 1, true);
    std::string pattern(width, '0');
    for (size_t i = 0; i < width; i += 3) {
        pattern[i] = '1';
    }
    return {Value(width), one, ~Value(width), top_bit, ~top_bit, Value(pattern, width)};
}

// The reference is the growing binary operator, converted to the width of the left operand.
template <bool LhsSigned, bool RhsSigned>
void check_compound_matches_growing_operator(size_t lhs_width, size_t rhs_width) {
    using Lhs = detail::DynInt<LhsSigned>;
    for (auto const& lhs : compound_boundary_values<LhsSigned>(lhs_width)) {
        for (auto const& rhs : compound_boundary_values<RhsSigned>(rhs_width)) {
            SCOPED_TRACE(
                ::testing::Message()
                << "lhs=" << lhs.to_decimal_string() << " (" << lhs_width << " bits)"
                << " rhs=" << rhs.to_decimal_string() << " (" << rhs_width << " bits)"
            );
            Lhs sum(lhs);
            EXPECT_EQ(&(sum += rhs), &sum);
            EXPECT_EQ(sum, Lhs(lhs + rhs, lhs_width));
            Lhs difference(lhs);
            difference -= rhs;
            EXPECT_EQ(difference, Lhs(lhs - rhs, lhs_width));
            Lhs product(lhs);
            product *= rhs;
            EXPECT_EQ(product, Lhs(lhs * rhs, lhs_width));
            Lhs quotient(lhs);
            Lhs remainder(lhs);
            if (rhs.popcount() != 0) {
                quotient /= rhs;
                EXPECT_EQ(quotient, Lhs(lhs / rhs, lhs_width));
                remainder %= rhs;
                EXPECT_EQ(remainder, Lhs(lhs % rhs, lhs_width));
            } else {
                EXPECT_THROW(quotient /= rhs, std::domain_error);
                EXPECT_THROW(remainder %= rhs, std::domain_error);
                EXPECT_EQ(quotient, lhs);
                EXPECT_EQ(remainder, lhs);
            }
        }
    }
}

TEST(DynInt, compound_arithmetic_wraps_to_the_left_width) {
    for (size_t lhs_width : {1u, 8u, 63u, 64u, 65u, 128u, 129u, 200u}) {
        for (size_t rhs_width : {1u, 8u, 63u, 64u, 65u, 128u, 129u, 200u}) {
            check_compound_matches_growing_operator<false, false>(lhs_width, rhs_width);
            check_compound_matches_growing_operator<true, true>(lhs_width, rhs_width);
            check_compound_matches_growing_operator<false, true>(lhs_width, rhs_width);
            check_compound_matches_growing_operator<true, false>(lhs_width, rhs_width);
        }
    }
}

TYPED_TEST(DynIntStorage, compound_arithmetic_with_itself) {
    for (size_t width : {8u, 64u, 65u, 129u}) {
        SCOPED_TRACE(width);
        for (auto const& value : compound_boundary_values<TypeParam::is_signed>(width)) {
            TypeParam sum(value);
            sum += sum;
            EXPECT_EQ(sum, TypeParam(value + value, width));
            TypeParam difference(value);
            difference -= difference;
            EXPECT_EQ(difference, TypeParam(width));
            TypeParam product(value);
            product *= product;
            EXPECT_EQ(product, TypeParam(value * value, width));
            if (value.popcount() != 0) {
                TypeParam quotient(value);
                quotient /= quotient;
                EXPECT_EQ(quotient, TypeParam(value / value, width));
                TypeParam remainder(value);
                remainder %= remainder;
                EXPECT_EQ(remainder, TypeParam(width));
            }
        }
    }
}

TYPED_TEST(DynIntStorage, negation_matches_subtraction_from_zero) {
    for (size_t width : {8u, 63u, 64u, 65u, 128u, 129u, 200u}) {
        SCOPED_TRACE(width);
        for (auto const& value : compound_boundary_values<TypeParam::is_signed>(width)) {
            SCOPED_TRACE(value.to_decimal_string());
            EXPECT_EQ(-value, TypeParam(width) - value);
            if constexpr (TypeParam::is_signed) {
                EXPECT_EQ(
                    detail::abs(value),
                    value.is_negative() ? DynSInt(width) - value : DynSInt(value, width + 1)
                );
            }
        }
    }
}

#if defined(__SIZEOF_INT128__)
// Check every value of a small type with a native integer operand against 128-bit
// arithmetic, wrapped to the width of the left operand.
template <size_t W, typename T>
void check_native_compound_wraps(T rhs) {
    auto const wrap = [](__int128_t value, bool is_signed) {
        __uint128_t const bits =
            static_cast<__uint128_t>(value) & ((__uint128_t{1} << W) - 1);
        if (is_signed && ((bits >> (W - 1)) & 1) != 0) {
            return static_cast<long long>(
                static_cast<__int128_t>(bits) - (static_cast<__int128_t>(1) << W)
            );
        }
        return static_cast<long long>(bits);
    };
    __int128_t const r = rhs;
    auto const check_all = [&]<typename Fixed, typename Dynamic>(long long lhs) {
        SCOPED_TRACE(::testing::Message() << "lhs=" << lhs << " width=" << W);
        constexpr bool is_signed = std::is_same_v<Dynamic, DynSigned>;
        auto const check = [&](auto op, __int128_t expected) {
            Fixed fixed(lhs);
            Dynamic dynamic(lhs, W);
            op(fixed);
            op(dynamic);
            EXPECT_EQ(static_cast<long long>(fixed), wrap(expected, is_signed));
            EXPECT_EQ(static_cast<long long>(dynamic), wrap(expected, is_signed));
        };
        check([&](auto& value) { value += rhs; }, lhs + r);
        check([&](auto& value) { value -= rhs; }, lhs - r);
        check([&](auto& value) { value *= rhs; }, lhs * r);
        if (rhs != 0) {
            check([&](auto& value) { value /= rhs; }, lhs / r);
            check([&](auto& value) { value %= rhs; }, lhs % r);
        } else {
            Fixed fixed(lhs);
            Dynamic dynamic(lhs, W);
            EXPECT_THROW(fixed /= rhs, std::domain_error);
            EXPECT_THROW(fixed %= rhs, std::domain_error);
            EXPECT_THROW(dynamic /= rhs, std::domain_error);
            EXPECT_THROW(dynamic %= rhs, std::domain_error);
        }
    };
    for (long long lhs = 0; lhs < (1LL << W); ++lhs) {
        check_all.template operator()<Unsigned<W>, DynUnsigned>(lhs);
    }
    for (long long lhs = -(1LL << (W - 1)); lhs < (1LL << (W - 1)); ++lhs) {
        check_all.template operator()<Signed<W>, DynSigned>(lhs);
    }
}

template <size_t W>
void check_native_compound_wraps_for_width() {
    check_native_compound_wraps<W>(std::numeric_limits<signed char>::min());
    check_native_compound_wraps<W>(static_cast<unsigned char>(255));
    check_native_compound_wraps<W>(static_cast<short>(-300));
    check_native_compound_wraps<W>(std::numeric_limits<int>::min());
    check_native_compound_wraps<W>(-1);
    check_native_compound_wraps<W>(0);
    check_native_compound_wraps<W>(1);
    check_native_compound_wraps<W>(300);
    check_native_compound_wraps<W>(std::numeric_limits<int>::max());
    check_native_compound_wraps<W>(std::numeric_limits<unsigned>::max());
    check_native_compound_wraps<W>(std::numeric_limits<long long>::min());
    check_native_compound_wraps<W>(std::numeric_limits<long long>::max());
    check_native_compound_wraps<W>(std::numeric_limits<unsigned long long>::max());
}

TEST(DynInt, native_integer_compound_arithmetic_wraps) {
    check_native_compound_wraps_for_width<1>();
    check_native_compound_wraps_for_width<3>();
    check_native_compound_wraps_for_width<8>();
}
#endif

TEST(DynInt, native_integer_compound_arithmetic_wraps_wide_values) {
    DynUnsigned dynamic_ones(0, 200);
    dynamic_ones += -1;
    EXPECT_EQ(detail::storage(dynamic_ones), ~DynUInt(200));
    Unsigned<200> fixed_ones;
    fixed_ones -= 1;
    EXPECT_EQ(detail::storage(fixed_ones), ~detail::UInt<200>{});

    DynSigned dynamic_sum(0, 100);
    dynamic_sum += std::numeric_limits<unsigned long long>::max();
    EXPECT_EQ(detail::storage(dynamic_sum).to_decimal_string(), "18446744073709551615");
    dynamic_sum -= std::numeric_limits<long long>::min();
    EXPECT_EQ(detail::storage(dynamic_sum).to_decimal_string(), "27670116110564327423");
    Signed<100> fixed_sum;
    fixed_sum += std::numeric_limits<unsigned long long>::max();
    fixed_sum -= std::numeric_limits<long long>::min();
    EXPECT_EQ(detail::storage(fixed_sum).to_decimal_string(), "27670116110564327423");

    DynSigned full_width(0, 64);
    full_width += std::numeric_limits<long long>::min();
    EXPECT_EQ(static_cast<long long>(full_width), std::numeric_limits<long long>::min());
    Signed<64> fixed_full_width;
    fixed_full_width += std::numeric_limits<long long>::min();
    EXPECT_EQ(
        static_cast<long long>(fixed_full_width), std::numeric_limits<long long>::min()
    );
}

template <size_t W>
void check_increment_and_decrement_match_static() {
    auto const check = [](auto const& dynamic, auto const& fixed) {
        EXPECT_EQ(dynamic.range(), fixed.range());
        EXPECT_EQ(
            detail::storage(dynamic),
            std::remove_cvref_t<decltype(detail::storage(dynamic))>(detail::storage(fixed))
        );
    };
    auto const check_all = [&]<typename Dynamic, typename Fixed>(Fixed const& start) {
        Fixed fixed = start;
        Dynamic dynamic = start.template as<Dynamic>();
        check(dynamic++, fixed++);
        check(dynamic, fixed);
        check(++dynamic, ++fixed);
        check(dynamic--, fixed--);
        check(dynamic, fixed);
        check(--dynamic, --fixed);
        check(--dynamic, --fixed);
        check(dynamic, fixed);
        EXPECT_EQ(&++dynamic, &dynamic);
        EXPECT_EQ(&--dynamic, &dynamic);
    };
    Unsigned<W> const unsigned_max = (~Unsigned<W>{}).template as<Unsigned<W>>();
    Signed<W> const signed_max = (unsigned_max >> 1).template as<Signed<W>>();
    Signed<W> const signed_min = (~signed_max).template as<Signed<W>>();
    check_all.template operator()<DynUnsigned>(Unsigned<W>{});
    check_all.template operator()<DynUnsigned>(unsigned_max);
    check_all.template operator()<DynSigned>(Signed<W>{});
    check_all.template operator()<DynSigned>(signed_max);
    check_all.template operator()<DynSigned>(signed_min);
    check_all.template operator()<DynSigned>((~Signed<W>{}).template as<Signed<W>>());
}

TEST(DynInt, increment_and_decrement) {
    static_assert(std::is_same_v<decltype(++std::declval<DynUnsigned&>()), DynUnsigned&>);
    static_assert(std::is_same_v<decltype(std::declval<DynUnsigned&>()++), DynUnsigned>);
    static_assert(std::is_same_v<decltype(--std::declval<DynSigned&>()), DynSigned&>);
    static_assert(std::is_same_v<decltype(std::declval<DynSigned&>()--), DynSigned>);

    DynUnsigned u(255, 8);
    EXPECT_EQ(u++, DynUnsigned(255, 8));
    EXPECT_EQ(u, DynUnsigned(0, 8));
    EXPECT_EQ(--u, DynUnsigned(255, 8));
    DynSigned s(127, 8);
    EXPECT_EQ(++s, DynSigned(-128, 8));
    EXPECT_EQ(s--, DynSigned(-128, 8));
    EXPECT_EQ(s, DynSigned(127, 8));

    DynUnsigned wide(std::numeric_limits<uint64_t>::max(), 100);
    ++wide;
    EXPECT_EQ(detail::storage(wide).to_decimal_string(), "18446744073709551616");
    --wide;
    EXPECT_EQ(detail::storage(wide).to_decimal_string(), "18446744073709551615");

    check_increment_and_decrement_match_static<1>();
    check_increment_and_decrement_match_static<8>();
    check_increment_and_decrement_match_static<64>();
    check_increment_and_decrement_match_static<65>();
    check_increment_and_decrement_match_static<129>();

    DynUnsigned ascending(Range{0, Direction::TO, 7});
    EXPECT_THROW(++ascending, std::invalid_argument);
    EXPECT_THROW(ascending--, std::invalid_argument);
}

TEST(DynInt, compound_operators_return_the_left_operand) {
    DynUnsigned u(5, 100);
    DynSigned s(-5, 100);
    static_assert(std::is_same_v<decltype(u += u), DynUnsigned&>);
    static_assert(std::is_same_v<decltype(u /= u), DynUnsigned&>);
    static_assert(std::is_same_v<decltype(u += 1), DynUnsigned&>);
    static_assert(std::is_same_v<decltype(u += s), DynUnsigned&>);
    static_assert(std::is_same_v<decltype(s -= s), DynSigned&>);
    static_assert(std::is_same_v<decltype(s %= s), DynSigned&>);
    static_assert(std::is_same_v<decltype(s *= 2), DynSigned&>);
    static_assert(std::is_same_v<decltype(s += u), DynSigned&>);
    EXPECT_EQ(&(u += u), &u);
    EXPECT_EQ(&(s *= 2), &s);
    EXPECT_EQ(u, DynUnsigned(10, 100));
    EXPECT_EQ(s, DynSigned(-10, 100));
}

// LCOV_EXCL_BR_STOP

TYPED_TEST(DynIntegerIteration, equality_and_hash_include_the_range) {
    Range const descending{7, Direction::DOWNTO, 0};
    Range const offset{12, Direction::DOWNTO, 5};
    Range const ascending{0, Direction::TO, 7};
    TypeParam const a(5, descending);
    TypeParam const same(5, descending);
    TypeParam const moved(5, offset);
    TypeParam const reversed = BitVector("00000101", ascending).as<TypeParam>();
    EXPECT_EQ(a, same);
    EXPECT_NE(a, moved);
    EXPECT_NE(a, reversed);
    EXPECT_NE(a, TypeParam(6, descending));
    EXPECT_EQ(std::hash<TypeParam>{}(a), std::hash<TypeParam>{}(same));
    std::unordered_set<TypeParam> const set{a, same, moved, reversed};
    EXPECT_EQ(set.size(), 3U);
}

TYPED_TEST(DynIntegerIteration, to_range_rejects_integer_operations) {
    Range const ascending{-4, Direction::TO, 3};
    TypeParam const to_value = BitVector("00001010", ascending).as<TypeParam>();
    TypeParam const value(3, Range{12, Direction::DOWNTO, 5});
    EXPECT_THROW((void)(to_value << 1), std::invalid_argument);
    EXPECT_THROW((void)(to_value >> 1), std::invalid_argument);
    EXPECT_THROW((void)(to_value + value), std::invalid_argument);
    EXPECT_THROW((void)(value + to_value), std::invalid_argument);
    EXPECT_THROW((void)(to_value * value), std::invalid_argument);
    EXPECT_THROW((void)(to_value / value), std::invalid_argument);
    EXPECT_THROW((void)(to_value % value), std::invalid_argument);
    EXPECT_THROW((void)(-to_value), std::invalid_argument);
    EXPECT_THROW((void)(to_value < value), std::invalid_argument);
    if constexpr (std::is_same_v<TypeParam, DynSigned>) {
        EXPECT_THROW((void)to_value.mod(value), std::invalid_argument);
        EXPECT_THROW((void)value.mod(to_value), std::invalid_argument);
    }
    EXPECT_THROW((void)static_cast<long long>(to_value), std::invalid_argument);
    EXPECT_THROW((void)(to_value + DynSigned(1, 4)), std::invalid_argument);
    EXPECT_THROW((void)(DynUnsigned(1, 4) - to_value), std::invalid_argument);
    TypeParam target = to_value;
    EXPECT_THROW(target += value, std::invalid_argument);
    EXPECT_THROW(target -= value, std::invalid_argument);
    EXPECT_THROW(target *= value, std::invalid_argument);
    EXPECT_THROW(target /= value, std::invalid_argument);
    EXPECT_THROW(target %= value, std::invalid_argument);
    EXPECT_THROW(target += DynSigned(1, 4), std::invalid_argument);
    EXPECT_THROW(target += DynUnsigned(1, 4), std::invalid_argument);
    TypeParam other = value;
    EXPECT_THROW(other += to_value, std::invalid_argument);

    // Bitwise operations, equality, and "any bit set" stay legal.
    EXPECT_EQ(coconext::types::to_string(to_value & to_value), "00001010");
    EXPECT_EQ(coconext::types::to_string(~to_value), "11110101");
    EXPECT_EQ(to_value, to_value);
    EXPECT_TRUE(static_cast<bool>(to_value));
}

TEST(DynInt, wrapping_negate_clears_unused_bits) {
    EXPECT_EQ(DynUInt::wrapping_negate(DynUInt(1, 121)), ~DynUInt(121));
}

TEST(DynInt, extract_reads_a_bit_range) {
    DynUInt wide(200);
    for (size_t bit : {69, 70, 100, 135, 199}) {
        wide.set_bit(bit, true);
    }
    auto const middle = wide.extract(70, 66);
    EXPECT_EQ(middle.size(), 66);
    EXPECT_EQ(middle.popcount(), 3);
    EXPECT_TRUE(middle.get_bit(0));
    EXPECT_TRUE(middle.get_bit(30));
    EXPECT_TRUE(middle.get_bit(65));

    EXPECT_EQ(wide.extract(190, 20).to_native_integer<uint32_t>(), uint32_t{1} << 9);
    EXPECT_EQ(wide.extract(200, 8), DynUInt(8));
    EXPECT_EQ(DynUInt(0b101100, 8).extract(2, 4).to_native_integer<int>(), 0b1011);
    EXPECT_EQ(DynSInt(-2, 8).extract(1, 3).to_native_integer<int>(), -1);
}

TEST(DynInt, static_and_dynamic_compare_range_and_value) {
    Range const r{11, Direction::DOWNTO, 0};
    EXPECT_EQ(Unsigned<12>(4095), DynUnsigned(4095, r));
    EXPECT_EQ(DynUnsigned(4095, r), Unsigned<12>(4095));
    EXPECT_NE(Unsigned<12>(4094), DynUnsigned(4095, r));
    EXPECT_NE(Unsigned<12>(5), DynUnsigned(5, Range{12, Direction::DOWNTO, 1}));
    EXPECT_NE(Unsigned<12>(5), DynUnsigned(5, 13));
    EXPECT_EQ(Signed<12>(-1), DynSigned(-1, r));
    EXPECT_EQ(DynSigned(-1, r), Signed<12>(-1));
    EXPECT_NE(Signed<12>(-1), DynSigned(1, r));
    EXPECT_EQ(Signed<70>(-3), DynSigned(-3, 70));
    EXPECT_NE(Signed<70>(-3), DynSigned(3, 70));
    EXPECT_EQ(Signed<200>(-3), DynSigned(-3, 200));
    EXPECT_NE(Signed<200>(-3), DynSigned(-2, 200));
    EXPECT_EQ(Unsigned<200>(7), DynUnsigned(7, 200));
}

TEST(DynInt, resize_to_a_dynamic_range) {
    using coconext::types::overflow_mode;
    Range const narrow{7, Direction::DOWNTO, 0};
    Range const shifted{15, Direction::DOWNTO, 8};
    Range const ascending{0, Direction::TO, 7};
    Range const null{-1, Direction::DOWNTO, 0};

    DynUnsigned const u(1000, 16);
    EXPECT_EQ(u.resize(narrow), DynUnsigned(232, narrow));
    EXPECT_EQ(u.resize(narrow, overflow_mode::saturate), DynUnsigned(255, narrow));
    EXPECT_EQ(u.resize(shifted, overflow_mode::saturate), DynUnsigned(255, shifted));
    EXPECT_EQ(u.resize(8), DynUnsigned(232, 8));
    EXPECT_EQ(u.resize(8, overflow_mode::saturate), DynUnsigned(255, 8));
    EXPECT_EQ(DynUnsigned(42, 16).resize(8, overflow_mode::saturate), DynUnsigned(42, 8));
    EXPECT_EQ(u.resize(200), DynUnsigned(1000, 200));
    EXPECT_EQ(u.resize(200, overflow_mode::saturate), DynUnsigned(1000, 200));
    EXPECT_EQ(u.resize(200).resize(16), u);
    EXPECT_EQ(
        DynUnsigned(1000, 200).resize(8, overflow_mode::saturate), DynUnsigned(255, 8)
    );
    EXPECT_EQ(u.resize(0).size(), 0);
    EXPECT_EQ(DynUnsigned(null).resize(8), DynUnsigned(0, 8));
    EXPECT_THROW(static_cast<void>(u.resize(ascending)), std::invalid_argument);
    EXPECT_THROW(
        static_cast<void>(DynUnsigned(ascending).resize(8)), std::invalid_argument
    );

    DynSigned const s(-1000, 16);
    EXPECT_EQ(s.resize(narrow), DynSigned(24, narrow));
    EXPECT_EQ(s.resize(narrow, overflow_mode::saturate), DynSigned(-128, narrow));
    EXPECT_EQ(s.resize(shifted, overflow_mode::saturate), DynSigned(-128, shifted));
    EXPECT_EQ(s.resize(8), DynSigned(24, 8));
    EXPECT_EQ(DynSigned(1000, 16).resize(8, overflow_mode::saturate), DynSigned(127, 8));
    EXPECT_EQ(DynSigned(-5, 16).resize(8, overflow_mode::saturate), DynSigned(-5, 8));
    EXPECT_EQ(s.resize(200), DynSigned(-1000, 200));
    EXPECT_EQ(s.resize(200, overflow_mode::saturate), DynSigned(-1000, 200));
    EXPECT_EQ(s.resize(200).resize(16), s);
    EXPECT_EQ(DynSigned(-1000, 200).resize(8, overflow_mode::saturate), DynSigned(-128, 8));
    EXPECT_EQ(s.resize(0).size(), 0);
    EXPECT_EQ(DynSigned(null).resize(8), DynSigned(0, 8));
    EXPECT_THROW(static_cast<void>(s.resize(ascending)), std::invalid_argument);
    EXPECT_THROW(static_cast<void>(DynSigned(ascending).resize(8)), std::invalid_argument);
}

TEST(DynInt, resize_to_a_static_type) {
    using coconext::types::overflow_mode;
    using UnsignedResize = decltype(std::declval<DynUnsigned const&>().resize());
    using SignedResize = decltype(std::declval<DynSigned const&>().resize());
    static_assert(std::is_convertible_v<UnsignedResize, Unsigned<8>>);
    static_assert(std::is_convertible_v<SignedResize, Signed<8>>);
    static_assert(!std::is_constructible_v<Signed<8>, UnsignedResize>);
    static_assert(!std::is_constructible_v<Unsigned<8>, SignedResize>);

    DynUnsigned const u(1000, 16);

    auto unsigned_spelled = u.resize<8>();
    static_assert(std::is_same_v<decltype(unsigned_spelled), Unsigned<8>>);
    EXPECT_EQ(unsigned_spelled, Unsigned<8>(232));
    EXPECT_EQ(u.resize<8>(overflow_mode::saturate), Unsigned<8>(255));
    EXPECT_EQ((u.resize<15, 8>(overflow_mode::saturate)), (Unsigned<15, 8>(255)));
    EXPECT_EQ(u.resize<200>(), Unsigned<200>(1000));

    Unsigned<8> const unsigned_copy_init = u.resize(overflow_mode::saturate);
    EXPECT_EQ(unsigned_copy_init, Unsigned<8>(255));

    Unsigned<8> unsigned_assigned;
    unsigned_assigned = u.resize();
    EXPECT_EQ(unsigned_assigned, Unsigned<8>(232));

    Unsigned<32> const unsigned_widened = u.resize();
    EXPECT_EQ(unsigned_widened, Unsigned<32>(1000));

    Unsigned<8> const unsigned_from_temporary =
        DynUnsigned(1000, 16).resize(overflow_mode::saturate);
    EXPECT_EQ(unsigned_from_temporary, Unsigned<8>(255));

    auto unsigned_const_temporary = [] {
        DynUnsigned const source(1000, 16);
        return std::move(source).resize(overflow_mode::saturate);
    }();
    Unsigned<8> const unsigned_from_const_temporary = std::move(unsigned_const_temporary);
    EXPECT_EQ(unsigned_from_const_temporary, Unsigned<8>(255));

    DynSigned const s(-1000, 16);

    auto signed_spelled = s.resize<8>();
    static_assert(std::is_same_v<decltype(signed_spelled), Signed<8>>);
    EXPECT_EQ(signed_spelled, Signed<8>(24));
    EXPECT_EQ(s.resize<8>(overflow_mode::saturate), Signed<8>(-128));
    EXPECT_EQ((s.resize<15, 8>(overflow_mode::saturate)), (Signed<15, 8>(-128)));
    EXPECT_EQ(s.resize<200>(), Signed<200>(-1000));

    Signed<8> const signed_copy_init = s.resize(overflow_mode::saturate);
    EXPECT_EQ(signed_copy_init, Signed<8>(-128));

    Signed<8> signed_assigned;
    signed_assigned = s.resize();
    EXPECT_EQ(signed_assigned, Signed<8>(24));

    Signed<32> const signed_widened = s.resize();
    EXPECT_EQ(signed_widened, Signed<32>(-1000));

    Signed<8> const signed_from_temporary =
        DynSigned(1000, 16).resize(overflow_mode::saturate);
    EXPECT_EQ(signed_from_temporary, Signed<8>(127));

    auto signed_const_temporary = [] {
        DynSigned const source(-1000, 16);
        return std::move(source).resize(overflow_mode::saturate);
    }();
    Signed<8> const signed_from_const_temporary = std::move(signed_const_temporary);
    EXPECT_EQ(signed_from_const_temporary, Signed<8>(-128));
}

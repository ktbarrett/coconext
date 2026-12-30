// LCOV_EXCL_BR_START -- gtest macros generate noisy uncovered branches
#include <algorithm>
#include <cmath>
#include <format>
#include <limits>
#include <ranges>
#include <string>
#include <type_traits>
#include <unordered_set>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include <coconext/types/dyn_sfixed.hpp>
#include <coconext/types/sfixed.hpp>
#include <coconext/types/ufixed.hpp>

using coconext::types::BitVector;
using coconext::types::Direction;
using coconext::types::DynSfixed;
using coconext::types::DynSigned;
using coconext::types::DynUfixed;
using coconext::types::DynUnsigned;
using coconext::types::overflow_mode;
using coconext::types::Range;
using coconext::types::round_mode;
using namespace coconext::types;

template <typename LHS, typename RHS>
concept DynamicUnsignedArithmetic =
    std::same_as<
        decltype(std::declval<LHS const&>() + std::declval<RHS const&>()),
        DynUfixed>
    && std::same_as<
        decltype(std::declval<LHS const&>() - std::declval<RHS const&>()),
        DynSfixed>
    && std::same_as<
        decltype(std::declval<LHS const&>() * std::declval<RHS const&>()),
        DynUfixed>
    && std::same_as<
        decltype(std::declval<LHS const&>() / std::declval<RHS const&>()),
        DynUfixed>
    && std::same_as<
        decltype(std::declval<LHS const&>() % std::declval<RHS const&>()),
        DynUfixed>;

template <typename LHS, typename RHS>
concept DynamicSignedArithmetic =
    std::same_as<
        decltype(std::declval<LHS const&>() + std::declval<RHS const&>()),
        DynSfixed>
    && std::same_as<
        decltype(std::declval<LHS const&>() - std::declval<RHS const&>()),
        DynSfixed>
    && std::same_as<
        decltype(std::declval<LHS const&>() * std::declval<RHS const&>()),
        DynSfixed>
    && std::same_as<
        decltype(std::declval<LHS const&>() / std::declval<RHS const&>()),
        DynSfixed>
    && std::same_as<
        decltype(std::declval<LHS const&>() % std::declval<RHS const&>()),
        DynSfixed>;

template <typename Target, typename Source>
concept ExplicitAsAvailable =
    requires(Source&& source) { std::forward<Source>(source).template as<Target>(); };

template <typename Source>
concept HasDynamicIntegerConversions = requires(Source const& source) {
    source.to_signed(8);
    source.to_unsigned(8);
};

TEST(DynFixed, PublicTypesAndCrossKindConstruction) {
    static_assert(std::same_as<DynUfixed, coconext::types::detail::DynUfixed>);
    static_assert(std::same_as<DynSfixed, coconext::types::detail::DynSfixed>);
    static_assert(!std::constructible_from<DynUfixed, BitVector const&>);
    static_assert(!std::constructible_from<DynUfixed, BitVector&&>);
    static_assert(!std::constructible_from<DynSfixed, BitVector const&>);
    static_assert(!std::constructible_from<DynSfixed, BitVector&&>);
    static_assert(!std::constructible_from<DynUfixed, Ufixed<3, 0> const&>);
    static_assert(!std::constructible_from<DynSfixed, Sfixed<3, 0> const&>);
    static_assert(!std::constructible_from<DynUfixed, DynSfixed&&>);
    static_assert(!std::constructible_from<DynSfixed, DynUfixed&&>);
    static_assert(!HasDynamicIntegerConversions<DynUfixed>);
    static_assert(!HasDynamicIntegerConversions<DynSfixed>);

    Range const range{3, Direction::DOWNTO, 0};
    DynUfixed unsigned_value(5, range);
    DynSfixed signed_value(-5, range);
    EXPECT_EQ(static_cast<int>(DynSfixed(unsigned_value, range)), 5);
    EXPECT_EQ(static_cast<int>(DynUfixed(DynSfixed(5, range), range)), 5);
    EXPECT_THROW(DynUfixed(signed_value, range), std::out_of_range);
}

TEST(DynFixed, SignedConstructionAndShape) {
    Range range{3, Direction::DOWNTO, -4};
    auto value = BitVector("10101111", range).as<DynSfixed>();
    DynSfixed deferred = BitVector("10101111", range).as();

    EXPECT_EQ(value.range(), range);
    EXPECT_EQ(deferred, value);
    EXPECT_EQ(value.size(), 8);
    EXPECT_DOUBLE_EQ(static_cast<double>(value), -5.0625);
    EXPECT_EQ(value.raw_binary(), "10101111");
    EXPECT_EQ(value[3], Bit::_1);
    EXPECT_EQ(value[-4], Bit::_1);

    value[3] = Bit::_0;
    value[-4] = Bit::_0;
    EXPECT_DOUBLE_EQ(static_cast<double>(value), 2.875);
}

TEST(DynFixed, RangeSurvivesIntegerReinterpretation) {
    for (Range range :
         {
             Range{65,  Direction::DOWNTO, -64},
             Range{-64, Direction::TO,     65 }
    })
    {
        std::string const pattern = "1" + std::string(125, '0') + "1010";
        auto signed_fixed = BitVector(pattern, range).as<DynSfixed>();
        auto unsigned_fixed = BitVector(pattern, range).as<DynUfixed>();
        EXPECT_EQ(signed_fixed.range(), range);
        EXPECT_EQ(unsigned_fixed.range(), range);
        EXPECT_EQ(to_string(signed_fixed), pattern);
        EXPECT_EQ(to_string(unsigned_fixed), pattern);
        auto signed_integer = DynSfixed(signed_fixed).as<DynSigned>();
        auto unsigned_integer = DynUfixed(unsigned_fixed).as<DynUnsigned>();
        EXPECT_EQ(signed_integer.range(), range);
        EXPECT_EQ(unsigned_integer.range(), range);
        EXPECT_EQ(std::move(signed_integer).as<DynSfixed>(), signed_fixed);
        EXPECT_EQ(std::move(unsigned_integer).as<DynUfixed>(), unsigned_fixed);
        auto crossed = DynSfixed(signed_fixed).as<DynUnsigned>().as<DynSfixed>();
        EXPECT_EQ(crossed, signed_fixed);
    }
    Range const empty_range{3, Direction::DOWNTO, 4};
    EXPECT_EQ(DynSfixed(empty_range).as<DynSigned>().as<DynSfixed>().range(), empty_range);
    EXPECT_EQ(
        DynUfixed(empty_range).as<DynUnsigned>().as<DynUfixed>().range(), empty_range
    );
}

TEST(DynFixed, DynamicIntegerConversionRespectsSourceDirection) {
    Range const fixed_range{3, Direction::DOWNTO, -4};
    Range const ascending{-4, Direction::TO, 3};
    Range const descending{12, Direction::DOWNTO, 5};
    EXPECT_EQ(
        DynUfixed(DynUnsigned(5, descending), fixed_range), DynUfixed(5, fixed_range)
    );
    EXPECT_EQ(
        DynSfixed(DynSigned(-5, descending), fixed_range), DynSfixed(-5, fixed_range)
    );
    EXPECT_THROW(DynUfixed(DynUnsigned(5, ascending), fixed_range), std::invalid_argument);
    EXPECT_THROW(DynUfixed(DynSigned(5, ascending), fixed_range), std::invalid_argument);
    EXPECT_THROW(DynSfixed(DynUnsigned(5, ascending), fixed_range), std::invalid_argument);
    EXPECT_THROW(DynSfixed(DynSigned(5, ascending), fixed_range), std::invalid_argument);
}

TEST(DynFixed, SignedArithmetic) {
    auto a = BitVector("101100110000", Range{5, Direction::DOWNTO, -6}).as<DynSfixed>();
    auto b = BitVector("111111110101000000000", Range{10, Direction::DOWNTO, -10})
                 .as<DynSfixed>();

    auto sum = a + b;
    EXPECT_EQ(sum.range(), (Range{11, Direction::DOWNTO, -10}));
    EXPECT_DOUBLE_EQ(static_cast<double>(sum), -24.75);

    auto difference = a - b;
    EXPECT_EQ(difference.range(), (Range{11, Direction::DOWNTO, -10}));
    EXPECT_DOUBLE_EQ(static_cast<double>(difference), -13.75);

    auto product = a * b;
    EXPECT_EQ(product.range(), (Range{16, Direction::DOWNTO, -16}));
    EXPECT_DOUBLE_EQ(static_cast<double>(product), 105.875);

    auto quotient = BitVector("110", Range{2, Direction::DOWNTO, 0}).as<DynSfixed>()
                  / BitVector("011", Range{2, Direction::DOWNTO, 0}).as<DynSfixed>();
    EXPECT_EQ(quotient.range(), (Range{3, Direction::DOWNTO, -2}));
    EXPECT_DOUBLE_EQ(static_cast<double>(quotient), -0.75);

    auto remainder = BitVector("1011", Range{3, Direction::DOWNTO, 0}).as<DynSfixed>()
                   % BitVector("011", Range{2, Direction::DOWNTO, 0}).as<DynSfixed>();
    EXPECT_DOUBLE_EQ(static_cast<double>(remainder), -2.0);
}

TEST(DynFixed, AbsSupportsArgumentDependentLookup) {
    auto magnitude = [](auto const& value) {
        using std::abs;
        return abs(value);
    };

    EXPECT_EQ(magnitude(-3), 3);
    EXPECT_DOUBLE_EQ(magnitude(-1.5), 1.5);

    Signed<8> const integer(-128);
    static_assert(std::is_same_v<decltype(magnitude(integer)), Signed<9>>);
    EXPECT_EQ(magnitude(integer), Signed<9>(128));
    EXPECT_EQ(coconext::types::abs(integer), magnitude(integer));

    Sfixed<3, -4> const fixed(-1.5);
    EXPECT_DOUBLE_EQ(static_cast<double>(magnitude(fixed)), 1.5);
    EXPECT_EQ(coconext::types::abs(fixed), magnitude(fixed));

    auto dynamic = BitVector("11101000", Range{3, Direction::DOWNTO, -4}).as<DynSfixed>();
    EXPECT_DOUBLE_EQ(static_cast<double>(magnitude(dynamic)), 1.5);
    EXPECT_EQ(coconext::types::abs(dynamic), magnitude(dynamic));

    EXPECT_EQ(magnitude(detail::SInt<8>(-128)), detail::SInt<9>(128));
    auto packed = magnitude(detail::DynSInt(-128, 8));
    EXPECT_EQ(packed.size(), 9U);
    EXPECT_EQ(packed.to_decimal_string(), "128");
}

TEST(DynFixed, SignedUnaryShiftAndCompound) {
    Range fractional{3, Direction::DOWNTO, -4};
    auto value = BitVector("11110000", fractional).as<DynSfixed>();

    EXPECT_DOUBLE_EQ(static_cast<double>(value << 1), -2.0);
    EXPECT_DOUBLE_EQ(static_cast<double>(value >> 1), -0.5);
    EXPECT_DOUBLE_EQ(static_cast<double>(-value), 1.0);
    EXPECT_EQ((-value).range(), (Range{4, Direction::DOWNTO, -4}));
    EXPECT_DOUBLE_EQ(static_cast<double>(value.abs()), 1.0);

    auto wrapping = BitVector("0111", Range{3, Direction::DOWNTO, 0}).as<DynSfixed>();
    wrapping += BitVector("01", Range{1, Direction::DOWNTO, 0}).as<DynSfixed>();
    EXPECT_DOUBLE_EQ(static_cast<double>(wrapping), -8.0);

    auto fractional_compound =
        BitVector("101011", Range{3, Direction::DOWNTO, -2}).as<DynSfixed>();
    fractional_compound *=
        BitVector("011", Range{1, Direction::DOWNTO, -1}).as<DynSfixed>();
    EXPECT_DOUBLE_EQ(static_cast<double>(fractional_compound), -8.0);
}

TEST(DynFixed, UnsignedArithmetic) {
    Range range{3, Direction::DOWNTO, -4};
    auto value = BitVector("01010001", range).as<DynUfixed>();
    EXPECT_DOUBLE_EQ(static_cast<double>(value), 5.0625);
    EXPECT_EQ(value.raw_binary(), "01010001");

    auto sum = value + BitVector("01010", Range{2, Direction::DOWNTO, -2}).as<DynUfixed>();
    EXPECT_EQ(sum.range(), (Range{4, Direction::DOWNTO, -4}));
    EXPECT_DOUBLE_EQ(static_cast<double>(sum), 7.5625);

    auto difference = BitVector("0101", Range{3, Direction::DOWNTO, 0}).as<DynUfixed>()
                    - BitVector("111", Range{2, Direction::DOWNTO, 0}).as<DynUfixed>();
    EXPECT_DOUBLE_EQ(static_cast<double>(difference), -2.0);

    auto product = BitVector("010101", Range{3, Direction::DOWNTO, -2}).as<DynUfixed>()
                 * BitVector("0101", Range{2, Direction::DOWNTO, -1}).as<DynUfixed>();
    EXPECT_DOUBLE_EQ(static_cast<double>(product), 13.125);

    auto quotient = BitVector("10", Range{1, Direction::DOWNTO, 0}).as<DynUfixed>()
                  / BitVector("11", Range{1, Direction::DOWNTO, 0}).as<DynUfixed>();
    EXPECT_EQ(quotient.range(), (Range{1, Direction::DOWNTO, -2}));
    EXPECT_DOUBLE_EQ(static_cast<double>(quotient), 0.5);
}

TEST(DynFixed, WideStorageAndValidation) {
    Range wide_range{100, Direction::DOWNTO, -50};
    std::string wide_bits = std::string(98, '1') + "0101" + std::string(49, '0');
    auto wide = BitVector(wide_bits, wide_range).as<DynSfixed>();
    EXPECT_EQ(wide.size(), 151);
    EXPECT_DOUBLE_EQ(static_cast<double>(wide), -5.5);

    auto to_value = BitVector("0000", Range{0, Direction::TO, 3}).as<DynSfixed>();
    EXPECT_EQ(to_value.range(), (Range{0, Direction::TO, 3}));
    EXPECT_THROW(static_cast<void>(static_cast<double>(to_value)), std::invalid_argument);
}

TEST(DynFixed, ConstructionConversionAndResizeParity) {
    Range const fractional{3, Direction::DOWNTO, -4};
    DynUfixed u(5.0625, fractional);
    DynSfixed s(-5.0625, fractional);

    EXPECT_THROW(static_cast<void>(static_cast<int>(u)), std::out_of_range);
    EXPECT_THROW(static_cast<void>(static_cast<int>(s)), std::out_of_range);
    Range const integer_range{4, Direction::DOWNTO, 0};
    EXPECT_EQ(
        static_cast<int>(
            u.resize(integer_range, overflow_mode::saturate, round_mode::truncate)
        ),
        5
    );
    EXPECT_EQ(
        static_cast<int>(
            s.resize(integer_range, overflow_mode::saturate, round_mode::round_to_zero)
        ),
        -5
    );
    DynUfixed const whole_u(5.0, fractional);
    DynSfixed const whole_s(-5.0, fractional);
    EXPECT_EQ(static_cast<int>(whole_u), 5);
    EXPECT_EQ(static_cast<int>(whole_s), -5);
    EXPECT_EQ(static_cast<unsigned>(whole_u), 5U);
#if defined(__SIZEOF_INT128__)
    EXPECT_TRUE(static_cast<__uint128_t>(whole_u) == __uint128_t{5});
    EXPECT_TRUE(static_cast<__int128_t>(whole_s) == __int128_t{-5});
#endif
    EXPECT_THROW(static_cast<void>(static_cast<unsigned>(whole_s)), std::out_of_range);
    EXPECT_THROW(
        static_cast<void>(
            static_cast<signed char>(DynUfixed(300, {11, Direction::DOWNTO, 0}))
        ),
        std::out_of_range
    );

    DynUnsigned dyn_unsigned(5, 8);
    DynSigned dyn_signed(-5, 8);
    EXPECT_DOUBLE_EQ(static_cast<double>(DynUfixed(dyn_unsigned, fractional)), 5.0);
    EXPECT_DOUBLE_EQ(static_cast<double>(DynSfixed(dyn_signed, fractional)), -5.0);
    EXPECT_THROW(DynUfixed(dyn_signed, fractional), std::out_of_range);

    coconext::types::Ufixed<3, -4> static_u(5.0625);
    EXPECT_DOUBLE_EQ(
        static_cast<double>(DynSfixed(static_u, {4, Direction::DOWNTO, -4})), 5.0625
    );

    Range const integer{10, Direction::DOWNTO, 0};
    DynUfixed positive(9.5, {10, Direction::DOWNTO, -10});
    EXPECT_EQ(
        static_cast<int>(
            positive.resize(integer, overflow_mode::saturate, round_mode::truncate)
        ),
        9
    );
    EXPECT_EQ(
        static_cast<int>(
            positive.resize(integer, overflow_mode::saturate, round_mode::round)
        ),
        10
    );
    DynSfixed const wide_negative(-5.25, {9, Direction::DOWNTO, -60});
    EXPECT_DOUBLE_EQ(
        static_cast<double>(wide_negative.resize({12, Direction::DOWNTO, -70})), -5.25
    );
    DynUfixed even_tie(10.5, {10, Direction::DOWNTO, -10});
    EXPECT_EQ(
        static_cast<int>(
            even_tie.resize(integer, overflow_mode::saturate, round_mode::round)
        ),
        10
    );

    DynSfixed negative(-9.5, {10, Direction::DOWNTO, -10});
    EXPECT_EQ(
        static_cast<int>(
            negative.resize(integer, overflow_mode::saturate, round_mode::truncate)
        ),
        -10
    );
    EXPECT_EQ(
        static_cast<int>(
            negative.resize(integer, overflow_mode::saturate, round_mode::round_to_zero)
        ),
        -9
    );

    DynUfixed too_large(200, {7, Direction::DOWNTO, 0});
    EXPECT_EQ(
        static_cast<int>(
            too_large.resize(Range{3, Direction::DOWNTO, 0}, overflow_mode::saturate)
        ),
        15
    );
    EXPECT_EQ(
        static_cast<int>(too_large.resize(
            {3, Direction::DOWNTO, 0}, overflow_mode::wrap, round_mode::round
        )),
        8
    );

    EXPECT_THROW(DynUfixed(-1, fractional), std::out_of_range);
    EXPECT_THROW(DynSfixed(8, {3, Direction::DOWNTO, 0}), std::out_of_range);
    EXPECT_THROW(
        DynUfixed(std::numeric_limits<double>::quiet_NaN(), fractional), std::domain_error
    );
    EXPECT_DOUBLE_EQ(
        static_cast<double>(DynSfixed(
            std::numeric_limits<double>::infinity(), fractional, overflow_mode::saturate
        )),
        7.9375
    );
}

TEST(DynFixed, StaticConversionResizeAndReinterpretation) {
    using IntegerUfixed = Ufixed<3, 0>;
    using IntegerSfixed = Sfixed<3, 0>;
    using FractionalUfixed = Ufixed<3, -2>;
    using FractionalSfixed = Sfixed<3, -2>;

    static_assert(!std::constructible_from<FractionalUfixed, DynUfixed const&>);
    static_assert(std::constructible_from<FractionalUfixed, DynSfixed const&>);
    static_assert(std::constructible_from<FractionalSfixed, DynUfixed const&>);
    static_assert(!std::constructible_from<FractionalSfixed, DynSfixed const&>);
    static_assert(!std::convertible_to<DynSfixed const&, FractionalUfixed>);
    static_assert(!std::convertible_to<DynUfixed const&, FractionalSfixed>);
    static_assert(!std::constructible_from<FractionalUfixed, IntegerUfixed const&>);
    static_assert(!std::constructible_from<FractionalSfixed, IntegerSfixed const&>);
    static_assert(!std::constructible_from<DynUfixed, DynUfixed const&, Range>);
    static_assert(!std::constructible_from<DynUfixed, FractionalUfixed const&, Range>);
    static_assert(!std::constructible_from<DynSfixed, DynSfixed const&, Range>);
    static_assert(!std::constructible_from<DynSfixed, FractionalSfixed const&, Range>);
    static_assert(std::same_as<
                  decltype(std::declval<DynUfixed const&>().resize<3, 0>()),
                  IntegerUfixed>);
    static_assert(std::same_as<
                  decltype(std::declval<DynSfixed const&>().resize<3, 0>()),
                  IntegerSfixed>);

    Range const fractional{3, Direction::DOWNTO, -2};
    DynUfixed dynamic_unsigned(5.25, fractional);
    DynSfixed dynamic_positive(5.25, fractional);
    DynSfixed dynamic_negative(-2.5, fractional);
    EXPECT_DOUBLE_EQ(static_cast<double>(FractionalUfixed(dynamic_positive)), 5.25);
    EXPECT_DOUBLE_EQ(static_cast<double>(FractionalSfixed(dynamic_unsigned)), 5.25);

    EXPECT_THROW(static_cast<void>(IntegerUfixed(dynamic_negative)), std::out_of_range);
    EXPECT_THROW(
        IntegerSfixed(DynUfixed(15, {3, Direction::DOWNTO, 0})), std::out_of_range
    );

    DynUfixed unsigned_half(9.5, {7, Direction::DOWNTO, -1});
    EXPECT_EQ(
        static_cast<int>(
            unsigned_half.resize<3, 0>(overflow_mode::saturate, round_mode::truncate)
        ),
        9
    );
    EXPECT_EQ(
        static_cast<int>(
            unsigned_half.resize<3, 0>(overflow_mode::saturate, round_mode::round)
        ),
        10
    );

    DynSfixed signed_half(-9.5, {7, Direction::DOWNTO, -1});
    EXPECT_EQ(
        static_cast<int>(
            signed_half.resize<4, 0>(overflow_mode::saturate, round_mode::truncate)
        ),
        -10
    );
    EXPECT_EQ(
        static_cast<int>(
            signed_half.resize<4, 0>(overflow_mode::saturate, round_mode::round_to_zero)
        ),
        -9
    );

    DynUfixed too_large(200, {7, Direction::DOWNTO, 0});
    EXPECT_EQ(static_cast<int>(too_large.resize<3, 0>(overflow_mode::saturate)), 15);
    EXPECT_EQ(
        static_cast<int>(too_large.resize<3, 0>(overflow_mode::wrap, round_mode::round)), 8
    );
}

TEST(DynFixed, DeferredResize) {
    Range const fractional{7, Direction::DOWNTO, -1};
    DynUfixed unsigned_source(9.5, fractional);
    Ufixed<3, 0> rounded_unsigned = unsigned_source.resize();
    EXPECT_EQ(static_cast<int>(rounded_unsigned), 9);
    rounded_unsigned =
        unsigned_source.resize(overflow_mode::saturate, round_mode::truncate);
    EXPECT_EQ(static_cast<int>(rounded_unsigned), 9);

    DynSfixed const signed_source(-9.5, fractional);
    Sfixed<4, 0> rounded_signed = signed_source.resize();
    EXPECT_EQ(static_cast<int>(rounded_signed), -10);
    rounded_signed =
        signed_source.resize(overflow_mode::saturate, round_mode::round_to_zero);
    EXPECT_EQ(static_cast<int>(rounded_signed), -9);

    auto unsigned_temporary = DynUfixed(200, fractional).resize(overflow_mode::wrap);
    Ufixed<3, 0> wrapped_unsigned = std::move(unsigned_temporary);
    EXPECT_EQ(static_cast<int>(wrapped_unsigned), 8);

    auto signed_temporary = DynSfixed(-100, fractional).resize(overflow_mode::saturate);
    Sfixed<3, 0> saturated_signed = std::move(signed_temporary);
    EXPECT_EQ(static_cast<int>(saturated_signed), -8);

    auto unsigned_const_temporary = [] {
        DynUfixed const source(200, {7, Direction::DOWNTO, 0});
        return std::move(source).resize(overflow_mode::saturate);
    }();
    Ufixed<3, 0> saturated_unsigned = std::move(unsigned_const_temporary);
    EXPECT_EQ(static_cast<int>(saturated_unsigned), 15);

    auto signed_const_temporary = [] {
        DynSfixed const source(-100, {7, Direction::DOWNTO, 0});
        return std::move(source).resize(overflow_mode::wrap);
    }();
    Sfixed<3, 0> wrapped_signed = std::move(signed_const_temporary);
    EXPECT_EQ(static_cast<int>(wrapped_signed), -4);
}

TEST(DynFixed, DivisionFamilyAndRounding) {
    DynUfixed two(2, {1, Direction::DOWNTO, 0});
    DynUfixed three(3, {1, Direction::DOWNTO, 0});

    EXPECT_DOUBLE_EQ(static_cast<double>(two / three), 0.5);
    EXPECT_DOUBLE_EQ(static_cast<double>(two.divide(three, round_mode::round, 1)), 0.5);
    EXPECT_DOUBLE_EQ(
        static_cast<double>(two.divide(three, round_mode::round_to_zero, 3)), 0.5
    );

    DynUfixed five(5, {2, Direction::DOWNTO, 0});
    auto [unsigned_quotient, unsigned_remainder] = five.divrem(three);
    EXPECT_EQ(unsigned_quotient, five.divide(three));
    EXPECT_EQ(static_cast<unsigned>(unsigned_remainder), 2U);
    EXPECT_EQ(five.rem(three), unsigned_remainder);
    EXPECT_EQ(five.mod(three), unsigned_remainder);

    DynSfixed negative_two(-2, {2, Direction::DOWNTO, 0});
    DynSfixed signed_three(3, {2, Direction::DOWNTO, 0});
    EXPECT_DOUBLE_EQ(static_cast<double>(negative_two / signed_three), -0.75);
    EXPECT_DOUBLE_EQ(
        static_cast<double>(
            negative_two.divide(signed_three, round_mode::round_to_zero, 3)
        ),
        -0.5
    );

    DynSfixed negative_five(-5, {3, Direction::DOWNTO, 0});
    EXPECT_EQ(static_cast<int>(negative_five.remainder(signed_three)), -2);
    EXPECT_EQ(static_cast<int>(negative_five.modulo(signed_three)), 1);

    EXPECT_DOUBLE_EQ(static_cast<double>(three.reciprocal()), 0.25);
    EXPECT_DOUBLE_EQ(static_cast<double>(signed_three.reciprocal()), 0.25);
    EXPECT_THROW(
        static_cast<void>(two.divide(DynUfixed(0, {1, Direction::DOWNTO, 0}))),
        std::domain_error
    );
}

TEST(DynFixed, MixedAndNativeArithmetic) {
    Range const range{7, Direction::DOWNTO, -4};
    DynUfixed u(5.25, range);
    DynSfixed s(-2.5, range);

    EXPECT_DOUBLE_EQ(static_cast<double>(u + s), 2.75);
    EXPECT_DOUBLE_EQ(static_cast<double>(s - u), -7.75);
    EXPECT_DOUBLE_EQ(static_cast<double>(u * s), -13.125);

    DynUnsigned unsigned_integer(2, 8);
    DynSigned signed_integer(-2, 8);
    EXPECT_DOUBLE_EQ(static_cast<double>(u + unsigned_integer), 7.25);
    EXPECT_DOUBLE_EQ(static_cast<double>(u + signed_integer), 3.25);
    EXPECT_DOUBLE_EQ(static_cast<double>(signed_integer + u), 3.25);

    DynUfixed compound_u(5.25, range);
    compound_u += unsigned_integer;
    EXPECT_DOUBLE_EQ(static_cast<double>(compound_u), 7.25);
    compound_u += DynSigned(-20, 8);
    EXPECT_DOUBLE_EQ(static_cast<double>(compound_u), 243.25);
    compound_u *= -1;
    EXPECT_DOUBLE_EQ(static_cast<double>(compound_u), 12.75);
    compound_u /= -2;
    EXPECT_DOUBLE_EQ(static_cast<double>(compound_u), 249.625);

    DynSfixed compound_s(-5.25, range);
    compound_s += unsigned_integer;
    compound_s *= 2;
    EXPECT_DOUBLE_EQ(static_cast<double>(compound_s), -6.5);

    DynUfixed incremented(5.25, range);
    EXPECT_DOUBLE_EQ(static_cast<double>(++incremented), 6.25);
    EXPECT_DOUBLE_EQ(static_cast<double>(incremented--), 6.25);
    EXPECT_DOUBLE_EQ(static_cast<double>(incremented), 5.25);
}

TEST(DynFixed, StaticFixedArithmeticInterop) {
    using StaticUfixed = Ufixed<3, 0>;
    using StaticSfixed = Sfixed<3, 0>;

    static_assert(DynamicUnsignedArithmetic<DynUfixed, StaticUfixed>);
    static_assert(DynamicUnsignedArithmetic<StaticUfixed, DynUfixed>);
    static_assert(DynamicSignedArithmetic<DynSfixed, StaticSfixed>);
    static_assert(DynamicSignedArithmetic<StaticSfixed, DynSfixed>);
    static_assert(DynamicSignedArithmetic<DynUfixed, StaticSfixed>);
    static_assert(DynamicSignedArithmetic<StaticSfixed, DynUfixed>);
    static_assert(DynamicSignedArithmetic<DynSfixed, StaticUfixed>);
    static_assert(DynamicSignedArithmetic<StaticUfixed, DynSfixed>);

    Range const range{7, Direction::DOWNTO, 0};
    DynUfixed dynamic_unsigned(6, range);
    StaticUfixed static_unsigned(2);
    EXPECT_EQ(static_cast<int>(dynamic_unsigned + static_unsigned), 8);
    EXPECT_EQ(static_cast<int>(static_unsigned - dynamic_unsigned), -4);
    EXPECT_EQ(static_cast<int>(dynamic_unsigned * static_unsigned), 12);
    EXPECT_EQ(static_cast<int>(dynamic_unsigned / static_unsigned), 3);
    EXPECT_EQ(static_cast<int>(dynamic_unsigned % StaticUfixed(4)), 2);

    DynSfixed dynamic_signed(-6, range);
    StaticSfixed static_signed(2);
    EXPECT_EQ(static_cast<int>(dynamic_signed + static_signed), -4);
    EXPECT_EQ(static_cast<int>(static_signed - dynamic_signed), 8);
    EXPECT_EQ(static_cast<int>(dynamic_signed * static_signed), -12);
    EXPECT_EQ(static_cast<int>(dynamic_signed / static_signed), -3);
    EXPECT_EQ(static_cast<int>(dynamic_signed % StaticSfixed(4)), -2);

    EXPECT_EQ(static_cast<int>(dynamic_unsigned + StaticSfixed(-2)), 4);
    EXPECT_EQ(static_cast<int>(StaticSfixed(-2) - dynamic_unsigned), -8);
    EXPECT_EQ(static_cast<int>(dynamic_signed + static_unsigned), -4);
    EXPECT_EQ(static_cast<int>(static_unsigned - dynamic_signed), 8);

    DynUfixed compound_unsigned(8, range);
    compound_unsigned += static_unsigned;
    compound_unsigned -= static_unsigned;
    compound_unsigned *= static_unsigned;
    compound_unsigned /= static_unsigned;
    compound_unsigned %= StaticUfixed(3);
    compound_unsigned += StaticSfixed(-1);
    EXPECT_EQ(static_cast<int>(compound_unsigned), 1);

    DynSfixed compound_signed(-8, range);
    compound_signed += static_unsigned;
    compound_signed -= StaticSfixed(-2);
    compound_signed *= static_unsigned;
    compound_signed /= StaticSfixed(-2);
    compound_signed %= StaticUfixed(3);
    EXPECT_EQ(static_cast<int>(compound_signed), 1);

    StaticUfixed static_compound_unsigned(8);
    static_assert(
        std::same_as<decltype(static_compound_unsigned += dynamic_unsigned), StaticUfixed&>
    );
    static_compound_unsigned += dynamic_unsigned;
    EXPECT_EQ(static_cast<int>(static_compound_unsigned), 14);
    static_compound_unsigned -= DynUfixed(2, range);
    EXPECT_EQ(static_cast<int>(static_compound_unsigned), 12);
    static_compound_unsigned *= DynUfixed(2, range);
    EXPECT_EQ(static_cast<int>(static_compound_unsigned), 8);
    static_compound_unsigned /= DynUfixed(2, range);
    EXPECT_EQ(static_cast<int>(static_compound_unsigned), 4);
    static_compound_unsigned %= DynUfixed(3, range);
    EXPECT_EQ(static_cast<int>(static_compound_unsigned), 1);
    static_compound_unsigned += DynSfixed(-2, range);
    EXPECT_EQ(static_cast<int>(static_compound_unsigned), 15);

    StaticSfixed static_compound_signed(-7);
    static_assert(
        std::same_as<decltype(static_compound_signed += dynamic_unsigned), StaticSfixed&>
    );
    static_compound_signed += dynamic_unsigned;
    EXPECT_EQ(static_cast<int>(static_compound_signed), -1);
    static_compound_signed -= DynSfixed(-2, range);
    EXPECT_EQ(static_cast<int>(static_compound_signed), 1);
    static_compound_signed *= DynUfixed(2, range);
    EXPECT_EQ(static_cast<int>(static_compound_signed), 2);
    static_compound_signed /= DynSfixed(-2, range);
    EXPECT_EQ(static_cast<int>(static_compound_signed), -1);
    static_compound_signed %= DynUfixed(3, range);
    EXPECT_EQ(static_cast<int>(static_compound_signed), -1);
}

TEST(DynFixed, BitSurfaceReverseFormattingAndHash) {
    Range const range{3, Direction::DOWNTO, -4};
    DynUfixed value(5.0625, range);
    static_assert(std::ranges::random_access_range<DynUfixed>);
    static_assert(coconext::types::is_fixed<DynUfixed>);

    EXPECT_EQ(std::ranges::distance(value), 8);
    EXPECT_EQ(
        std::ranges::count_if(value, [](auto bit) { return static_cast<bool>(bit); }), 3
    );
    EXPECT_FALSE(static_cast<bool>(value.and_reduce()));
    EXPECT_TRUE(static_cast<bool>(value.or_reduce()));
    EXPECT_TRUE(static_cast<bool>(value.xor_reduce()));

    static_assert(ExplicitAsAvailable<BitVector, DynUfixed>);
    static_assert(ExplicitAsAvailable<BitVector, DynSfixed>);
    static_assert(ExplicitAsAvailable<BitVector, DynUfixed&>);
    auto reinterpreted = DynUfixed(value).as<BitVector>();
    EXPECT_EQ(reinterpreted.range(), range);
    EXPECT_EQ(reinterpreted, BitVector("01010001", range));

    auto signed_reinterpreted = DynSfixed(-5.0625, range).as<BitVector>();
    EXPECT_EQ(signed_reinterpreted.range(), range);
    EXPECT_EQ(signed_reinterpreted, BitVector("10101111", range));

    auto inverted = ~value;
    EXPECT_EQ(inverted.size(), value.size());
    auto concatenated = concat(value, inverted);
    EXPECT_EQ(concatenated.size(), 16);

    auto to_value = value.reverse();
    EXPECT_EQ(to_value.range(), (Range{-4, Direction::TO, 3}));
    auto round_trip = to_value.reverse();
    EXPECT_EQ(round_trip.raw_binary(), "10001010");

    EXPECT_EQ(std::format("{}", value), "DynUfixed[3 downto -4]{5.0625}");
    EXPECT_EQ(std::format("{:b}", value), "DynUfixed[3 downto -4]{0101.0001}");
    DynSfixed signed_value(-5.0625, range);
    EXPECT_EQ(std::format("{}", signed_value), "DynSfixed[3 downto -4]{-5.0625}");
    EXPECT_EQ(std::format("{:b}", signed_value), "DynSfixed[3 downto -4]{1010.1111}");

    std::unordered_set<DynUfixed> values;
    values.insert(value);
    values.insert(DynUfixed(5.0625, range));
    values.insert(DynUfixed(6.0, range));
    EXPECT_EQ(values.size(), 2);
}

TEST(DynFixed, NullAndToRangesRetainBitContainerBehavior) {
    Range const null_range{-1, Direction::DOWNTO, 0};
    DynUfixed null_u(null_range);
    DynSfixed null_s(null_range);
    EXPECT_EQ(null_u.begin(), null_u.end());
    EXPECT_EQ(null_s.begin(), null_s.end());
    EXPECT_EQ(std::format("{:d}", null_u), "DynUfixed[-1 downto 0]{}");
    EXPECT_EQ(std::format("{:d}", null_s), "DynSfixed[-1 downto 0]{}");

    auto sum = null_u + DynUfixed(null_range);
    EXPECT_EQ(sum.range(), (Range{0, Direction::DOWNTO, 0}));
    EXPECT_FALSE(static_cast<bool>(sum));

    null_u += DynUfixed(1, {3, Direction::DOWNTO, 0});
    null_s -= DynSfixed(1, {3, Direction::DOWNTO, 0});
    EXPECT_EQ(null_u.size(), 0);
    EXPECT_EQ(null_s.size(), 0);

    BitVector bits("10010110", Range{-4, Direction::TO, 3});
    auto to_value = std::move(bits).as<DynUfixed>();
    EXPECT_EQ(std::format("{:b}", to_value), "DynUfixed[-4 to 3]{1001.0110}");
    EXPECT_TRUE(static_cast<bool>(to_value));
    EXPECT_THROW(static_cast<void>(to_value << 1), std::invalid_argument);
    EXPECT_THROW(static_cast<void>(static_cast<double>(to_value)), std::invalid_argument);
    EXPECT_THROW(
        static_cast<void>(std::vformat("{:d}", std::make_format_args(to_value))),
        std::format_error
    );

    EXPECT_THROW(static_cast<void>(null_u << 1), std::invalid_argument);
    EXPECT_THROW(static_cast<void>(null_s >> 1), std::invalid_argument);
}

// as() between a static and a dynamic type keeps the bits. A dynamic target keeps the range
// of the source, and a static target has its own range.
template <typename Static, typename Dynamic>
void check_as_across_storage(std::string const& bits) {
    constexpr Range R = Static::static_range;

    Dynamic dynamic = BitArray<R>(bits).template as<Static>().template as<Dynamic>();
    EXPECT_EQ(dynamic.range(), R);
    EXPECT_EQ(std::move(dynamic).template as<BitVector>(), BitVector(bits, R));

    Range const other{
        100, Direction::TO, 100 + static_cast<Range::value_type>(R.length()) - 1
    };
    Static fixed = BitVector(bits, other).template as<Dynamic>().template as<Static>();
    EXPECT_EQ(std::move(fixed).template as<BitArray<R>>(), BitArray<R>(bits));

    Static deferred_static = BitVector(bits, other).template as<Dynamic>().as();
    EXPECT_EQ(std::move(deferred_static).template as<BitArray<R>>(), BitArray<R>(bits));
    Dynamic deferred_dynamic = BitArray<R>(bits).template as<Static>().as();
    EXPECT_EQ(std::move(deferred_dynamic).template as<BitVector>(), BitVector(bits, R));

    // An lvalue is copied, and it does not change.
    Static const static_source = BitArray<R>(bits).template as<Static>();
    Dynamic const dynamic_source = static_source.template as<Dynamic>();
    EXPECT_EQ(dynamic_source.range(), R);
    EXPECT_EQ(dynamic_source.template as<BitVector>(), BitVector(bits, R));
    EXPECT_EQ(dynamic_source.template as<BitVector>(), BitVector(bits, R));
    Static const static_copy = dynamic_source.template as<Static>();
    EXPECT_EQ(static_copy.template as<BitArray<R>>(), BitArray<R>(bits));
    Static const deferred_static_copy = dynamic_source.as();
    EXPECT_EQ(deferred_static_copy.template as<BitArray<R>>(), BitArray<R>(bits));
    Dynamic const deferred_dynamic_copy = static_source.as();
    EXPECT_EQ(deferred_dynamic_copy.template as<BitVector>(), BitVector(bits, R));
    EXPECT_EQ(static_source.template as<BitArray<R>>(), BitArray<R>(bits));

    EXPECT_THROW(
        (void)BitVector(
            bits + "0",
            Range{static_cast<Range::value_type>(R.length()), Direction::DOWNTO, 0}
        )
            .template as<Dynamic>()
            .template as<Static>(),
        std::invalid_argument
    );
}

template <Range R>
void check_as_across_storage_for_range(std::string const& bits) {
    auto const with_dynamic = [&]<typename Dynamic>(std::type_identity<Dynamic>) {
        check_as_across_storage<BitArray<R>, Dynamic>(bits);
        check_as_across_storage<Unsigned<R>, Dynamic>(bits);
        check_as_across_storage<Signed<R>, Dynamic>(bits);
        check_as_across_storage<Ufixed<R>, Dynamic>(bits);
        check_as_across_storage<Sfixed<R>, Dynamic>(bits);
    };
    with_dynamic(std::type_identity<BitVector>{});
    with_dynamic(std::type_identity<DynUnsigned>{});
    with_dynamic(std::type_identity<DynSigned>{});
    with_dynamic(std::type_identity<DynUfixed>{});
    with_dynamic(std::type_identity<DynSfixed>{});
}

TEST(DynFixed, as_across_static_and_dynamic) {
    check_as_across_storage_for_range<Range{4, Direction::DOWNTO, -3}>("10100101");
    std::string wide_bits(70, '0');
    wide_bits[0] = '1';
    wide_bits[3] = '1';
    wide_bits[69] = '1';
    check_as_across_storage_for_range<Range{9, Direction::DOWNTO, -60}>(wide_bits);
    check_as_across_storage_for_range<Range{63, Direction::DOWNTO, 0}>(
        std::string(64, '1')
    );
}

TEST(DynFixed, by_value_across_static_and_dynamic) {
    Range const fixed_range{7, Direction::DOWNTO, -2};
    Range const ascending{0, Direction::TO, 7};
    Range const offset{12, Direction::DOWNTO, 5};
    auto value = [](auto const& x) { return static_cast<double>(x); };
    auto integer = [](auto const& x) { return static_cast<long long>(x); };

    // Static integer destinations from dynamic sources.
    EXPECT_EQ(integer(Unsigned<8>(DynUnsigned(200, 8))), 200);
    EXPECT_EQ(integer(Unsigned<8>(DynSigned(3, 8))), 3);
    EXPECT_EQ(integer(Unsigned<8>(DynUfixed(5.0, fixed_range))), 5);
    EXPECT_EQ(integer(Unsigned<8>(DynSfixed(5.0, fixed_range))), 5);
    EXPECT_THROW((Unsigned<4>(DynUnsigned(16, 8))), std::out_of_range);
    EXPECT_THROW((Unsigned<8>(DynSigned(-3, 8))), std::out_of_range);
    EXPECT_THROW((Unsigned<8>(DynUfixed(2.5, fixed_range))), std::out_of_range);
    EXPECT_THROW((Unsigned<8>(DynSfixed(-2.0, fixed_range))), std::out_of_range);

    EXPECT_EQ(integer(Signed<8>(DynUnsigned(127, 8))), 127);
    EXPECT_EQ(integer(Signed<8>(DynSigned(-128, 8))), -128);
    EXPECT_EQ(integer(Signed<8>(DynUfixed(5.0, fixed_range))), 5);
    EXPECT_EQ(integer(Signed<8>(DynSfixed(-2.0, fixed_range))), -2);
    EXPECT_THROW((Signed<8>(DynUnsigned(128, 8))), std::out_of_range);
    EXPECT_THROW((Signed<4>(DynSigned(-9, 8))), std::out_of_range);
    EXPECT_THROW((Signed<8>(DynUfixed(2.5, fixed_range))), std::out_of_range);
    EXPECT_THROW((Signed<8>(DynSfixed(-2.5, fixed_range))), std::out_of_range);

    // Static fixed-point destinations from dynamic integers.
    EXPECT_EQ(value(Ufixed<7, -2>(DynUnsigned(200, 8))), 200.0);
    EXPECT_EQ(value(Ufixed<7, -2>(DynSigned(3, 8))), 3.0);
    EXPECT_THROW((Ufixed<7, -2>(DynSigned(-3, 8))), std::out_of_range);
    EXPECT_THROW((Ufixed<3, -2>(DynUnsigned(16, 8))), std::out_of_range);
    EXPECT_EQ(value(Sfixed<7, -2>(DynUnsigned(100, 8))), 100.0);
    EXPECT_EQ(value(Sfixed<7, -2>(DynSigned(-3, 8))), -3.0);
    EXPECT_THROW((Sfixed<7, -2>(DynUnsigned(200, 8))), std::out_of_range);
    EXPECT_THROW((Sfixed<3, -2>(DynSigned(-9, 8))), std::out_of_range);

    // Dynamic integer destinations from all numeric sources. The value uses the bits, not
    // the range labels.
    DynUnsigned const from_unsigned(Unsigned<8>(200), offset);
    EXPECT_EQ(from_unsigned.range(), offset);
    EXPECT_EQ(integer(from_unsigned), 200);
    EXPECT_EQ(integer(DynUnsigned(Signed<8>(3), Range{12, Direction::DOWNTO, 5})), 3);
    EXPECT_EQ(integer(DynUnsigned(Ufixed<7, -2>(5.0), fixed_range)), 5);
    EXPECT_EQ(integer(DynUnsigned(Sfixed<7, -2>(5.0), fixed_range)), 5);
    EXPECT_EQ(integer(DynUnsigned(DynSigned(3, 8), offset)), 3);
    EXPECT_EQ(integer(DynUnsigned(DynUfixed(5.0, fixed_range), offset)), 5);
    EXPECT_EQ(integer(DynUnsigned(DynSfixed(5.0, fixed_range), offset)), 5);
    EXPECT_THROW(
        DynUnsigned(Unsigned<8>(16), Range{3, Direction::DOWNTO, 0}), std::out_of_range
    );
    EXPECT_THROW(DynUnsigned(Signed<8>(-3), offset), std::out_of_range);
    EXPECT_THROW(DynUnsigned(Ufixed<7, -2>(2.5), offset), std::out_of_range);
    EXPECT_THROW(DynUnsigned(Sfixed<7, -2>(-2.0), offset), std::out_of_range);
    EXPECT_THROW(DynUnsigned(DynSigned(-3, 8), offset), std::out_of_range);
    EXPECT_THROW(DynUnsigned(DynUfixed(2.5, fixed_range), offset), std::out_of_range);
    EXPECT_THROW(DynUnsigned(DynSfixed(-2.0, fixed_range), offset), std::out_of_range);

    DynSigned const from_signed(Signed<8>(-3), offset);
    EXPECT_EQ(from_signed.range(), offset);
    EXPECT_EQ(integer(from_signed), -3);
    EXPECT_EQ(integer(DynSigned(Unsigned<8>(127), offset)), 127);
    EXPECT_EQ(integer(DynSigned(Ufixed<7, -2>(5.0), fixed_range)), 5);
    EXPECT_EQ(integer(DynSigned(Sfixed<7, -2>(-2.0), fixed_range)), -2);
    EXPECT_EQ(integer(DynSigned(DynUnsigned(127, 8), offset)), 127);
    EXPECT_EQ(integer(DynSigned(DynUfixed(5.0, fixed_range), offset)), 5);
    EXPECT_EQ(integer(DynSigned(DynSfixed(-2.0, fixed_range), offset)), -2);
    EXPECT_THROW(DynSigned(Unsigned<8>(128), offset), std::out_of_range);
    EXPECT_THROW(
        DynSigned(Signed<8>(-9), Range{3, Direction::DOWNTO, 0}), std::out_of_range
    );
    EXPECT_THROW(DynSigned(Ufixed<7, -2>(2.5), offset), std::out_of_range);
    EXPECT_THROW(DynSigned(Sfixed<7, -2>(-2.5), offset), std::out_of_range);
    EXPECT_THROW(DynSigned(DynUnsigned(128, 8), offset), std::out_of_range);
    EXPECT_THROW(DynSigned(DynUfixed(2.5, fixed_range), offset), std::out_of_range);
    EXPECT_THROW(DynSigned(DynSfixed(-2.5, fixed_range), offset), std::out_of_range);

    // A TO range has no numeric value, so no destination takes a TO source. A static TO
    // source is a compile error.
    EXPECT_THROW((Ufixed<7, -2>(DynUnsigned(5, ascending))), std::invalid_argument);
    auto const to_integer = BitVector("00000101", ascending).as<DynUnsigned>();
    EXPECT_THROW((void)(DynUfixed(1, fixed_range) + to_integer), std::invalid_argument);
    EXPECT_THROW((void)(to_integer * DynSfixed(1, fixed_range)), std::invalid_argument);
    EXPECT_THROW((Unsigned<8>(DynUnsigned(5, ascending))), std::invalid_argument);
    EXPECT_THROW((Signed<8>(DynSigned(5, ascending))), std::invalid_argument);
    EXPECT_THROW(DynUnsigned(DynSigned(5, ascending), fixed_range), std::invalid_argument);
    EXPECT_THROW(DynSigned(DynUnsigned(5, ascending), fixed_range), std::invalid_argument);
    EXPECT_THROW(
        DynSigned(BitVector("0101", ascending).as<DynSfixed>(), fixed_range),
        std::invalid_argument
    );

    // No constructor from the same type with a range, and none without a range.
    static_assert(!std::constructible_from<DynUnsigned, DynUnsigned const&, Range>);
    static_assert(!std::constructible_from<DynSigned, DynSigned const&, Range>);
    static_assert(!std::constructible_from<DynUnsigned, Unsigned<8> const&>);
    static_assert(!std::convertible_to<DynUnsigned const&, Unsigned<8>>);
    static_assert(!std::convertible_to<DynSigned const&, Sfixed<7, -2>>);

    // A static destination from a static source stays a constant expression.
    static_assert(static_cast<int>(Signed<8>(Ufixed<7, -2>(5))) == 5);
    static_assert(static_cast<int>(Unsigned<4>(Signed<8>(15))) == 15);
}

template <Range R>
void check_bit_containers_from(std::string const& pattern) {
    BitArray<R> const bits(pattern);
    Range const fixed{R.left, Direction::DOWNTO, R.right};
    BitVector const vector(pattern, fixed);
    Range const reset{
        static_cast<Range::value_type>(pattern.size()) - 1, Direction::DOWNTO, 0
    };
    Range const ascending{
        0, Direction::TO, static_cast<Range::value_type>(pattern.size()) - 1
    };
    auto check = [&](auto const& source) {
        BitArray<R> const array(source);
        EXPECT_TRUE(std::ranges::equal(array, bits));
        BitVector const reset_vector(source);
        EXPECT_EQ(reset_vector.range(), reset);
        EXPECT_TRUE(std::ranges::equal(reset_vector, bits));
        BitVector const ranged_vector(source, ascending);
        EXPECT_EQ(ranged_vector.range(), ascending);
        EXPECT_TRUE(std::ranges::equal(ranged_vector, bits));
    };
    check(bits.template as<Unsigned<R>>());
    check(bits.template as<Signed<R>>());
    check(bits.template as<Ufixed<R>>());
    check(bits.template as<Sfixed<R>>());
    check(vector.as<DynUnsigned>());
    check(vector.as<DynSigned>());
    check(vector.as<DynUfixed>());
    check(vector.as<DynSfixed>());
    check(std::vector<Bit>(bits.begin(), bits.end()));
    BitArray<R> const from_vector(vector);
    EXPECT_TRUE(std::ranges::equal(from_vector, bits));
    EXPECT_EQ(BitVector(vector, ascending).range(), ascending);
}

TEST(DynFixed, bit_containers_from_bit_ranges) {
    check_bit_containers_from<Range{3, Direction::DOWNTO, -4}>("10110010");
    check_bit_containers_from<Range{40, Direction::DOWNTO, -29}>(
        "1011001010110010101100101011001010110010101100101011001010110010101101"
    );

    static_assert(!std::is_convertible_v<Unsigned<8>, BitArray<8>>);
    static_assert(!std::is_convertible_v<Sfixed<3, -4>, BitArray<3, -4>>);
    static_assert(!std::is_convertible_v<DynUnsigned, BitVector>);
    static_assert(!std::is_convertible_v<DynSfixed&&, BitVector>);
    static_assert(!std::is_convertible_v<detail::UInt<8>, Unsigned<8>>);
    static_assert(!std::is_convertible_v<detail::UInt<8>, BitArray<8>>);
    static_assert(!std::is_convertible_v<detail::SInt<8>, Sfixed<3, -4>>);

    EXPECT_THROW(BitArray<8>(Unsigned<7>(5)), std::invalid_argument);
    EXPECT_THROW(BitArray<8>(DynUnsigned(5, 9)), std::invalid_argument);
    EXPECT_THROW(BitArray<8>(BitVector("1010")), std::invalid_argument);
    EXPECT_THROW(
        BitVector(Ufixed<3, -4>(1.5), Range{3, Direction::DOWNTO, 0}), std::invalid_argument
    );
}

template <typename T, Range::value_type N>
concept HasScalb = requires(T const& x) { x.template scalb<N>(); };

TEST(DynFixed, scalb_moves_the_range) {
    constexpr auto max = std::numeric_limits<Range::value_type>::max();
    constexpr auto min = std::numeric_limits<Range::value_type>::min();

    Ufixed<2, -2> const half(0.5);
    auto const two = half.scalb<2>();
    static_assert(std::is_same_v<decltype(two), Ufixed<4, 0> const>);
    EXPECT_DOUBLE_EQ(static_cast<double>(two), 2.0);
    EXPECT_EQ(detail::storage(two), detail::storage(half));
    EXPECT_DOUBLE_EQ(static_cast<double>(half.scalb<-1>()), 0.25);
    Sfixed<3, -2> const negative(-1.5);
    auto const scaled = negative.scalb<3>();
    static_assert(std::is_same_v<decltype(scaled), Sfixed<6, 1> const>);
    EXPECT_DOUBLE_EQ(static_cast<double>(scaled), -12.0);
    static_assert(HasScalb<Ufixed<Range{max, Direction::DOWNTO, max - 3}>, 0>);
    static_assert(!HasScalb<Ufixed<Range{max, Direction::DOWNTO, max - 3}>, 1>);
    static_assert(!HasScalb<Sfixed<Range{min + 3, Direction::DOWNTO, min}>, -1>);

    DynUfixed const dyn_half(0.5, {2, Direction::DOWNTO, -2});
    DynUfixed const dyn_two = dyn_half.scalb(2);
    EXPECT_EQ(dyn_two.range(), (Range{4, Direction::DOWNTO, 0}));
    EXPECT_DOUBLE_EQ(static_cast<double>(dyn_two), 2.0);
    DynSfixed const dyn_scaled = DynSfixed(-1.5, {3, Direction::DOWNTO, -2}).scalb(-3);
    EXPECT_EQ(dyn_scaled.range(), (Range{0, Direction::DOWNTO, -5}));
    EXPECT_DOUBLE_EQ(static_cast<double>(dyn_scaled), -0.1875);
    EXPECT_THROW(
        static_cast<void>(BitVector("0001", Range{max, Direction::DOWNTO, max - 3})
                              .as<DynUfixed>()
                              .scalb(1)),
        std::overflow_error
    );
    EXPECT_THROW(
        static_cast<void>(BitVector("0001", Range{min + 3, Direction::DOWNTO, min})
                              .as<DynSfixed>()
                              .scalb(-1)),
        std::overflow_error
    );
    EXPECT_THROW(
        static_cast<void>(
            BitVector("0001", Range{0, Direction::TO, 3}).as<DynUfixed>().scalb(1)
        ),
        std::invalid_argument
    );
}

TEST(DynFixed, float_conversion_keeps_each_significand_bit) {
    double const odd = 1.0 + std::numeric_limits<double>::epsilon();
    EXPECT_EQ(static_cast<double>(Ufixed<1, -52>(odd)), odd);
    EXPECT_EQ(static_cast<double>(DynUfixed(odd, {1, Direction::DOWNTO, -52})), odd);

    unsigned long long const tie = (1ULL << 54) + 2;
    unsigned long long const above_tie = (1ULL << 54) + 3;
    EXPECT_EQ(static_cast<double>(Ufixed<199, 0>(tie)), 0x1p54);
    EXPECT_EQ(static_cast<double>(Ufixed<199, 0>(above_tie)), 0x1p54 + 4);
    EXPECT_EQ(static_cast<double>(Sfixed<199, 0>(-static_cast<long long>(tie))), -0x1p54);
    EXPECT_EQ(
        static_cast<double>(Sfixed<199, 0>(-static_cast<long long>(above_tie))), -0x1p54 - 4
    );
    Range const wide{199, Direction::DOWNTO, 0};
    EXPECT_EQ(static_cast<double>(DynUfixed(tie, wide)), 0x1p54);
    EXPECT_EQ(static_cast<double>(DynUfixed(above_tie, wide)), 0x1p54 + 4);
    EXPECT_EQ(static_cast<double>(DynSfixed(-static_cast<long long>(tie), wide)), -0x1p54);
    EXPECT_EQ(
        static_cast<double>(DynSfixed(-static_cast<long long>(above_tie), wide)),
        -0x1p54 - 4
    );
}

TEST(DynFixed, division_guard_bits_come_from_quotient_and_remainder) {
    auto expect_quotient =
        [](auto const& lhs, auto const& rhs, size_t guards, double value) {
            EXPECT_DOUBLE_EQ(
                static_cast<double>(lhs.divide(rhs, round_mode::round, guards)), value
            );
        };
    expect_quotient(Ufixed<3, 0>(7), Ufixed<3, 0>(13), 3, 0.5);
    expect_quotient(Ufixed<3, 0>(7), Ufixed<3, 0>(13), 4, 0.5625);
    expect_quotient(Ufixed<7, 4>(16), Ufixed<2, 0>(3), 2, 4.0);
    expect_quotient(Ufixed<7, 4>(16), Ufixed<2, 0>(3), 3, 6.0);
    expect_quotient(Ufixed<7, 4>(32), Ufixed<1, 0>(3), 2, 8.0);
    expect_quotient(Ufixed<7, 4>(32), Ufixed<1, 0>(3), 3, 12.0);

    Range const r30{3, Direction::DOWNTO, 0};
    Range const r74{7, Direction::DOWNTO, 4};
    expect_quotient(DynUfixed(7, r30), DynUfixed(13, r30), 3, 0.5);
    expect_quotient(DynUfixed(7, r30), DynUfixed(13, r30), 4, 0.5625);
    expect_quotient(DynUfixed(16, r74), DynUfixed(3, {2, Direction::DOWNTO, 0}), 2, 4.0);
    expect_quotient(DynUfixed(16, r74), DynUfixed(3, {2, Direction::DOWNTO, 0}), 3, 6.0);
    expect_quotient(DynUfixed(32, r74), DynUfixed(3, {1, Direction::DOWNTO, 0}), 2, 8.0);
    expect_quotient(DynUfixed(32, r74), DynUfixed(3, {1, Direction::DOWNTO, 0}), 3, 12.0);
}

TEST(DynFixed, static_and_dynamic_compare_range_and_value) {
    EXPECT_EQ((Ufixed<3, -4>(1.5)), (Ufixed<3, -4>(1.5).as<DynUfixed>()));
    EXPECT_EQ((Ufixed<3, -4>(1.5).as<DynUfixed>()), (Ufixed<3, -4>(1.5)));
    EXPECT_NE((Ufixed<3, -4>(1.5)), (Ufixed<3, -4>(1.25).as<DynUfixed>()));
    EXPECT_NE((Ufixed<3, -4>(1.5)), (Ufixed<4, -3>(1.5).as<DynUfixed>()));
    EXPECT_EQ((Ufixed<3, -4>(5)), (DynUfixed(5, {3, Direction::DOWNTO, -4})));
    EXPECT_EQ((Sfixed<3, -4>(-1.5)), (Sfixed<3, -4>(-1.5).as<DynSfixed>()));
    EXPECT_EQ((Sfixed<3, -4>(-1.5).as<DynSfixed>()), (Sfixed<3, -4>(-1.5)));
    EXPECT_NE((Sfixed<3, -4>(-1.5)), (Sfixed<3, -4>(1.5).as<DynSfixed>()));
    EXPECT_EQ((Sfixed<100, -50>(-0.5)), (Sfixed<100, -50>(-0.5).as<DynSfixed>()));
}

TEST(DynFixed, signed_compound_keeps_the_value_of_an_unsigned_integer) {
    Range const range{100, Direction::DOWNTO, -4};
    DynSfixed sum(0, range);
    sum += 0xFFFFFFFFU;
    EXPECT_EQ(static_cast<long long>(sum), 4294967295LL);
    sum -= 0xFFFFFFFFU;
    EXPECT_EQ(static_cast<long long>(sum), 0);
    sum += std::numeric_limits<unsigned long long>::max();
    EXPECT_EQ(
        static_cast<unsigned long long>(sum), std::numeric_limits<unsigned long long>::max()
    );

    DynSfixed product(1, range);
    product *= 0xFFFFFFFFU;
    EXPECT_EQ(static_cast<long long>(product), 4294967295LL);
    product /= 0xFFFFFFFFU;
    EXPECT_EQ(static_cast<long long>(product), 1);

    DynSfixed remainder(5, range);
    remainder %= 0xFFFFFFFFU;
    EXPECT_EQ(static_cast<long long>(remainder), 5);

    DynSfixed coarse(64, Range{100, Direction::DOWNTO, 5});
    coarse += 0xFFFFFFFFU;
    EXPECT_EQ(static_cast<long long>(coarse), 4294967328LL);
}

TEST(DynFixed, compound_add_and_subtract_wrap_to_the_left_range) {
    Range const range{3, Direction::DOWNTO, -2};

    DynUfixed u(1.5, range);
    u += DynUfixed(6, Range{2, Direction::DOWNTO, 1});
    EXPECT_DOUBLE_EQ(static_cast<double>(u), 7.5);
    u += DynUfixed(12, Range{3, Direction::DOWNTO, 2});
    EXPECT_DOUBLE_EQ(static_cast<double>(u), 3.5);
    u += DynUfixed(64, Range{8, Direction::DOWNTO, 6});
    EXPECT_DOUBLE_EQ(static_cast<double>(u), 3.5);
    u += DynUfixed(Range{-1, Direction::DOWNTO, 0});
    EXPECT_DOUBLE_EQ(static_cast<double>(u), 3.5);
    u += u;
    EXPECT_DOUBLE_EQ(static_cast<double>(u), 7.0);
    u -= DynUfixed(2, Range{1, Direction::DOWNTO, 1});
    EXPECT_DOUBLE_EQ(static_cast<double>(u), 5.0);
    u -= DynUfixed(1.25, range);
    EXPECT_DOUBLE_EQ(static_cast<double>(u), 3.75);
    u -= u;
    EXPECT_DOUBLE_EQ(static_cast<double>(u), 0.0);

    DynUfixed small(1, range);
    small -= DynUfixed(1.25, range);
    EXPECT_DOUBLE_EQ(static_cast<double>(small), 15.75);
    small -= DynUfixed(16, Range{4, Direction::DOWNTO, 0});
    EXPECT_DOUBLE_EQ(static_cast<double>(small), 15.75);
    small -= DynUfixed(2, Range{1, Direction::DOWNTO, 1});
    EXPECT_DOUBLE_EQ(static_cast<double>(small), 13.75);
    small -= DynUfixed(16, Range{4, Direction::DOWNTO, 4});
    EXPECT_DOUBLE_EQ(static_cast<double>(small), 13.75);

    DynUfixed finer_difference(1, range);
    finer_difference -= DynUfixed(1.125, Range{0, Direction::DOWNTO, -3});
    EXPECT_DOUBLE_EQ(static_cast<double>(finer_difference), 15.75);

    DynUfixed finer(1.5, range);
    finer += DynUfixed(0.125, Range{0, Direction::DOWNTO, -3});
    EXPECT_DOUBLE_EQ(static_cast<double>(finer), 1.5);

    DynSfixed s(7.5, range);
    s += DynSfixed(1, Range{1, Direction::DOWNTO, 0});
    EXPECT_DOUBLE_EQ(static_cast<double>(s), -7.5);
    s -= DynSfixed(-2, Range{1, Direction::DOWNTO, 1});
    EXPECT_DOUBLE_EQ(static_cast<double>(s), -5.5);
    s += s;
    EXPECT_DOUBLE_EQ(static_cast<double>(s), 5.0);
    s -= s;
    EXPECT_DOUBLE_EQ(static_cast<double>(s), 0.0);

    DynSfixed signed_finer(-1, range);
    signed_finer += DynSfixed(0.125, Range{1, Direction::DOWNTO, -3});
    EXPECT_DOUBLE_EQ(static_cast<double>(signed_finer), -1.0);
    signed_finer -= DynSfixed(-0.25, Range{1, Direction::DOWNTO, -3});
    EXPECT_DOUBLE_EQ(static_cast<double>(signed_finer), -0.75);
    signed_finer -= DynSfixed(0.125, Range{1, Direction::DOWNTO, -3});
    EXPECT_DOUBLE_EQ(static_cast<double>(signed_finer), -1.0);
}

TEST(DynFixed, compound_division_truncates_the_quotient_of_the_binary_operator) {
    Range const range{3, Direction::DOWNTO, -2};
    DynSfixed const dividend(-1, range);
    DynSfixed const divisor(3.9990234375, Range{4, Direction::DOWNTO, -10});
    DynSfixed quotient = dividend;
    quotient /= divisor;
    EXPECT_EQ(quotient, (dividend / divisor).resize(range));
    EXPECT_DOUBLE_EQ(static_cast<double>(quotient), -0.25);

    Sfixed<3, -2> static_quotient(-1);
    static_quotient /= Sfixed<4, -10>(3.9990234375);
    EXPECT_EQ(
        static_quotient,
        ((Sfixed<3, -2>(-1) / Sfixed<4, -10>(3.9990234375)).resize<3, -2>())
    );

    Ufixed<3, -2> mixed_quotient(1);
    mixed_quotient /= Sfixed<4, -10>(-3.9990234375);
    EXPECT_DOUBLE_EQ(static_cast<double>(mixed_quotient), 15.75);

    Sfixed<3, -2> dynamic_divisor(-1);
    dynamic_divisor /= divisor;
    EXPECT_EQ(dynamic_divisor, static_quotient);
}

TEST(DynFixed, compound_with_native_integer_wraps_to_the_left_range) {
    Range const range{3, Direction::DOWNTO, -2};

    DynSfixed s(7, range);
    s += 1;
    EXPECT_DOUBLE_EQ(static_cast<double>(s), -8.0);
    s -= 1;
    EXPECT_DOUBLE_EQ(static_cast<double>(s), 7.0);
    s += -16;
    EXPECT_DOUBLE_EQ(static_cast<double>(s), 7.0);
    s *= 3;
    EXPECT_DOUBLE_EQ(static_cast<double>(s), 5.0);
    s *= -1;
    EXPECT_DOUBLE_EQ(static_cast<double>(s), -5.0);

    DynSfixed signed_coarse(2, Range{7, Direction::DOWNTO, 1});
    signed_coarse += 3;
    EXPECT_EQ(static_cast<int>(signed_coarse), 4);
    signed_coarse -= 7;
    EXPECT_EQ(static_cast<int>(signed_coarse), -4);

    DynUfixed u(1.5, range);
    u += 2;
    EXPECT_DOUBLE_EQ(static_cast<double>(u), 3.5);
    u -= 1;
    EXPECT_DOUBLE_EQ(static_cast<double>(u), 2.5);
    u += -1;
    EXPECT_DOUBLE_EQ(static_cast<double>(u), 1.5);
    u -= -14;
    EXPECT_DOUBLE_EQ(static_cast<double>(u), 15.5);
    u += 1;
    EXPECT_DOUBLE_EQ(static_cast<double>(u), 0.5);
    u -= 1;
    EXPECT_DOUBLE_EQ(static_cast<double>(u), 15.5);
    u += -1;
    EXPECT_DOUBLE_EQ(static_cast<double>(u), 14.5);
    u *= 3U;
    EXPECT_DOUBLE_EQ(static_cast<double>(u), 11.5);
    u *= -1;
    EXPECT_DOUBLE_EQ(static_cast<double>(u), 4.5);
    u /= -2;
    EXPECT_DOUBLE_EQ(static_cast<double>(u), 13.75);

    DynUfixed unsigned_coarse(2, Range{7, Direction::DOWNTO, 1});
    unsigned_coarse += 3;
    EXPECT_EQ(static_cast<int>(unsigned_coarse), 4);
    unsigned_coarse -= 1;
    EXPECT_EQ(static_cast<int>(unsigned_coarse), 2);
    unsigned_coarse += -2;
    EXPECT_EQ(static_cast<int>(unsigned_coarse), 0);

    DynSfixed signed_null(Range{-1, Direction::DOWNTO, 0});
    signed_null += 1;
    signed_null *= 2;
    EXPECT_EQ(signed_null.size(), 0U);
    DynUfixed unsigned_null(Range{-1, Direction::DOWNTO, 0});
    unsigned_null += 1;
    unsigned_null -= 1;
    unsigned_null *= 2;
    EXPECT_EQ(unsigned_null.size(), 0U);

    DynSfixed signed_to(Range{0, Direction::TO, 3});
    EXPECT_THROW(signed_to += 1, std::invalid_argument);
    EXPECT_THROW(signed_to *= 1, std::invalid_argument);
    DynUfixed unsigned_to(Range{0, Direction::TO, 3});
    EXPECT_THROW(unsigned_to += 1, std::invalid_argument);
    EXPECT_THROW(unsigned_to *= 1, std::invalid_argument);
}

TEST(DynFixed, float_construction_rounds_from_the_guard_bits) {
    Range const coarse{20, Direction::DOWNTO, 9};
    EXPECT_DOUBLE_EQ(
        static_cast<double>(
            DynUfixed(284.73, coarse, overflow_mode::wrap, round_mode::round)
        ),
        0.0
    );
    EXPECT_DOUBLE_EQ(
        static_cast<double>(
            DynUfixed(284.73, coarse, overflow_mode::wrap, round_mode::round, 64)
        ),
        512.0
    );
    EXPECT_DOUBLE_EQ(
        static_cast<double>(Ufixed<20, 9>(284.73, overflow_mode::wrap, round_mode::round)),
        0.0
    );

    Range const fine{-15, Direction::DOWNTO, -16};
    double const tiny = -8.8852347157624653e-10;
    EXPECT_DOUBLE_EQ(static_cast<double>(DynSfixed(tiny, fine)), 0.0);
    EXPECT_DOUBLE_EQ(
        static_cast<double>(
            DynSfixed(tiny, fine, overflow_mode::wrap, round_mode::truncate, 64)
        ),
        -std::ldexp(1.0, -16)
    );
    EXPECT_DOUBLE_EQ(static_cast<double>(Sfixed<-15, -16>(tiny)), 0.0);

    Range const integer{3, Direction::DOWNTO, 0};
    EXPECT_DOUBLE_EQ(
        static_cast<double>(
            DynUfixed(2.75, integer, overflow_mode::wrap, round_mode::round)
        ),
        3.0
    );
    EXPECT_DOUBLE_EQ(
        static_cast<double>(
            DynUfixed(2.75, integer, overflow_mode::wrap, round_mode::round, 0)
        ),
        2.0
    );
    EXPECT_DOUBLE_EQ(
        static_cast<double>(
            DynSfixed(-2.75, integer, overflow_mode::wrap, round_mode::truncate, 0)
        ),
        -2.0
    );
}

// LCOV_EXCL_BR_START -- gtest macros generate noisy uncovered branches
#include <algorithm>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include <coconext/types.hpp>

using namespace coconext::types;
using namespace coconext::types::literals;

// -- Find -------------------------------------------------------------------

TEST(TestLogicArray, FindLogicElement) {
    auto a = "01XZ"_l;
    auto it = std::find(a.begin(), a.end(), 'X'_l);
    ASSERT_NE(it, a.end());
    EXPECT_EQ(*it, 'X'_l);
}

// -- Bitwise array operations: AND ------------------------------------------

TEST(TestLogicArray, AndLogic) {
    Vector<Logic> a({'1'_l, '0'_l, 'X'_l, '1'_l});
    Vector<Logic> b({'1'_l, '1'_l, '1'_l, '0'_l});
    auto c = a & b;
    static_assert(std::is_same_v<decltype(c), Vector<Logic>>);
    EXPECT_EQ(c.range(), Range(3, Direction::DOWNTO, 0));
    EXPECT_EQ(c[3], '1'_l);
    EXPECT_EQ(c[2], '0'_l);
    EXPECT_EQ(c[1], 'X'_l);
    EXPECT_EQ(c[0], '0'_l);
}

// -- Bitwise array operations: OR -------------------------------------------

TEST(TestLogicArray, OrLogic) {
    Vector<Logic> a({'1'_l, '0'_l, 'X'_l, '0'_l});
    Vector<Logic> b({'0'_l, '0'_l, '1'_l, '0'_l});
    auto c = a | b;
    EXPECT_EQ(c[3], '1'_l);
    EXPECT_EQ(c[2], '0'_l);
    EXPECT_EQ(c[1], '1'_l);
    EXPECT_EQ(c[0], '0'_l);
}

// -- Bitwise array operations: XOR ------------------------------------------

TEST(TestLogicArray, XorLogic) {
    Vector<Logic> a({'1'_l, '0'_l, '1'_l, '0'_l});
    Vector<Logic> b({'1'_l, '1'_l, '0'_l, '0'_l});
    auto c = a ^ b;
    EXPECT_EQ(c[3], '0'_l);
    EXPECT_EQ(c[2], '1'_l);
    EXPECT_EQ(c[1], '1'_l);
    EXPECT_EQ(c[0], '0'_l);
}

// -- Bitwise array operations: NOT ------------------------------------------

TEST(TestLogicArray, NotLogic) {
    Vector<Logic> a({'0'_l, '1'_l, 'X'_l, 'Z'_l});
    auto c = ~a;
    static_assert(std::is_same_v<decltype(c), Vector<Logic>>);
    EXPECT_EQ(c.range(), Range(3, Direction::DOWNTO, 0));
    EXPECT_EQ(c[3], '1'_l);
    EXPECT_EQ(c[2], '0'_l);
    EXPECT_EQ(c[1], 'X'_l);
    EXPECT_EQ(c[0], 'X'_l);
}

TEST(TestLogicArray, NotBit) {
    Vector<Bit> a({'0'_b, '1'_b, '0'_b, '1'_b});
    auto c = ~a;
    static_assert(std::is_same_v<decltype(c), Vector<Bit>>);
    EXPECT_EQ(c.range(), Range(3, Direction::DOWNTO, 0));
    EXPECT_EQ(c[3], '1'_b);
    EXPECT_EQ(c[2], '0'_b);
    EXPECT_EQ(c[1], '1'_b);
    EXPECT_EQ(c[0], '0'_b);
}

TEST(TestBitArray, NotPacked) {
    auto a = ~BitArray<100>{};
    static_assert(std::is_same_v<decltype(a), BitArray<100>>);
    EXPECT_EQ(to_string(a), std::string(100, '1'));
    EXPECT_EQ(to_string(~a), std::string(100, '0'));

    auto s = ~Signed<4>(-3);
    static_assert(std::is_same_v<decltype(s), BitArray<4>>);
    EXPECT_EQ(to_string(s), "0010");

    auto v = ~BitVector("0101", Range(0, Direction::TO, 3));
    static_assert(std::is_same_v<decltype(v), BitVector>);
    EXPECT_EQ(v.range(), Range(3, Direction::DOWNTO, 0));
    EXPECT_EQ(to_string(v), "1010");
    EXPECT_EQ(to_string(~BitVector(100)), std::string(100, '1'));
}

TEST(TestBitArray, BitwisePacked) {
    auto const ones = ~BitArray<100>{};
    auto a = ones & BitArray<100>{};
    static_assert(std::is_same_v<decltype(a), BitArray<100>>);
    EXPECT_EQ(to_string(a), std::string(100, '0'));
    EXPECT_EQ(to_string(ones | a), std::string(100, '1'));
    EXPECT_EQ(to_string(ones ^ ones), std::string(100, '0'));

    auto m = Unsigned<4>(12) ^ Signed<4>(-3);
    static_assert(std::is_same_v<decltype(m), BitArray<4>>);
    EXPECT_EQ(to_string(m), "0001");

    BitVector v("0011");
    auto d = "0101"_b & v;
    static_assert(std::is_same_v<decltype(d), BitVector>);
    EXPECT_EQ(d.range(), Range(3, Direction::DOWNTO, 0));
    EXPECT_EQ(to_string(d), "0001");
    EXPECT_EQ(to_string(v | DynSigned(-3, 4)), "1111");
    EXPECT_THROW((void)(v & BitVector("011")), std::invalid_argument);

    static_assert(std::is_same_v<decltype(BitArray<0>{} & Signed<0>{}), BitArray<0>>);
}

TEST(TestBitArray, CompoundPacked) {
    auto a = ~BitArray<100>{};
    a &= BitArray<100>{};
    EXPECT_EQ(to_string(a), std::string(100, '0'));
    a |= ~BitArray<100>{};
    EXPECT_EQ(to_string(a), std::string(100, '1'));
    a ^= a;
    EXPECT_EQ(to_string(a), std::string(100, '0'));

    Signed<4> s(-3);
    s ^= Unsigned<4>(12);
    EXPECT_EQ(s, Signed<4>(1));
    s |= "1000"_b;
    EXPECT_EQ(s, Signed<4>(-7));

    BitVector v("0011", Range(0, Direction::TO, 3));
    v &= "0101"_b;
    EXPECT_EQ(v.range(), Range(0, Direction::TO, 3));
    EXPECT_EQ(to_string(v), "0001");
    DynSigned ds(-3, 4);
    ds &= v;
    EXPECT_EQ(ds, DynSigned(1, 4));
    EXPECT_THROW(v &= BitVector("011"), std::invalid_argument);

    auto b = "0100"_b;
    b |= v;
    EXPECT_EQ(to_string(b), "0101");
}

TEST(TestLogicArray, NotEmpty) {
    auto sl = ~LogicArray<0>{};
    static_assert(std::is_same_v<decltype(sl), LogicArray<0>>);
    EXPECT_EQ(sl.range().length(), 0U);

    auto sb = ~BitArray<0>{};
    static_assert(std::is_same_v<decltype(sb), BitArray<0>>);
    EXPECT_EQ(sb.range().length(), 0U);

    auto dl = ~Vector<Logic>({});
    EXPECT_EQ(dl.range().length(), 0U);

    auto db = ~Vector<Bit>({});
    EXPECT_EQ(db.range().length(), 0U);
}

// -- Bitwise operations: edge cases -----------------------------------------

TEST(TestLogicArray, VectorBitwiseMatchesScalarOperators) {
    std::string const chars = "01XZUWLH-";
    std::string lhs_text;
    std::string rhs_text;
    for (char a : chars) {
        for (char b : chars) {
            lhs_text += a;
            rhs_text += b;
        }
    }
    Vector<Logic> const lhs(lhs_text);
    Vector<Logic> const rhs(rhs_text);
    auto const and_result = lhs & rhs;
    auto const or_result = lhs | rhs;
    auto const xor_result = lhs ^ rhs;
    auto const not_result = ~lhs;
    for (auto const index : lhs.range()) {
        EXPECT_EQ(and_result[index], lhs[index] & rhs[index]);
        EXPECT_EQ(or_result[index], lhs[index] | rhs[index]);
        EXPECT_EQ(xor_result[index], lhs[index] ^ rhs[index]);
        EXPECT_EQ(not_result[index], ~lhs[index]);
    }
}

TEST(TestLogicArray, VectorBitwiseOfZerosAndOnes) {
    std::string lhs_text;
    std::string rhs_text;
    for (size_t i = 0; i < 70; ++i) {
        lhs_text += i % 2 == 0 ? '1' : '0';
        rhs_text += i % 3 == 0 ? '1' : '0';
    }
    std::string and_text;
    std::string or_text;
    std::string xor_text;
    std::string not_text;
    for (size_t i = 0; i < 70; ++i) {
        bool const a = lhs_text[i] == '1';
        bool const b = rhs_text[i] == '1';
        and_text += a && b ? '1' : '0';
        or_text += a || b ? '1' : '0';
        xor_text += a != b ? '1' : '0';
        not_text += a ? '0' : '1';
    }
    Vector<Logic> const lhs(lhs_text);
    Vector<Logic> const rhs(rhs_text);
    EXPECT_EQ(to_string(lhs & rhs), and_text);
    EXPECT_EQ(to_string(lhs | rhs), or_text);
    EXPECT_EQ(to_string(lhs ^ rhs), xor_text);
    EXPECT_EQ(to_string(~lhs), not_text);
}

TEST(TestLogicArray, BitwiseLengthMismatch) {
    Vector<Logic> a({'0'_l, '1'_l});
    Vector<Logic> b({'0'_l, '1'_l, 'X'_l});
    EXPECT_THROW((void)(a & b), std::invalid_argument);
    EXPECT_THROW((void)(a | b), std::invalid_argument);
    EXPECT_THROW((void)(a ^ b), std::invalid_argument);
}

TEST(TestLogicArray, BitwiseEmpty) {
    Vector<Logic> a({});
    Vector<Logic> b({});
    auto c = a & b;
    EXPECT_EQ(c.range().length(), 0U);
}

TEST(TestLogicArray, BitwiseResultRange) {
    Vector<Logic> a({'0'_l, '1'_l, '1'_l}, Range(5, Direction::DOWNTO, 3));
    Vector<Logic> b({'1'_l, '1'_l, '0'_l});
    auto c = a & b;
    EXPECT_EQ(c.range(), Range(2, Direction::DOWNTO, 0));
    EXPECT_EQ(c[2], '0'_l);
    EXPECT_EQ(c[1], '1'_l);
    EXPECT_EQ(c[0], '0'_l);
}

TEST(TestLogicArray, BitwiseOnSlice) {
    Vector<Logic> a({'0'_l, '1'_l, '1'_l, '0'_l});
    Vector<Logic> b({'1'_l, '0'_l});
    auto s = a[{2, 1}];
    auto c = s & b;
    static_assert(std::is_same_v<decltype(c), Vector<Logic>>);
    EXPECT_EQ(c.range(), Range(1, Direction::DOWNTO, 0));
    EXPECT_EQ(c[1], '1'_l);
    EXPECT_EQ(c[0], '0'_l);
}

TEST(TestLogicArray, BitwiseOnStaticArraySlice) {
    Array<Logic, 4> a({'0'_l, '1'_l, '1'_l, '0'_l});
    Array<Logic, 4> b({'1'_l, '0'_l, '1'_l, '1'_l});
    auto sa = a[{1, 2}];
    auto sb = b[{1, 2}];
    auto c = sa & sb;
    static_assert(std::is_same_v<decltype(c), Vector<Logic>>);
    EXPECT_EQ(c.range(), Range(1, Direction::DOWNTO, 0));
    EXPECT_EQ(c[1], '0'_l);
    EXPECT_EQ(c[0], '1'_l);
}

TEST(TestLogicArray, MixedLogicBitAnd) {
    Vector<Logic> a({'0'_l, '1'_l, 'X'_l});
    Vector<Bit> b({'1'_b, '1'_b, '1'_b});
    auto c = a & b;
    static_assert(std::is_same_v<decltype(c), Vector<Logic>>);
    EXPECT_EQ(c[2], '0'_l);
    EXPECT_EQ(c[1], '1'_l);
    EXPECT_EQ(c[0], 'X'_l);
}

TEST(TestLogicArray, MixedLogicBitOr) {
    Vector<Logic> a({'0'_l, '1'_l, 'X'_l});
    Vector<Bit> b({'0'_b, '0'_b, '1'_b});
    auto c = a | b;
    static_assert(std::is_same_v<decltype(c), Vector<Logic>>);
    EXPECT_EQ(c[2], '0'_l);
    EXPECT_EQ(c[1], '1'_l);
    EXPECT_EQ(c[0], '1'_l);
}

TEST(TestLogicArray, MixedLogicBitXor) {
    Vector<Logic> a({'0'_l, '1'_l, 'X'_l});
    Vector<Bit> b({'1'_b, '1'_b, '0'_b});
    auto c = a ^ b;
    static_assert(std::is_same_v<decltype(c), Vector<Logic>>);
    EXPECT_EQ(c[2], '1'_l);
    EXPECT_EQ(c[1], '0'_l);
    EXPECT_EQ(c[0], 'X'_l);
}

// -- Bitwise scalar+array broadcasts ----------------------------------------

TEST(TestLogicArray, AndScalarLHSVector) {
    Vector<Logic> a({'1'_l, '0'_l, 'X'_l, '1'_l});
    auto c = '1'_l & a;
    static_assert(std::is_same_v<decltype(c), Vector<Logic>>);
    EXPECT_EQ(c.range(), Range(3, Direction::DOWNTO, 0));
    EXPECT_EQ(c[3], '1'_l);
    EXPECT_EQ(c[2], '0'_l);
    EXPECT_EQ(c[1], 'X'_l);
    EXPECT_EQ(c[0], '1'_l);
}

TEST(TestLogicArray, AndScalarRHSVector) {
    Vector<Logic> a({'1'_l, '0'_l, 'X'_l, '1'_l});
    auto c = a & '0'_l;
    static_assert(std::is_same_v<decltype(c), Vector<Logic>>);
    EXPECT_EQ(c[3], '0'_l);
    EXPECT_EQ(c[2], '0'_l);
    EXPECT_EQ(c[1], '0'_l);
    EXPECT_EQ(c[0], '0'_l);
}

TEST(TestLogicArray, OrScalarLHSVector) {
    Vector<Logic> a({'0'_l, '1'_l, 'X'_l, '0'_l});
    auto c = '0'_l | a;
    EXPECT_EQ(c[3], '0'_l);
    EXPECT_EQ(c[2], '1'_l);
    EXPECT_EQ(c[1], 'X'_l);
    EXPECT_EQ(c[0], '0'_l);
}

TEST(TestLogicArray, OrScalarRHSVector) {
    Vector<Logic> a({'0'_l, '1'_l, 'X'_l, '0'_l});
    auto c = a | '1'_l;
    EXPECT_EQ(c[3], '1'_l);
    EXPECT_EQ(c[2], '1'_l);
    EXPECT_EQ(c[1], '1'_l);
    EXPECT_EQ(c[0], '1'_l);
}

TEST(TestLogicArray, XorScalarLHSVector) {
    Vector<Logic> a({'0'_l, '1'_l, 'X'_l, '0'_l});
    auto c = '1'_l ^ a;
    EXPECT_EQ(c[3], '1'_l);
    EXPECT_EQ(c[2], '0'_l);
    EXPECT_EQ(c[1], 'X'_l);
    EXPECT_EQ(c[0], '1'_l);
}

TEST(TestLogicArray, XorScalarRHSVector) {
    Vector<Logic> a({'0'_l, '1'_l, 'X'_l, '0'_l});
    auto c = a ^ '0'_l;
    EXPECT_EQ(c[3], '0'_l);
    EXPECT_EQ(c[2], '1'_l);
    EXPECT_EQ(c[1], 'X'_l);
    EXPECT_EQ(c[0], '0'_l);
}

TEST(TestLogicArray, ScalarBitwiseStaticReturnsStatic) {
    Array<Logic, 4> a({'0'_l, '1'_l, 'X'_l, '1'_l});
    auto c = a & '1'_l;
    static_assert(
        std::is_same_v<decltype(c), Array<Logic, Range{3, Direction::DOWNTO, 0}>>
    );
    EXPECT_EQ(c[3], '0'_l);
    EXPECT_EQ(c[2], '1'_l);
    EXPECT_EQ(c[1], 'X'_l);
    EXPECT_EQ(c[0], '1'_l);
}

TEST(TestLogicArray, ScalarBitwiseMixedBitScalarLogicArray) {
    // Bit scalar combined with a Logic array: result element type follows the
    // op's deduced return (Logic, since Bit & Logic -> Logic).
    Vector<Logic> a({'0'_l, '1'_l, 'X'_l});
    auto c = '1'_b & a;
    static_assert(std::is_same_v<decltype(c), Vector<Logic>>);
    EXPECT_EQ(c[2], '0'_l);
    EXPECT_EQ(c[1], '1'_l);
    EXPECT_EQ(c[0], 'X'_l);
}

TEST(TestLogicArray, ScalarBitwiseOnSlice) {
    Vector<Logic> a({'0'_l, '1'_l, '1'_l, '0'_l});
    auto s = a[{2, 1}];
    auto c = s | '1'_l;
    static_assert(std::is_same_v<decltype(c), Vector<Logic>>);
    EXPECT_EQ(c.range(), Range(1, Direction::DOWNTO, 0));
    EXPECT_EQ(c[1], '1'_l);
    EXPECT_EQ(c[0], '1'_l);
}

// -- to_logic_array from string ---------------------------------------------

TEST(TestLogicArray, ToLogicArray) {
    auto a = Vector<Logic>("01XZ");
    EXPECT_EQ(a.range(), Range(3, Direction::DOWNTO, 0));
    EXPECT_EQ(a[3], '0'_l);
    EXPECT_EQ(a[2], '1'_l);
    EXPECT_EQ(a[1], 'X'_l);
    EXPECT_EQ(a[0], 'Z'_l);
}

TEST(TestLogicArray, ToLogicArrayCaseInsensitive) {
    auto a = Vector<Logic>("01xzulwh-");
    EXPECT_EQ(a[8], '0'_l);
    EXPECT_EQ(a[7], '1'_l);
    EXPECT_EQ(a[6], 'X'_l);
    EXPECT_EQ(a[5], 'Z'_l);
    EXPECT_EQ(a[4], 'U'_l);
    EXPECT_EQ(a[3], 'L'_l);
    EXPECT_EQ(a[2], 'W'_l);
    EXPECT_EQ(a[1], 'H'_l);
    EXPECT_EQ(a[0], '-'_l);
}

TEST(TestLogicArray, ToLogicArrayUnderscoreSeparators) {
    auto a = Vector<Logic>("01_X__Z_");
    EXPECT_EQ(a.range(), (Range{3, Direction::DOWNTO, 0}));
    EXPECT_EQ(a, Vector<Logic>("01XZ"));

    auto b = Vector<Logic>("01_XZ", Range{0, Direction::TO, 3});
    EXPECT_EQ(b[0], '0'_l);
    EXPECT_EQ(b[3], 'Z'_l);

    EXPECT_THROW(
        (void)Vector<Logic>("01_X", Range{3, Direction::DOWNTO, 0}), std::invalid_argument
    );
    EXPECT_EQ(Vector<Logic>("__").range().length(), 0U);

    LogicArray<4> c("01_XZ");
    EXPECT_EQ(c[3], '0'_l);
    EXPECT_EQ(c[0], 'Z'_l);
    EXPECT_THROW((void)LogicArray<4>("01_X"), std::invalid_argument);
}

TEST(TestLogicArray, ToLogicArrayEmpty) {
    auto a = Vector<Logic>("");
    EXPECT_EQ(a.range().length(), 0U);
}

TEST(TestLogicArray, ToLogicArrayInvalidChar) {
    EXPECT_THROW(Vector<Logic>("0!1"), std::invalid_argument);
}

// -- to_string on arrays ----------------------------------------------------

TEST(TestLogicArray, ToStringLogic) {
    auto a = Vector<Logic>("01XZULWH-");
    EXPECT_EQ(to_string(a), "01XZULWH-");
}

TEST(TestLogicArray, ToStringEmpty) {
    auto a = Vector<Logic>("");
    EXPECT_EQ(to_string(a), "");
}

// -- resolvability query on arrays ------------------------------------------

TEST(TestLogicArray, ResolveEngagedOnResolvable) {
    auto a = Vector<Logic>("01LH");
    EXPECT_TRUE(a.resolve(ResolveMethod::WEAK).has_value());
}

TEST(TestLogicArray, ResolveNulloptOnMetavalue) {
    EXPECT_FALSE(Vector<Logic>("01X0").resolve(ResolveMethod::WEAK).has_value());
    EXPECT_FALSE(Vector<Logic>("Z").resolve(ResolveMethod::WEAK).has_value());
    EXPECT_FALSE(Vector<Logic>("U").resolve(ResolveMethod::WEAK).has_value());
    EXPECT_FALSE(Vector<Logic>("W").resolve(ResolveMethod::WEAK).has_value());
    EXPECT_FALSE(Vector<Logic>("-").resolve(ResolveMethod::WEAK).has_value());
}

TEST(TestLogicArray, ResolveEngagedOnEmpty) {
    auto a = Vector<Logic>("");
    EXPECT_TRUE(a.resolve(ResolveMethod::WEAK).has_value());
}

// -- resolve on arrays ------------------------------------------------------

TEST(TestLogicArray, ResolveZeros) {
    auto a = Vector<Logic>("01XZULWH-");
    auto b = a.resolve(ResolveMethod::ZEROS);
    EXPECT_EQ(to_string(*b), "010000010");
}

TEST(TestLogicArray, ResolveOnes) {
    auto a = Vector<Logic>("01XZULWH-");
    auto b = a.resolve(ResolveMethod::ONES);
    EXPECT_EQ(to_string(*b), "011110111");
}

TEST(TestLogicArray, ResolveWeakAcceptsResolvable) {
    // WEAK passes 0/1/L/H -> 0/1/0/1 and returns nullopt on the rest. The
    // input must contain only resolvable-under-WEAK values for the result to
    // be engaged.
    auto a = Vector<Logic>("01LH");
    auto b = a.resolve(ResolveMethod::WEAK);
    EXPECT_EQ(to_string(*b), "0101");
}

TEST(TestLogicArray, ResolveWeakReturnsNulloptOnMetavalue) {
    // Even a single non-resolvable value makes the whole array's resolve
    // return nullopt (build-then-drop).
    auto a = Vector<Logic>("01X");
    EXPECT_FALSE(a.resolve(ResolveMethod::WEAK).has_value());
}

TEST(TestLogicArray, ResolveError) {
    auto a = Vector<Logic>("01X");
    EXPECT_FALSE(a.resolve(ResolveMethod::ERROR).has_value());
}

TEST(TestLogicArray, ResolveErrorPass) {
    auto a = Vector<Logic>("01");
    auto b = a.resolve(ResolveMethod::ERROR);
    EXPECT_EQ(to_string(*b), "01");
}

TEST(TestLogicArray, ResolveAcrossWords) {
    for (size_t width : {63, 64, 65, 128, 130}) {
        for (size_t pos = 0; pos < width; ++pos) {
            std::string text(width, '0');
            text[pos] = 'H';
            text[width - 1 - pos] = '1';
            std::string expected = text;
            std::ranges::replace(expected, 'H', '1');
            EXPECT_EQ(to_string(*Vector<Logic>(text).resolve()), expected);

            text[pos] = 'X';
            Vector<Logic> const unresolvable(text);
            EXPECT_FALSE(unresolvable.resolve().has_value());
            expected[pos] = '1';
            EXPECT_EQ(to_string(*unresolvable.resolve(ResolveMethod::ONES)), expected);
        }
    }
}

TEST(TestLogicArray, ResolveKeepsBitOrder) {
    for (size_t width = 1; width <= 140; ++width) {
        std::string text;
        for (size_t i = 0; i < width; ++i) {
            text += (i * 5 + i / 4) % 3 == 0 ? '1' : '0';
        }
        EXPECT_EQ(to_string(*Vector<Logic>(text).resolve()), text) << "width " << width;
        std::string weak = text;
        std::ranges::replace(weak, '0', 'L');
        EXPECT_EQ(to_string(*Vector<Logic>(weak).resolve()), text) << "width " << width;
    }
}

TEST(TestLogicArray, FromBitVectorAcrossWords) {
    for (size_t width : {0, 1, 63, 64, 65, 128, 130}) {
        std::string text;
        for (size_t i = 0; i < width; ++i) {
            text += i % 3 == 0 || i % 7 == 0 ? '1' : '0';
        }
        Vector<Bit> const bits(text);
        EXPECT_EQ(to_string(Vector<Logic>(bits)), text);
        Range const range{1, Direction::TO, static_cast<Range::value_type>(width)};
        Vector<Logic> const ranged(bits, range);
        EXPECT_EQ(to_string(ranged), text);
        EXPECT_EQ(ranged.range(), range);
    }
    EXPECT_THROW(
        (Vector<Logic>(Vector<Bit>("101"), Range{3, Direction::DOWNTO, 0})),
        std::invalid_argument
    );
}

TEST(TestLogicArray, ResolveStaticReturnsStaticArray) {
    auto a = "01XZ"_l;  // static LogicArray<Range{3, DOWNTO, 0}>
    auto b = a.resolve(ResolveMethod::ZEROS);
    // The result is an optional BitArray with the same static range.
    static_assert(
        std::is_same_v<decltype(b), std::optional<BitArray<Range{3, Direction::DOWNTO, 0}>>>
    );
    EXPECT_EQ(to_string(*b), "0100");
}

// No-arg resolve() defaults to WEAK -- engages iff every element is 0/1/L/H,
// matching the scalar Logic::resolve() shortcut.
TEST(TestLogicArray, ResolveNoArgDefaultsToWeak) {
    auto resolvable = Vector<Logic>("01LH");
    auto a = resolvable.resolve();
    ASSERT_TRUE(a.has_value());
    EXPECT_EQ(to_string(*a), "0101");

    auto mixed = Vector<Logic>("01X");
    EXPECT_FALSE(mixed.resolve().has_value());
}

// -- Slice resolvability ---------------------------------------------------
//
// Logic- and Bit-valued slices expose resolve(), including const-owner
// slices and sub-slices. The result preserves the slice's range.

TEST(TestLogicArray, DynSliceIsResolvable) {
    // to_logic_array parses MSB-first into a DOWNTO range, so "01X" has
    // a[2]='0', a[1]='1', a[0]='X'.
    auto a = Vector<Logic>("01X");
    auto s_full = a[{2, 0}];
    EXPECT_FALSE(s_full.resolve(ResolveMethod::WEAK).has_value());  // covers the X at a[0]
    auto s_excl_x = a[{2, 1}];
    EXPECT_TRUE(
        s_excl_x.resolve(ResolveMethod::WEAK).has_value()
    );  // covers '0' and '1' only
}

TEST(TestLogicArray, DynSliceResolveReturnsVector) {
    auto a = Vector<Logic>("01XZ");
    auto s = a[{3, 0}];
    auto r = s.resolve(ResolveMethod::ZEROS);
    static_assert(std::is_same_v<decltype(r), std::optional<BitVector>>);
    EXPECT_EQ(to_string(*r), "0100");
}

TEST(TestLogicArray, StaticSliceResolveReturnsStaticArray) {
    auto a = "01XZ"_l;  // LogicArray<Range{3, DOWNTO, 0}>
    auto s = a.slice<Range{2, Direction::DOWNTO, 1}>();
    auto r = s.resolve(ResolveMethod::ZEROS);
    static_assert(
        std::is_same_v<decltype(r), std::optional<BitArray<Range{2, Direction::DOWNTO, 1}>>>
    );
    EXPECT_EQ(to_string(*r), "10");  // X->0, 1->1; slice was {X, 1} in storage order
}

TEST(TestLogicArray, StaticSliceIsResolvable) {
    // Exercises resolve() on StaticArraySlice<LogicArray<R>, R2> -- a regression
    // that drops StaticArraySlice from the RangedSequence-with-LogicType set
    // would only be caught when user code calls slice.resolve(...).has_value() on a
    // sliced LogicArray and fails to compile.
    auto a = "01XZ"_l;  // a[3]='0', a[2]='1', a[1]='X', a[0]='Z'
    auto s_with_x = a.slice<Range{2, Direction::DOWNTO, 1}>();
    EXPECT_FALSE(
        s_with_x.resolve(ResolveMethod::WEAK).has_value()
    );  // contains '1' and 'X'
    auto s_clean = a.slice<Range{3, Direction::DOWNTO, 2}>();
    EXPECT_TRUE(s_clean.resolve(ResolveMethod::WEAK).has_value());  // '0' and '1'
}

TEST(TestLogicArray, ConstOwnerDynSliceResolves) {
    // Exercises resolve() on ArraySlice<const Vector<Logic>> -- a regression
    // where range_value_t<const Vector<Logic>> doesn't reduce to Logic would
    // make the constraint fail to match. The check is structural (the call has
    // to compile and return a bool), not the value -- a const slice over a
    // resolvable Logic array.
    Vector<Logic> const a = Vector<Logic>("01LH");
    auto s = a[{3, 0}];
    static_assert(
        std::same_as<decltype(s), ArraySlice<Vector<Logic> const>>,
        "const Logic owner must produce ArraySlice<const Vector<Logic>>"
    );
    EXPECT_TRUE(s.resolve(ResolveMethod::WEAK).has_value());  // all elements are 0/1/L/H
    auto r = s.resolve(ResolveMethod::WEAK);
    EXPECT_EQ(to_string(*r), "0101");  // L->0, H->1
}

TEST(TestLogicArray, SubSliceResolves) {
    auto a = Vector<Logic>("01XZ");
    auto s = a[{3, 0}];
    auto sub = s[{2, 1}];  // sub-slice via ArraySliceImpl::operator[]
    EXPECT_FALSE(sub.resolve(ResolveMethod::WEAK).has_value());
}

TEST(TestBitArray, ResolveSlicesPreservesRangeAndCopiesBits) {
    auto check = [](auto& owner) {
        constexpr Range range{5, Direction::DOWNTO, 2};
        auto dynamic_slice = owner[range];
        auto static_slice = owner.template slice<range>();
        auto dynamic_result = dynamic_slice.resolve();
        auto static_result = static_slice.resolve();
        static_assert(std::same_as<decltype(dynamic_result), std::optional<BitVector>>);
        static_assert(
            std::same_as<decltype(static_result), std::optional<BitArray<range>>>
        );
        ASSERT_TRUE(dynamic_result.has_value());
        ASSERT_TRUE(static_result.has_value());
        EXPECT_EQ(dynamic_result->range(), range);
        EXPECT_EQ(static_result->range(), range);
        EXPECT_EQ(to_string(*dynamic_result), "1001");
        EXPECT_EQ(to_string(*static_result), "1001");
        (*dynamic_result)[5] = Bit::_0;
        (*static_result)[5] = Bit::_0;
        EXPECT_EQ(static_cast<Bit>(owner[5]), Bit::_1);
    };

    BitArray<8> array("10100101");
    BitVector vector("10100101");
    check(array);
    check(std::as_const(array));
    check(vector);
    check(std::as_const(vector));
}

TEST(TestLogicArray, ResolveEmptyAndAscendingSlices) {
    constexpr Range empty_range{-2, Direction::DOWNTO, -1};
    LogicArray<empty_range> empty{};
    EXPECT_TRUE(empty.resolve().has_value());
    EXPECT_TRUE(empty[empty_range].resolve().has_value());
    auto empty_result = empty.slice<empty_range>().resolve();
    ASSERT_TRUE(empty_result.has_value());
    EXPECT_EQ(empty_result->range(), empty_range);

    constexpr Range range{-2, Direction::TO, 1};
    LogicArray<range> array("0LH1");
    auto dynamic_result = array[range].resolve();
    auto static_result = array.slice<range>().resolve();
    ASSERT_TRUE(dynamic_result.has_value());
    ASSERT_TRUE(static_result.has_value());
    EXPECT_EQ(dynamic_result->range(), range);
    EXPECT_EQ(static_result->range(), range);
    EXPECT_EQ(to_string(*dynamic_result), "0011");
    EXPECT_EQ(to_string(*static_result), "0011");
    EXPECT_FALSE(array[range].resolve(ResolveMethod::ERROR).has_value());
    EXPECT_FALSE(array.slice<range>().resolve(ResolveMethod::ERROR).has_value());
}

TEST(TestResolve, StaticNumericTypesPreserveBitsAndRange) {
    auto check = []<typename T>(T const& value, std::string_view bits) {
        using Result = std::optional<BitArray<T::static_range>>;
        static_assert(std::same_as<decltype(value.resolve()), Result>);
        ASSERT_TRUE(value.resolve().has_value());
        for (auto method :
             {ResolveMethod::ERROR,
              ResolveMethod::WEAK,
              ResolveMethod::ZEROS,
              ResolveMethod::ONES,
              ResolveMethod::RANDOM,
              static_cast<ResolveMethod>(99)})
        {
            auto result = value.resolve(method);
            ASSERT_TRUE(result.has_value());
            EXPECT_EQ(result->range(), value.range());
            if constexpr (T::static_range.length() != 0) {
                EXPECT_EQ(to_string(*result), bits);
                (*result)[result->range().left] = Bit::_0;
                EXPECT_EQ(to_string(value), bits);
            } else {
                EXPECT_TRUE(bits.empty());
            }
        }
    };

    constexpr Range range{4, Direction::DOWNTO, -3};
    check(Unsigned<range>(165), "10100101");
    check(Signed<range>(-91), "10100101");
    check(Ufixed<range>(20.625), "10100101");
    check(Sfixed<range>(-11.375), "10100101");

    constexpr Range ascending{-3, Direction::TO, 4};
    check(BitArray<ascending>("10100101").as<Unsigned<ascending>>(), "10100101");
    check(BitArray<ascending>("10100101").as<Signed<ascending>>(), "10100101");
    check(BitArray<ascending>("10100101").as<Ufixed<ascending>>(), "10100101");
    check(BitArray<ascending>("10100101").as<Sfixed<ascending>>(), "10100101");

    constexpr Range empty{-2, Direction::DOWNTO, -1};
    check(Unsigned<empty>{}, "");
    check(Signed<empty>{}, "");
    check(Ufixed<empty>{}, "");
    check(Sfixed<empty>{}, "");
    static_assert(Unsigned<4>(5).resolve().has_value());
}

TEST(TestResolve, DynamicNumericTypesPreserveBitsAndRange) {
    auto check = [](auto const& value, std::string_view bits) {
        static_assert(std::same_as<decltype(value.resolve()), std::optional<BitVector>>);
        ASSERT_TRUE(value.resolve().has_value());
        for (auto method :
             {ResolveMethod::ERROR,
              ResolveMethod::WEAK,
              ResolveMethod::ZEROS,
              ResolveMethod::ONES,
              ResolveMethod::RANDOM,
              static_cast<ResolveMethod>(99)})
        {
            auto result = value.resolve(method);
            ASSERT_TRUE(result.has_value());
            EXPECT_EQ(result->range(), value.range());
            EXPECT_EQ(to_string(*result), bits);
            if (result->size() != 0) {
                (*result)[result->range().left] = Bit::_0;
                EXPECT_EQ(to_string(value), bits);
            }
        }
    };

    for (size_t width : {0U, 1U, 8U, 65U, 129U}) {
        std::string bits(width, '0');
        if (width != 0) {
            bits.front() = '1';
            bits.back() = '1';
        }
        auto const end = static_cast<Range::value_type>(width) - 4;
        for (auto range :
             {
                 Range{end, Direction::DOWNTO, -3 },
                 Range{-3,  Direction::TO,     end}
        })
        {
            check(BitVector(bits, range).as<DynUnsigned>(), bits);
            check(BitVector(bits, range).as<DynSigned>(), bits);
            check(BitVector(bits, range).as<DynUfixed>(), bits);
            check(BitVector(bits, range).as<DynSfixed>(), bits);
        }
    }
}

TEST(TestLogicArray, ReductionsOnWeakValues) {
    LogicVector a({'0'_l, '1'_l, 'L'_l, 'H'_l});
    EXPECT_EQ(a.and_reduce(), '0'_l);
    EXPECT_EQ(a.or_reduce(), '1'_l);
    EXPECT_EQ(a.xor_reduce(), '0'_l);
}

// -- index_of / rindex_of on Logic/Bit arrays --------------------------------

TEST(TestLogicArray, IndexOfOnLogicVector) {
    auto a = "10X10"_l;  // DOWNTO {4..0}: a[4]=1, a[3]=0, a[2]=X, a[1]=1, a[0]=0
    auto first_one = a.index_of('1'_l);
    auto last_one = a.rindex_of('1'_l);
    ASSERT_TRUE(first_one.has_value() && last_one.has_value());
    EXPECT_EQ(*first_one, 4);  // first '1' in iteration -> highest HDL coord
    EXPECT_EQ(*last_one, 1);
    EXPECT_FALSE(a.index_of('U'_l).has_value());
}

TEST(TestBitArray, IndexOfOnStaticBitArray) {
    BitArray<4> a({'1'_b, '0'_b, '1'_b, '0'_b});
    EXPECT_EQ(*a.index_of('1'_b), 3);   // DOWNTO {3..0}, first '1' is a[3]
    EXPECT_EQ(*a.rindex_of('1'_b), 1);  // last '1' is a[1]
}

TEST(TestBitArray, IndexOfOnPackedSequences) {
    auto check = [](auto value) {
        std::fill(value.begin(), value.end(), Bit::_1);
        EXPECT_FALSE(value.index_of(Bit::_0).has_value());
        EXPECT_FALSE(value.rindex_of(Bit::_0).has_value());
        *value.begin() = Bit::_0;
        *value.rbegin() = Bit::_0;
        EXPECT_EQ(value.index_of(Bit::_0), value.range().left);
        EXPECT_EQ(value.rindex_of(Bit::_0), value.range().right);
        EXPECT_EQ(value.index_of(Bit::_1), value.range()[1]);
        EXPECT_EQ(value.rindex_of(Bit::_1), value.range()[127]);
    };
    constexpr Range ascending{-64, Direction::TO, 64};
    check(BitArray<ascending>{});
    check(BitVector(ascending));
    check(Unsigned<129>{});
    check(Signed<129>{});
    check(Ufixed<128, 0>{});
    check(Sfixed<128, 0>{});
    check(DynUnsigned(ascending));
    check(DynSigned(ascending));
    check(DynUfixed(ascending));
    check(DynSfixed(ascending));
    EXPECT_FALSE(BitArray<0>{}.index_of(Bit::_0).has_value());
    EXPECT_FALSE(BitVector(size_t{0}).rindex_of(Bit::_1).has_value());
}

// -- Reductions: and_reduce / or_reduce / xor_reduce -----------------------

TEST(TestLogicArray, AndReduceAllOnes) {
    auto a = "1111"_l;
    EXPECT_EQ(a.and_reduce(), '1'_l);
}

TEST(TestLogicArray, AndReduceWithZero) {
    auto a = "1101"_l;
    EXPECT_EQ(a.and_reduce(), '0'_l);
}

TEST(TestLogicArray, AndReduceWithX) {
    auto a = "11X1"_l;
    EXPECT_EQ(a.and_reduce(), 'X'_l);
}

TEST(TestLogicArray, AndReduceEmpty) {
    Vector<Logic> a({});
    EXPECT_EQ(a.and_reduce(), '1'_l);  // identity for AND
}

TEST(TestLogicArray, OrReduceAllZeros) {
    auto a = "0000"_l;
    EXPECT_EQ(a.or_reduce(), '0'_l);
}

TEST(TestLogicArray, OrReduceWithOne) {
    auto a = "0010"_l;
    EXPECT_EQ(a.or_reduce(), '1'_l);
}

TEST(TestLogicArray, OrReduceWithX) {
    auto a = "00X0"_l;
    EXPECT_EQ(a.or_reduce(), 'X'_l);
}

TEST(TestLogicArray, OrReduceEmpty) {
    Vector<Logic> a({});
    EXPECT_EQ(a.or_reduce(), '0'_l);  // identity for OR
}

TEST(TestLogicArray, XorReduceEvenOnes) {
    auto a = "1100"_l;
    EXPECT_EQ(a.xor_reduce(), '0'_l);
}

TEST(TestLogicArray, XorReduceOddOnes) {
    auto a = "1110"_l;
    EXPECT_EQ(a.xor_reduce(), '1'_l);
}

TEST(TestLogicArray, XorReduceWithX) {
    auto a = "1X1"_l;
    EXPECT_EQ(a.xor_reduce(), 'X'_l);
}

TEST(TestLogicArray, XorReduceEmpty) {
    Vector<Logic> a({});
    EXPECT_EQ(a.xor_reduce(), '0'_l);  // identity for XOR
}

TEST(TestBitArray, ReductionsReturnBit) {
    auto a = "1010"_b;
    static_assert(std::is_same_v<decltype(a.and_reduce()), Bit>);
    static_assert(std::is_same_v<decltype(a.or_reduce()), Bit>);
    static_assert(std::is_same_v<decltype(a.xor_reduce()), Bit>);
    EXPECT_EQ(a.and_reduce(), '0'_b);
    EXPECT_EQ(a.or_reduce(), '1'_b);
    EXPECT_EQ(a.xor_reduce(), '0'_b);
}

TEST(TestLogicArray, ReductionsOnVector) {
    Vector<Logic> a({'1'_l, '0'_l, '1'_l});
    EXPECT_EQ(a.and_reduce(), '0'_l);
    EXPECT_EQ(a.or_reduce(), '1'_l);
    EXPECT_EQ(a.xor_reduce(), '0'_l);
}

TEST(TestLogicArray, ReductionsOnSlice) {
    auto a = "1110"_l;
    auto s = a[{3, 1}];  // "111"
    EXPECT_EQ(s.and_reduce(), '1'_l);
    EXPECT_EQ(s.or_reduce(), '1'_l);
    EXPECT_EQ(s.xor_reduce(), '1'_l);
}

TEST(TestBitArray, ReductionsOnPackedSequences) {
    auto check = [](auto value) {
        std::fill(value.begin(), value.end(), Bit::_1);
        EXPECT_EQ(value.and_reduce(), Bit::_1);
        EXPECT_EQ(value.or_reduce(), Bit::_1);
        EXPECT_EQ(value.xor_reduce(), Bit::_1);
        *value.begin() = Bit::_0;
        EXPECT_EQ(value.and_reduce(), Bit::_0);
        EXPECT_EQ(value.or_reduce(), Bit::_1);
        EXPECT_EQ(value.xor_reduce(), Bit::_0);
        value.inplace_not();
        EXPECT_EQ(value.and_reduce(), Bit::_0);
        EXPECT_EQ(value.or_reduce(), Bit::_1);
        EXPECT_EQ(value.xor_reduce(), Bit::_1);
    };
    check(BitArray<129>{});
    check(BitVector(129));
    check(Unsigned<129>{});
    check(Signed<129>{});
    check(Ufixed<128, 0>{});
    check(Sfixed<128, 0>{});
    check(DynUnsigned(0, 129));
    check(DynSigned(0, 129));
    check(DynUfixed(Range{128, Direction::DOWNTO, 0}));
    check(DynSfixed(Range{128, Direction::DOWNTO, 0}));
}

TEST(TestBitArray, ReductionsOnConstSlices) {
    constexpr auto a = "01110"_b;
    constexpr Range middle{3, Direction::DOWNTO, 1};
    static_assert(a.slice<middle>().and_reduce() == Bit::_1);
    static_assert(a.slice<middle>().or_reduce() == Bit::_1);
    static_assert(a.slice<middle>().xor_reduce() == Bit::_1);
    EXPECT_EQ(a[middle].and_reduce(), Bit::_1);
    EXPECT_EQ(a[middle].or_reduce(), Bit::_1);
    EXPECT_EQ(a[middle].xor_reduce(), Bit::_1);
}

// -- Compound bitwise assignment -------------------------------------------

TEST(TestLogicArray, CompoundAndArrayArrayDynLogic) {
    Vector<Logic> a({'1'_l, '0'_l, 'X'_l, '1'_l});
    Vector<Logic> b({'1'_l, '1'_l, '1'_l, '0'_l});
    a &= b;
    EXPECT_EQ(to_string(a), "10X0");
}

TEST(TestLogicArray, CompoundOrArrayArrayDynLogic) {
    Vector<Logic> a({'1'_l, '0'_l, 'X'_l, '0'_l});
    Vector<Logic> b({'0'_l, '0'_l, '1'_l, '0'_l});
    a |= b;
    // X | 1 = 1 per Logic truth table.
    EXPECT_EQ(to_string(a), "1010");
}

TEST(TestLogicArray, CompoundXorArrayArrayDynLogic) {
    Vector<Logic> a({'1'_l, '0'_l, '1'_l, '0'_l});
    Vector<Logic> b({'1'_l, '1'_l, '0'_l, '0'_l});
    a ^= b;
    EXPECT_EQ(to_string(a), "0110");
}

TEST(TestLogicArray, CompoundLengthMismatchThrows) {
    Vector<Logic> a({'0'_l, '1'_l});
    Vector<Logic> b({'0'_l, '1'_l, 'X'_l});
    EXPECT_THROW(a &= b, std::invalid_argument);
}

TEST(TestLogicArray, CompoundAndScalarRHS) {
    Vector<Logic> a({'1'_l, '0'_l, 'X'_l, '1'_l});
    a &= '0'_l;
    EXPECT_EQ(to_string(a), "0000");
}

TEST(TestLogicArray, CompoundOrScalarRHS) {
    Vector<Logic> a({'0'_l, '1'_l, 'X'_l, '0'_l});
    a |= '1'_l;
    EXPECT_EQ(to_string(a), "1111");
}

TEST(TestLogicArray, CompoundXorScalarRHS) {
    Vector<Logic> a({'0'_l, '1'_l, 'X'_l, '0'_l});
    a ^= '1'_l;
    EXPECT_EQ(to_string(a), "10X1");
}

TEST(TestLogicArray, CompoundLogicArrayWithBitArray) {
    // The generic operators combine Bit and Logic elements as Logic.
    Vector<Logic> a({'1'_l, '0'_l, 'X'_l});
    Vector<Bit> b({'1'_b, '1'_b, '1'_b});
    a &= b;
    EXPECT_EQ(to_string(a), "10X");
}

TEST(TestBitArray, CompoundBitArrayWithBitArray) {
    Vector<Bit> a({'1'_b, '0'_b, '1'_b, '1'_b});
    Vector<Bit> b({'1'_b, '1'_b, '0'_b, '1'_b});
    a &= b;
    EXPECT_EQ(to_string(a), "1001");
}

TEST(TestLogicArray, CompoundOnSlice) {
    Vector<Logic> a({'1'_l, '1'_l, '1'_l, '1'_l});
    a[{2, 1}] &= '0'_l;
    EXPECT_EQ(to_string(a), "1001");
}

TEST(TestLogicArray, CompoundOnStaticArray) {
    LogicArray<4> a({'1'_l, '0'_l, '1'_l, '1'_l});
    a |= '0'_l;
    EXPECT_EQ(to_string(a), "1011");
}

TEST(TestLogicArray, CompoundStaticArrayWithStaticArray) {
    // Both sides have static ranges -- length check is a static_assert; a
    // mismatch would fail compile rather than throw.
    LogicArray<4> a({'1'_l, '0'_l, '1'_l, '1'_l});
    LogicArray<4> b({'1'_l, '1'_l, '0'_l, '1'_l});
    a &= b;
    EXPECT_EQ(to_string(a), "1001");
}

TEST(TestLogicArray, CompoundEmptyArrays) {
    Vector<Logic> a({});
    Vector<Logic> b({});
    a &= b;  // no-op
    EXPECT_EQ(a.range().length(), 0U);
}

TEST(TestLogicArray, CompoundReturnsReference) {
    // Confirm the compound op returns its LHS so chained writes / use as an
    // expression work.
    Vector<Logic> a({'1'_l, '1'_l});
    auto& ref = (a &= '0'_l);
    EXPECT_EQ(&ref, &a);
    EXPECT_EQ(to_string(a), "00");
}

template <typename LHS, typename RHS>
concept CompoundAssignable = requires(LHS lhs, RHS rhs) {
    lhs &= rhs;
    lhs |= rhs;
    lhs ^= rhs;
};

template <typename LHS, typename RHS>
concept NotCompoundAssignable = !requires(LHS lhs, RHS rhs) { lhs &= rhs; }
                             && !requires(LHS lhs, RHS rhs) { lhs |= rhs; }
                             && !requires(LHS lhs, RHS rhs) { lhs ^= rhs; };

static_assert(CompoundAssignable<BitArray<4>&, BitArray<4>>);
static_assert(CompoundAssignable<BitArray<4>&, Bit>);
static_assert(CompoundAssignable<ArraySlice<BitArray<4>> const&, BitArray<4>>);
static_assert(CompoundAssignable<LogicArray<4>&, LogicArray<4>>);
static_assert(NotCompoundAssignable<BitArray<4> const&, BitArray<4>>);
static_assert(NotCompoundAssignable<BitArray<4> const&, Bit>);
static_assert(NotCompoundAssignable<BitVector const&, BitVector>);
static_assert(NotCompoundAssignable<Unsigned<4> const&, Unsigned<4>>);
static_assert(NotCompoundAssignable<DynSigned const&, DynSigned>);
static_assert(NotCompoundAssignable<ArraySlice<BitArray<4> const>, BitArray<4>>);
static_assert(NotCompoundAssignable<LogicArray<4> const&, LogicArray<4>>);

TEST(TestLogicArray, InplaceNotDynLogic) {
    Vector<Logic> a({'0'_l, '1'_l, 'X'_l, 'Z'_l});
    a.inplace_not();
    EXPECT_EQ(to_string(a), "10XX");  // ~Z = X
}

TEST(TestBitArray, InplaceNotDynBit) {
    Vector<Bit> a({'0'_b, '1'_b, '0'_b, '1'_b});
    a.inplace_not();
    EXPECT_EQ(to_string(a), "1010");
}

TEST(TestLogicArray, InplaceNotStaticArray) {
    LogicArray<3> a({'0'_l, '1'_l, 'X'_l});
    a.inplace_not();
    EXPECT_EQ(to_string(a), "10X");
}

TEST(TestLogicArray, InplaceNotOnSlice) {
    Vector<Logic> a({'0'_l, '0'_l, '0'_l, '0'_l});
    a[{2, 1}].inplace_not();
    EXPECT_EQ(to_string(a), "0110");
}

TEST(TestLogicArray, InplaceNotEmpty) {
    Vector<Logic> a({});
    a.inplace_not();
    EXPECT_EQ(a.range().length(), 0U);
}

TEST(TestLogicArray, InplaceNotReturnsReference) {
    Vector<Logic> a({'1'_l});
    auto& ref = a.inplace_not();
    EXPECT_EQ(&ref, &a);
}

TEST(TestBitArray, InplaceNotOnSliceViews) {
    auto a = "10001"_b;
    constexpr Range middle{3, Direction::DOWNTO, 1};
    auto const view = a[middle];
    EXPECT_EQ(&view.inplace_not(), &view);
    EXPECT_EQ(to_string(a), "11111");
    a.slice<middle>().inplace_not();
    EXPECT_EQ(to_string(a), "10001");
    static_assert(std::is_same_v<decltype(std::move(a).inplace_not()), decltype(a)&&>);
    static_assert(
        std::is_same_v<decltype(std::move(view).inplace_not()), decltype(view)&&>
    );
}

// -- Concatenation ---------------------------------------------------------

TEST(TestLogicArray, ConcatTwoArrays) {
    auto a = "0011"_l;  // {3 DOWNTO 0}: bits 0,0,1,1
    auto b = "1100"_l;  // {3 DOWNTO 0}: bits 1,1,0,0
    auto c = concat(a, b);
    // a first → high 4 bits; b second → low 4 bits. Iteration order MSB-first.
    EXPECT_EQ(to_string(c), "00111100");
    static_assert(
        std::is_same_v<decltype(c), detail::Array<Logic, Range{7, Direction::DOWNTO, 0}>>
    );
}

TEST(TestLogicArray, ConcatScalarLeftArrayRight) {
    auto c = concat('1'_l, "00"_l);
    EXPECT_EQ(to_string(c), "100");
    EXPECT_EQ(c.range(), (Range{2, Direction::DOWNTO, 0}));
}

TEST(TestLogicArray, ConcatArrayLeftScalarRight) {
    auto c = concat("11"_l, '0'_l);
    EXPECT_EQ(to_string(c), "110");
}

TEST(TestLogicArray, ConcatThreeArgs) {
    auto c = concat('1'_l, "010"_l, '0'_l);
    EXPECT_EQ(to_string(c), "10100");
}

TEST(TestLogicArray, ConcatMixedBitLogicReturnsLogic) {
    auto a = "01"_b;
    auto b = "X1"_l;
    auto c = concat(a, b);
    // Bit and Logic operands combine as Logic.
    static_assert(std::same_as<std::ranges::range_value_t<decltype(c)>, Logic>);
    EXPECT_EQ(to_string(c), "01X1");
}

TEST(TestLogicArray, ConcatAllStaticReturnsStatic) {
    LogicArray<3> a({'1'_l, '0'_l, '1'_l});
    LogicArray<2> b({'0'_l, '1'_l});
    auto c = concat(a, b);
    static_assert(
        std::is_same_v<decltype(c), detail::Array<Logic, Range{4, Direction::DOWNTO, 0}>>
    );
    EXPECT_EQ(to_string(c), "10101");
}

TEST(TestLogicArray, ConcatDynamicReturnsDynamic) {
    Vector<Logic> a({'1'_l, '0'_l, '1'_l});
    LogicArray<2> b({'0'_l, '1'_l});
    auto c = concat(a, b);
    static_assert(std::is_same_v<decltype(c), Vector<Logic>>);
    EXPECT_EQ(to_string(c), "10101");
    EXPECT_EQ(c.range(), (Range{4, Direction::DOWNTO, 0}));
}

TEST(TestLogicArray, ConcatSingleScalar) {
    auto c = concat('1'_l);
    static_assert(
        std::is_same_v<decltype(c), detail::Array<Logic, Range{0, Direction::DOWNTO, 0}>>
    );
    EXPECT_EQ(to_string(c), "1");
}

TEST(TestLogicArray, ConcatSingleArrayNormalizesToDownto) {
    // Single-arg concat with a TO array effectively re-normalizes to DOWNTO.
    // a is TO {0..2}: a[0]='1', a[1]='0', a[2]='X'.
    Array<Logic, Range{0, Direction::TO, 2}> a({'1'_l, '0'_l, 'X'_l});
    auto c = concat(a);
    // Iteration order through a is begin to end = '1', '0', 'X'.
    // Result is {2 DOWNTO 0}: c[2]='1' (first written), c[0]='X' (last).
    EXPECT_EQ(c.range(), (Range{2, Direction::DOWNTO, 0}));
    EXPECT_EQ(to_string(c), "10X");
}

TEST(TestLogicArray, ConcatEmptyArrays) {
    Vector<Logic> a({});
    Vector<Logic> b({});
    auto c = concat(a, b);
    EXPECT_EQ(c.range().length(), 0U);
}

TEST(TestLogicArray, ConcatEmptyAndNonEmpty) {
    Vector<Logic> empty({});
    auto c = concat(empty, "1"_l);
    EXPECT_EQ(to_string(c), "1");
}

TEST(TestLogicArray, ConcatOnSlice) {
    auto a = "1100"_l;
    auto s = a[{3, 2}];  // "11"
    auto c = concat(s, '0'_l);
    EXPECT_EQ(to_string(c), "110");
}

TEST(TestBitArray, ConcatBitArrays) {
    auto a = "10"_b;
    auto b = "01"_b;
    auto c = concat(a, b);
    static_assert(std::same_as<std::ranges::range_value_t<decltype(c)>, Bit>);
    EXPECT_EQ(to_string(c), "1001");
}

// -- DOWNTO defaults for length-only construction --------------------------

TEST(TestLogicArray, VectorLengthCtorDefaultsToDowntoLogic) {
    Vector<Logic> a(5);
    EXPECT_EQ(a.range(), (Range{4, Direction::DOWNTO, 0}));
}

TEST(TestBitArray, VectorLengthCtorDefaultsToDowntoBit) {
    Vector<Bit> a(5);
    EXPECT_EQ(a.range(), (Range{4, Direction::DOWNTO, 0}));
}

TEST(TestBitArray, BitVectorUsesPackedDynUIntStorage) {
    BitVector a("10100101");
    static_assert(std::same_as<decltype(detail::storage(a)), detail::DynUInt&>);
    EXPECT_EQ(detail::storage(a).size(), a.size());
    EXPECT_EQ(detail::storage(a).to_binary_string(), "10100101");
}

TEST(TestBitArray, BitVectorPackedValueWithRange) {
    Range const range{-4, Direction::TO, 3};
    BitVector unsigned_bits(detail::DynUInt(0xA5, 8), range);
    BitVector signed_bits(detail::DynSInt(-91, 8), range);
    EXPECT_EQ(unsigned_bits.range(), range);
    EXPECT_EQ(to_string(unsigned_bits), "10100101");
    EXPECT_EQ(signed_bits, unsigned_bits);
    EXPECT_EQ(unsigned_bits[-4], '1'_b);
    EXPECT_EQ(unsigned_bits[3], '1'_b);
    EXPECT_THROW(BitVector(detail::DynUInt(0xA5, 9), range), std::invalid_argument);
    EXPECT_THROW(BitVector(detail::DynSInt(-91, 9), range), std::invalid_argument);
}

TEST(TestBitArray, WideBitVectorPackedStorageAndMutation) {
    BitVector a(129);
    a[128] = '1'_b;
    a[64] = '1'_b;
    a[0] = '1'_b;

    EXPECT_EQ(detail::storage(a).popcount(), 3U);
    EXPECT_EQ(a[128], '1'_b);
    EXPECT_EQ(a[64], '1'_b);
    EXPECT_EQ(a[0], '1'_b);
}

TEST(TestLogicArray, VectorInitListDefaultsToDowntoLogic) {
    Vector<Logic> a({'0'_l, '1'_l, 'X'_l});
    EXPECT_EQ(a.range(), (Range{2, Direction::DOWNTO, 0}));
    EXPECT_EQ(a[2], '0'_l);  // HDL coord 2 == first element (high bit)
    EXPECT_EQ(a[0], 'X'_l);  // HDL coord 0 == last element (low bit)
}

TEST(TestLogicArray, VectorSizedRangeDefaultsToDowntoLogic) {
    std::vector<Logic> v{'0'_l, '1'_l, 'X'_l};
    Vector<Logic> a(v);
    EXPECT_EQ(a.range(), (Range{2, Direction::DOWNTO, 0}));
}

TEST(TestLogicArray, VectorEmptyInitListDowntoLogic) {
    Vector<Logic> a({});
    EXPECT_EQ(a.range().length(), 0U);
}

TEST(TestLogicArray, LogicArrayAliasLengthDefaultsToDownto) {
    // LogicArray<N>/BitArray<N> aliases use DOWNTO for length-only forms.
    static_assert(
        std::is_same_v<LogicArray<4>, detail::Array<Logic, Range{3, Direction::DOWNTO, 0}>>
    );
    static_assert(
        std::is_same_v<BitArray<8>, detail::Array<Bit, Range{7, Direction::DOWNTO, 0}>>
    );
    LogicArray<4> a{};
    EXPECT_EQ(a.range(), (Range{3, Direction::DOWNTO, 0}));
}

TEST(TestLogicArray, LogicArrayAliasExplicitRangePreserved) {
    // Explicit Range NTTP is passed through unchanged.
    static_assert(std::is_same_v<
                  LogicArray<Range{0, Direction::TO, 7}>,
                  detail::Array<Logic, Range{0, Direction::TO, 7}>>);
}

TEST(TestLogicArray, LogicArrayAliasTwoArgFormDirection) {
    // 2-arg form auto-detects direction, with one tweak: L == R picks DOWNTO
    // (rather than TO as the generic auto-direction would) to match the 1-arg
    // length-only convention.
    static_assert(std::is_same_v<
                  LogicArray<7, 0>,
                  detail::Array<Logic, Range{7, Direction::DOWNTO, 0}>>);
    static_assert(std::is_same_v<
                  LogicArray<3, 3>,
                  detail::Array<Logic, Range{3, Direction::DOWNTO, 3}>>);
    // L < R keeps the generic TO auto-direction.
    static_assert(
        std::is_same_v<LogicArray<0, 7>, detail::Array<Logic, Range{0, Direction::TO, 7}>>
    );
    static_assert(
        std::is_same_v<BitArray<15, 0>, detail::Array<Bit, Range{15, Direction::DOWNTO, 0}>>
    );
}

TEST(TestLogicArray, LogicArrayAliasThreeArgFormRespectsDirection) {
    // 3-arg (L, D, H) form lets the user override the default DOWNTO.
    static_assert(std::is_same_v<
                  LogicArray<0, Direction::TO, 7>,
                  detail::Array<Logic, Range{0, Direction::TO, 7}>>);
    static_assert(std::is_same_v<
                  BitArray<7, Direction::DOWNTO, 0>,
                  detail::Array<Bit, Range{7, Direction::DOWNTO, 0}>>);
}

TEST(TestLogicArray, GenericArraySugarStillTo) {
    // `Array<Logic, N>` (generic sugar, not LogicArray) keeps generic TO
    // defaults -- users wanting HDL conventions should prefer LogicArray.
    Array<Logic, 4> a{};
    EXPECT_EQ(a.range(), (Range{0, Direction::TO, 3}));
}

// -- String-literal UDL ----------------------------------------------------

TEST(TestLogicArray, UdlLogic) {
    auto a = "01XZ"_l;
    static_assert(std::is_same_v<decltype(a), LogicArray<Range{3, Direction::DOWNTO, 0}>>);
    EXPECT_EQ(a.range(), (Range{3, Direction::DOWNTO, 0}));
    EXPECT_EQ(a[3], '0'_l);
    EXPECT_EQ(a[2], '1'_l);
    EXPECT_EQ(a[1], 'X'_l);
    EXPECT_EQ(a[0], 'Z'_l);
}

TEST(TestLogicArray, UdlLogicUnderscore) {
    // Underscores in the literal are stripped as digit separators (HDL
    // convention); the resulting array has the length of the non-underscore
    // characters only.
    auto a = "01_XZ"_l;
    static_assert(std::is_same_v<decltype(a), LogicArray<Range{3, Direction::DOWNTO, 0}>>);
    EXPECT_EQ(a[3], '0'_l);
    EXPECT_EQ(a[2], '1'_l);
    EXPECT_EQ(a[1], 'X'_l);
    EXPECT_EQ(a[0], 'Z'_l);
}

TEST(TestLogicArray, UdlLogicEmpty) {
    // Empty UDL yields a zero-length static LogicArray. The Range{-1, DOWNTO, 0}
    // construction inside the UDL is a degenerate range (length 0); verify it
    // type-checks and produces an iterable empty array.
    auto a = ""_l;
    static_assert(std::is_same_v<decltype(a), LogicArray<Range{-1, Direction::DOWNTO, 0}>>);
    EXPECT_EQ(a.range().length(), 0U);
    EXPECT_EQ(a.begin(), a.end());
}

TEST(TestBitArray, ReverseIterators) {
    auto a = "0111001"_b;

    auto rit = a.rbegin();
    ASSERT_NE(rit, a.rend());
    EXPECT_EQ(*rit++, '1'_b);
    EXPECT_EQ(*rit++, '0'_b);
    EXPECT_EQ(*rit++, '0'_b);
    EXPECT_EQ(*rit++, '1'_b);
    EXPECT_EQ(*rit++, '1'_b);
    EXPECT_EQ(*rit++, '1'_b);
    EXPECT_EQ(*rit++, '0'_b);
    EXPECT_EQ(rit, a.rend());

    auto const& ca = a;
    auto crit = ca.rbegin();
    ASSERT_NE(crit, ca.rend());
    EXPECT_EQ(*crit++, '1'_b);
    EXPECT_EQ(*crit++, '0'_b);
    EXPECT_EQ(*crit++, '0'_b);
    EXPECT_EQ(*crit++, '1'_b);
    EXPECT_EQ(*crit++, '1'_b);
    EXPECT_EQ(*crit++, '1'_b);
    EXPECT_EQ(*crit++, '0'_b);
    EXPECT_EQ(crit, ca.rend());
}

TEST(TestLogicArray, UdlLogicAllUnderscores) {
    // All-underscore literal strips to a zero-length array just like the empty
    // literal.
    auto a = "____"_l;
    static_assert(std::is_same_v<decltype(a), LogicArray<Range{-1, Direction::DOWNTO, 0}>>);
    EXPECT_EQ(a.range().length(), 0U);
}

TEST(TestLogicArray, FormatterStatic) {
    // Per-type std::formatter spec for Array<Logic, R> in logic_array.hpp
    // must wins over the generic Array formatter. Verifies the spec produces
    // the "LogicArray[range]{"..."}" form.
    auto a = "01XZ"_l;  // LogicArray<Range{3, DOWNTO, 0}>
    EXPECT_EQ(std::format("{}", a), "LogicArray[3 downto 0]{\"01XZ\"}");
}

TEST(TestBitArray, FormatterStatic) {
    auto a = "0101"_b;  // BitArray<Range{3, DOWNTO, 0}>
    EXPECT_EQ(std::format("{}", a), "BitArray[3 downto 0]{\"0101\"}");
}

TEST(TestLogicArray, UdlBitwiseOps) {
    auto a = "0101"_l & "1100"_l;
    static_assert(std::is_same_v<decltype(a), LogicArray<Range{3, Direction::DOWNTO, 0}>>);
    EXPECT_EQ(a[3], '0'_l);
    EXPECT_EQ(a[0], '0'_l);

    auto b = "0101"_l ^ "1100"_l;
    static_assert(std::is_same_v<decltype(b), LogicArray<Range{3, Direction::DOWNTO, 0}>>);
    EXPECT_EQ(b[3], '1'_l);
    EXPECT_EQ(b[0], '1'_l);

    auto c = "0101"_l | "1100"_l;
    static_assert(std::is_same_v<decltype(c), LogicArray<Range{3, Direction::DOWNTO, 0}>>);
    EXPECT_EQ(c[3], '1'_l);

    auto d = ~"0101"_l;
    static_assert(std::is_same_v<decltype(d), LogicArray<Range{3, Direction::DOWNTO, 0}>>);
    EXPECT_EQ(d[3], '1'_l);
}

TEST(TestLogicArray, BitwiseOpsMixedYieldsDynamic) {
    // One static operand and one dynamic operand -> Vector result.
    auto lhs = "0101"_l;  // static LogicArray<4>
    LogicVector rhs({'1'_l, '1'_l, '0'_l, '0'_l});
    auto a = lhs & rhs;
    static_assert(std::is_same_v<decltype(a), LogicVector>);
    EXPECT_EQ(a.range(), (Range{3, Direction::DOWNTO, 0}));
    EXPECT_EQ(a[3], '0'_l);
    EXPECT_EQ(a[0], '0'_l);

    auto b = ~rhs;
    static_assert(std::is_same_v<decltype(b), LogicVector>);
    EXPECT_EQ(b[3], '0'_l);
    EXPECT_EQ(b[0], '1'_l);
}

// -- BitArray alias --------------------------------------------------------

static_assert(std::is_same_v<
              BitArray<Range{3, Direction::DOWNTO, 0}>,
              Array<Bit, Range{3, Direction::DOWNTO, 0}>>);
static_assert(std::is_same_v<BitVector, Vector<Bit>>);

// -- Bit-only bitwise operations -------------------------------------------

TEST(TestBitArray, AndBit) {
    BitVector a({'1'_b, '0'_b, '1'_b, '0'_b});
    BitVector b({'1'_b, '1'_b, '0'_b, '0'_b});
    auto c = a & b;
    static_assert(std::is_same_v<decltype(c), BitVector>);
    EXPECT_EQ(c.range(), Range(3, Direction::DOWNTO, 0));
    EXPECT_EQ(c[3], '1'_b);
    EXPECT_EQ(c[2], '0'_b);
    EXPECT_EQ(c[1], '0'_b);
    EXPECT_EQ(c[0], '0'_b);
}

TEST(TestBitArray, OrBit) {
    BitVector a({'1'_b, '0'_b, '0'_b, '0'_b});
    BitVector b({'0'_b, '0'_b, '1'_b, '0'_b});
    auto c = a | b;
    static_assert(std::is_same_v<decltype(c), BitVector>);
    EXPECT_EQ(c.range(), Range(3, Direction::DOWNTO, 0));
    EXPECT_EQ(c[3], '1'_b);
    EXPECT_EQ(c[2], '0'_b);
    EXPECT_EQ(c[1], '1'_b);
    EXPECT_EQ(c[0], '0'_b);
}

TEST(TestBitArray, XorBit) {
    BitVector a({'1'_b, '0'_b, '1'_b, '0'_b});
    BitVector b({'1'_b, '1'_b, '0'_b, '0'_b});
    auto c = a ^ b;
    static_assert(std::is_same_v<decltype(c), BitVector>);
    EXPECT_EQ(c.range(), Range(3, Direction::DOWNTO, 0));
    EXPECT_EQ(c[3], '0'_b);
    EXPECT_EQ(c[2], '1'_b);
    EXPECT_EQ(c[1], '1'_b);
    EXPECT_EQ(c[0], '0'_b);
}

// -- Cross-type promotion (Logic wins) -------------------------------------

TEST(TestBitArray, StaticLogicBitAndPromotesToLogic) {
    auto l = "0101"_l;  // static LogicArray<4>
    auto b = "1100"_b;  // static BitArray<4>
    auto c = l & b;
    static_assert(std::is_same_v<decltype(c), LogicArray<Range{3, Direction::DOWNTO, 0}>>);
    EXPECT_EQ(c[3], '0'_l);
    EXPECT_EQ(c[2], '1'_l);
    EXPECT_EQ(c[1], '0'_l);
    EXPECT_EQ(c[0], '0'_l);
}

TEST(TestBitArray, StaticLogicBitOrPromotesToLogic) {
    auto l = "0100"_l;
    auto b = "1010"_b;
    auto c = l | b;
    static_assert(std::is_same_v<decltype(c), LogicArray<Range{3, Direction::DOWNTO, 0}>>);
    EXPECT_EQ(c[3], '1'_l);
    EXPECT_EQ(c[2], '1'_l);
    EXPECT_EQ(c[1], '1'_l);
    EXPECT_EQ(c[0], '0'_l);
}

TEST(TestBitArray, StaticLogicBitXorPromotesToLogic) {
    auto l = "0011"_l;
    auto b = "0101"_b;
    auto c = l ^ b;
    static_assert(std::is_same_v<decltype(c), LogicArray<Range{3, Direction::DOWNTO, 0}>>);
    EXPECT_EQ(c[3], '0'_l);
    EXPECT_EQ(c[2], '1'_l);
    EXPECT_EQ(c[1], '1'_l);
    EXPECT_EQ(c[0], '0'_l);
}

TEST(TestBitArray, StaticLogicXAndBitPromotesToLogic) {
    // Logic side carries 'X' -- result must remain Logic to preserve it.
    auto l = "X1"_l;
    auto b = "11"_b;
    auto c = l & b;
    static_assert(std::is_same_v<decltype(c), LogicArray<Range{1, Direction::DOWNTO, 0}>>);
    EXPECT_EQ(c[1], 'X'_l);
    EXPECT_EQ(c[0], '1'_l);
}

TEST(TestBitArray, StaticBitBitStaysBit) {
    auto a = "0101"_b;  // static BitArray<4>
    auto b = "1100"_b;
    auto c = a & b;
    static_assert(std::is_same_v<decltype(c), BitArray<Range{3, Direction::DOWNTO, 0}>>);
    EXPECT_EQ(c[3], '0'_b);
    EXPECT_EQ(c[2], '1'_b);
    EXPECT_EQ(c[1], '0'_b);
    EXPECT_EQ(c[0], '0'_b);

    auto d = ~a;
    static_assert(std::is_same_v<decltype(d), BitArray<Range{3, Direction::DOWNTO, 0}>>);
    EXPECT_EQ(d[3], '1'_b);
    EXPECT_EQ(d[2], '0'_b);
    EXPECT_EQ(d[1], '1'_b);
    EXPECT_EQ(d[0], '0'_b);
}

TEST(TestBitArray, DynLogicBitAndPromotesToLogic) {
    LogicVector l({'0'_l, '1'_l, 'X'_l, '0'_l});
    BitVector b({'1'_b, '1'_b, '1'_b, '0'_b});
    auto c = l & b;
    static_assert(std::is_same_v<decltype(c), LogicVector>);
    EXPECT_EQ(c[3], '0'_l);
    EXPECT_EQ(c[2], '1'_l);
    EXPECT_EQ(c[1], 'X'_l);
    EXPECT_EQ(c[0], '0'_l);
}

TEST(TestBitArray, DynBitLogicOrPromotesToLogic) {
    // BitArray on LHS, LogicArray on RHS -- promotion still happens.
    BitVector b({'0'_b, '0'_b, '1'_b, '0'_b});
    LogicVector l({'1'_l, '0'_l, '0'_l, 'X'_l});
    auto c = b | l;
    static_assert(std::is_same_v<decltype(c), LogicVector>);
    EXPECT_EQ(c[3], '1'_l);
    EXPECT_EQ(c[2], '0'_l);
    EXPECT_EQ(c[1], '1'_l);
    EXPECT_EQ(c[0], 'X'_l);
}

TEST(TestBitArray, StaticDynMixedYieldsDynLogic) {
    // Static LogicArray + dynamic BitArray -- dynamic operand forces Vector,
    // and Logic wins for the element type.
    auto l = "0101"_l;
    BitVector b({'1'_b, '1'_b, '0'_b, '0'_b});
    auto c = l & b;
    static_assert(std::is_same_v<decltype(c), LogicVector>);
    EXPECT_EQ(c[3], '0'_l);
    EXPECT_EQ(c[0], '0'_l);
}

TEST(TestBitArray, DynBitStaticLogicAndPromotesToDynLogic) {
    BitVector b({'1'_b, '1'_b, '0'_b, '0'_b});
    auto l = "0101"_l;
    auto c = b & l;
    static_assert(std::is_same_v<decltype(c), LogicVector>);
    EXPECT_EQ(c[3], '0'_l);
    EXPECT_EQ(c[2], '1'_l);
    EXPECT_EQ(c[1], '0'_l);
    EXPECT_EQ(c[0], '0'_l);
}

TEST(TestBitArray, StaticBitDynLogicOrPromotesToDynLogic) {
    auto b = "0010"_b;
    LogicVector l({'1'_l, '0'_l, '0'_l, 'X'_l});
    auto c = b | l;
    static_assert(std::is_same_v<decltype(c), LogicVector>);
    EXPECT_EQ(c[3], '1'_l);
    EXPECT_EQ(c[2], '0'_l);
    EXPECT_EQ(c[1], '1'_l);
    EXPECT_EQ(c[0], 'X'_l);
}

// -- to_bit_array from string ----------------------------------------------

TEST(TestBitArray, ToBitArray) {
    auto a = Vector<Bit>("0110");
    EXPECT_EQ(a.range(), Range(3, Direction::DOWNTO, 0));
    EXPECT_EQ(a[3], '0'_b);
    EXPECT_EQ(a[2], '1'_b);
    EXPECT_EQ(a[1], '1'_b);
    EXPECT_EQ(a[0], '0'_b);
}

TEST(TestBitArray, ToBitArrayUnderscoreSeparators) {
    auto a = Vector<Bit>("01_1__0_");
    EXPECT_EQ(a.range(), (Range{3, Direction::DOWNTO, 0}));
    EXPECT_EQ(a, Vector<Bit>("0110"));

    auto b = Vector<Bit>("01_10", Range{0, Direction::TO, 3});
    EXPECT_EQ(b[0], '0'_b);
    EXPECT_EQ(b[1], '1'_b);

    EXPECT_THROW(
        (void)Vector<Bit>("01_1", Range{3, Direction::DOWNTO, 0}), std::invalid_argument
    );
    EXPECT_EQ(Vector<Bit>("__").range().length(), 0U);

    BitArray<4> c("01_10");
    EXPECT_EQ(c, "0110"_b);
    EXPECT_THROW((void)BitArray<4>("01_1"), std::invalid_argument);
}

TEST(TestBitArray, ToBitArrayEmpty) {
    auto a = Vector<Bit>("");
    EXPECT_EQ(a.range().length(), 0U);
}

TEST(TestBitArray, ToBitArrayInvalidChar) {
    EXPECT_THROW(Vector<Bit>("01X0"), std::invalid_argument);
    EXPECT_THROW(Vector<Bit>("2"), std::invalid_argument);
}

// -- to_string on BitArray -------------------------------------------------

TEST(TestBitArray, ToStringBit) {
    auto a = Vector<Bit>("0110");
    EXPECT_EQ(to_string(a), "0110");
}

TEST(TestBitArray, ToStringStaticBit) {
    auto a = "0101"_b;
    EXPECT_EQ(to_string(a), "0101");
}

// -- resolve on BitArray (always engaged) ----------------------------------

TEST(TestBitArray, ResolveAlwaysEngaged) {
    auto a = Vector<Bit>("0110");
    EXPECT_TRUE(a.resolve(ResolveMethod::WEAK).has_value());
    auto empty = Vector<Bit>("");
    EXPECT_TRUE(empty.resolve(ResolveMethod::WEAK).has_value());
}

// -- resolve on BitArray ---------------------------------------------------

TEST(TestBitArray, ResolveBitIsIdentity) {
    auto a = Vector<Bit>("0110");
    auto fixed = "0110"_b;
    static_assert(
        std::is_same_v<decltype(a.resolve(ResolveMethod::ZEROS)), std::optional<BitVector>>
    );
    static_assert(std::same_as<decltype(fixed.resolve()), std::optional<BitArray<4>>>);
    for (auto method :
         {ResolveMethod::ZEROS,
          ResolveMethod::ONES,
          ResolveMethod::WEAK,
          ResolveMethod::ERROR,
          ResolveMethod::RANDOM})
    {
        EXPECT_EQ(to_string(*a.resolve(method)), "0110");
        EXPECT_EQ(to_string(*fixed.resolve(method)), "0110");
    }
}

// -- String-literal UDL ----------------------------------------------------

TEST(TestBitArray, UdlBit) {
    auto a = "0101"_b;
    static_assert(std::is_same_v<decltype(a), BitArray<Range{3, Direction::DOWNTO, 0}>>);
    EXPECT_EQ(a.range(), (Range{3, Direction::DOWNTO, 0}));
    EXPECT_EQ(a[3], '0'_b);
    EXPECT_EQ(a[2], '1'_b);
    EXPECT_EQ(a[1], '0'_b);
    EXPECT_EQ(a[0], '1'_b);
}

TEST(TestBitArray, UdlBitConstexpr) {
    constexpr auto a = "0101"_b;
    static_assert(a[3] == '0'_b);
    static_assert(a[2] == '1'_b);
    static_assert(a[1] == '0'_b);
    static_assert(a[0] == '1'_b);
}

TEST(TestBitArray, UdlBitUnderscore) {
    auto a = "01_10"_b;
    static_assert(std::is_same_v<decltype(a), BitArray<Range{3, Direction::DOWNTO, 0}>>);
    EXPECT_EQ(a[3], '0'_b);
    EXPECT_EQ(a[2], '1'_b);
    EXPECT_EQ(a[1], '1'_b);
    EXPECT_EQ(a[0], '0'_b);
}

TEST(TestBitArray, UdlBitEmpty) {
    auto a = ""_b;
    static_assert(std::is_same_v<decltype(a), BitArray<Range{-1, Direction::DOWNTO, 0}>>);
    EXPECT_EQ(a.range().length(), 0U);
    static_assert(std::is_same_v<decltype("____"_b), decltype(a)>);
}

TEST(TestBitArray, UdlBitWide) {
    constexpr auto a =
        "1000_0001__0000000000000000_0000000000000000_0000000000000000_0000000000000010"_b;
    static_assert(a.range() == Range{71, Direction::DOWNTO, 0});
    for (Range::value_type i : a.range()) {
        EXPECT_EQ(a[i], Bit(i == 71 || i == 64 || i == 1)) << i;
    }
}

// Note: "<bad>"_b is a compile-time error (throw in constant evaluation), so
// the UDL invalid-character path cannot be exercised by a runtime test. The
// runtime invalid-character path is covered by ToBitArrayInvalidChar above.

// -- index<I>() on Logic/Bit specializations -------------------------------
//
// The Logic/Bit Array, Vector, ArraySlice, and StaticArraySlice
// specializations all inherit from the corresponding *Impl base, so they
// pick up index<I>() automatically. These tests confirm the inheritance
// and exercise the HDL-conventional DOWNTO indexing.

TEST(TestLogicArray, IndexOfLogicArray) {
    auto a = "01XZ"_l;  // LogicArray with Range{3 DOWNTO 0}
    EXPECT_EQ(a.index<3>(), '0'_l);
    EXPECT_EQ(a.index<2>(), '1'_l);
    EXPECT_EQ(a.index<1>(), 'X'_l);
    EXPECT_EQ(a.index<0>(), 'Z'_l);
}

TEST(TestLogicArray, IndexOfBitArray) {
    auto a = "0110"_b;
    EXPECT_EQ(a.index<3>(), '0'_b);
    EXPECT_EQ(a.index<2>(), '1'_b);
    static_assert(std::is_same_v<decltype(std::as_const(a).index<3>()), Bit>);

    BitArray<0, Direction::TO, 3> b("1000");
    EXPECT_EQ(b.index<0>(), '1'_b);
    EXPECT_EQ(std::as_const(b).index<0>(), '1'_b);
    b.index<3>() = '1'_b;
    EXPECT_EQ(b[3], '1'_b);

    BitArray<7, Direction::DOWNTO, 4> const c("1000");
    EXPECT_EQ(c.index<7>(), '1'_b);
}

TEST(TestLogicArray, IndexOfLogicVector) {
    auto a = Vector<Logic>("01XZ");  // Vector<Logic>, DOWNTO {3..0}
    EXPECT_EQ(a.index<3>(), '0'_l);
    EXPECT_EQ(a.index<0>(), 'Z'_l);
}

TEST(TestLogicArray, IndexOfLogicSlice) {
    auto a = "01XZ"_l;
    auto s = a.slice<Range{2, Direction::DOWNTO, 1}>();
    EXPECT_EQ(s.index<2>(), '1'_l);
    EXPECT_EQ(s.index<1>(), 'X'_l);
}

// -- Vector<Logic/Bit>(string_view, Range) with explicit range -------------

TEST(TestLogicArray, LogicVectorStringWithRange) {
    Vector<Logic> a("01XZ", Range{3, Direction::DOWNTO, 0});
    EXPECT_EQ(a.range(), (Range{3, Direction::DOWNTO, 0}));
    EXPECT_EQ(a[3], '0'_l);
    EXPECT_EQ(a[0], 'Z'_l);
}

TEST(TestLogicArray, LogicVectorStringWithToRange) {
    // Explicit TO range overrides the default DOWNTO used by the sv-only ctor.
    Vector<Logic> a("01XZ", Range{0, Direction::TO, 3});
    EXPECT_EQ(a.range(), (Range{0, Direction::TO, 3}));
    EXPECT_EQ(a[0], '0'_l);  // storage order matches HDL coord for TO
    EXPECT_EQ(a[3], 'Z'_l);
}

TEST(TestLogicArray, LogicVectorStringLengthMismatchThrows) {
    EXPECT_THROW(
        (void)Vector<Logic>("01XZ", Range{2, Direction::DOWNTO, 0}), std::invalid_argument
    );
    EXPECT_THROW(
        (void)Vector<Logic>("01", Range{3, Direction::DOWNTO, 0}), std::invalid_argument
    );
}

TEST(TestLogicArray, LogicVectorStringOfZerosAndOnes) {
    for (size_t width = 1; width <= 70; ++width) {
        std::string text;
        for (size_t i = 0; i < width; ++i) {
            text += (i * 5 + i / 4) % 3 == 0 ? '1' : '0';
        }
        EXPECT_EQ(to_string(Vector<Logic>(text)), text);
    }
    EXPECT_EQ(to_string(Vector<Logic>("01xZ")), "01XZ");
    EXPECT_EQ(to_string(Vector<Logic>("01_10", Range{3, Direction::DOWNTO, 0})), "0110");
    try {
        (void)Vector<Logic>("0102", Range{3, Direction::DOWNTO, 0});
        ADD_FAILURE() << "no exception";
    } catch (std::invalid_argument const& e) {
        EXPECT_STREQ(e.what(), "Invalid logic literal: '2'");
    }
    EXPECT_THROW(
        (void)Vector<Logic>("01_0", Range{3, Direction::DOWNTO, 0}), std::invalid_argument
    );
}

TEST(TestBitArray, BitVectorStringWithRange) {
    Vector<Bit> a("0110", Range{3, Direction::DOWNTO, 0});
    EXPECT_EQ(a[3], '0'_b);
    EXPECT_EQ(a[0], '0'_b);
}

TEST(TestBitArray, BitVectorStringLengthMismatchThrows) {
    EXPECT_THROW(
        (void)Vector<Bit>("011", Range{3, Direction::DOWNTO, 0}), std::invalid_argument
    );
}

TEST(TestBitArray, BitVectorStringAcrossWords) {
    for (size_t width : {1, 7, 8, 9, 63, 64, 65, 130}) {
        std::string bits;
        for (size_t i = 0; i < width; ++i) {
            bits += (i * 7 + i / 3) % 3 == 0 ? '1' : '0';
        }
        std::string grouped;
        for (size_t i = 0; i < width; ++i) {
            if (i != 0 && i % 5 == 0) {
                grouped += '_';
            }
            grouped += bits[i];
        }
        auto const range =
            Range{static_cast<Range::value_type>(width) - 1, Direction::DOWNTO, 0};
        for (std::string const& text : {bits, grouped}) {
            Vector<Bit> const a(text, range);
            for (size_t i = 0; i < width; ++i) {
                auto const index = static_cast<Range::value_type>(width - 1 - i);
                EXPECT_EQ(a[index], Bit(bits[i]))
                    << "width " << width << " index " << index;
            }
        }
    }
}

TEST(TestBitArray, BitVectorToStringKeepsBitOrder) {
    for (size_t width = 0; width <= 140; ++width) {
        std::string text;
        for (size_t i = 0; i < width; ++i) {
            text += (i * 5 + i / 4) % 3 == 0 ? '1' : '0';
        }
        EXPECT_EQ(to_string(Vector<Bit>(text)), text) << "width " << width;
        EXPECT_EQ(detail::storage(Vector<Bit>(text)).to_binary_string(), text);
    }
}

TEST(TestBitArray, BitVectorHashFollowsEquality) {
    for (size_t width : {8, 64, 65, 130}) {
        std::string text;
        for (size_t i = 0; i < width; ++i) {
            text += (i * 5 + i / 4) % 3 == 0 ? '1' : '0';
        }
        std::string other_text = text;
        other_text.back() = other_text.back() == '0' ? '1' : '0';
        auto const length = static_cast<Range::value_type>(width);
        Vector<Bit> const a(text);
        Vector<Bit> const same(text);
        Vector<Bit> const other(other_text);
        Vector<Bit> const moved(text, Range{0, Direction::TO, length - 1});
        EXPECT_EQ(std::hash<Vector<Bit>>{}(a), std::hash<Vector<Bit>>{}(same));
        std::unordered_set<Vector<Bit>> const set{a, same, other, moved};
        EXPECT_EQ(set.size(), 3U) << "width " << width;
    }
}

TEST(TestBitArray, PackedEqualityAcrossWords) {
    for (size_t width : {8, 64, 65, 130}) {
        std::string const text = std::string(width - 1, '1') + '0';
        std::string const other_text = std::string(width, '1');
        auto const length = static_cast<Range::value_type>(width);
        EXPECT_EQ(Vector<Bit>(text), Vector<Bit>(text));
        EXPECT_NE(Vector<Bit>(text), Vector<Bit>(other_text));
        EXPECT_NE(
            Vector<Bit>(text), Vector<Bit>(text, Range{0, Direction::TO, length - 1})
        );
    }
    std::string const text = std::string(129, '1') + '0';
    EXPECT_EQ(BitArray<130>(text), BitArray<130>(text));
    EXPECT_NE(BitArray<130>(text), BitArray<130>(std::string(130, '1')));
}

TEST(TestBitArray, StaticBitArrayHashFollowsEquality) {
    std::string const text = std::string(65, '1') + std::string(65, '0');
    BitArray<130> const a(text);
    BitArray<130> const same(text);
    BitArray<130> const other(std::string(130, '1'));
    EXPECT_EQ(std::hash<BitArray<130>>{}(a), std::hash<BitArray<130>>{}(same));
    std::unordered_set<BitArray<130>> const set{a, same, other};
    EXPECT_EQ(set.size(), 2U);
}

TEST(TestBitArray, BitVectorStringReportsFirstInvalidCharacter) {
    auto const range = Range{10, Direction::DOWNTO, 0};
    for (auto const& [text, message] :
         {
             std::pair{"0101010101X", "Invalid bit value: 'X'"},
             std::pair{"01010Y1010Z", "Invalid bit value: 'Y'"}
    })
    {
        try {
            (void)Vector<Bit>(text, range);
            ADD_FAILURE() << "no exception for " << text;
        } catch (std::invalid_argument const& e) {
            EXPECT_STREQ(e.what(), message);
        }
    }
}

// -- Array<Logic/Bit, R>(string) static ctors ------------------------------

TEST(TestLogicArray, LogicStaticArrayFromString) {
    LogicArray<4> a("01XZ");
    EXPECT_EQ(a[3], '0'_l);
    EXPECT_EQ(a[2], '1'_l);
    EXPECT_EQ(a[1], 'X'_l);
    EXPECT_EQ(a[0], 'Z'_l);
}

TEST(TestLogicArray, LogicStaticArrayFromStringLengthMismatchThrows) {
    EXPECT_THROW((void)LogicArray<4>("01X"), std::invalid_argument);
    EXPECT_THROW((void)LogicArray<3>("01XZ"), std::invalid_argument);
}

TEST(TestLogicArray, LogicStaticArrayFromStringInvalidCharThrows) {
    EXPECT_THROW((void)LogicArray<3>("01?"), std::invalid_argument);
}

TEST(TestBitArray, BitStaticArrayFromString) {
    BitArray<4> a("0110");
    EXPECT_EQ(a[3], '0'_b);
    EXPECT_EQ(a[2], '1'_b);
    EXPECT_EQ(a[1], '1'_b);
    EXPECT_EQ(a[0], '0'_b);
}

TEST(TestBitArray, BitStaticArrayFromStringLengthMismatchThrows) {
    EXPECT_THROW((void)BitArray<4>("011"), std::invalid_argument);
}

TEST(TestBitArray, BitStaticArrayFromStringInvalidCharThrows) {
    EXPECT_THROW((void)BitArray<3>("01X"), std::invalid_argument);
    EXPECT_THROW((void)BitArray<3>("012"), std::invalid_argument);
}

// -- Formatter for StaticArraySlice of Logic/Bit --------------------------
//
// Static slice of a Logic/Bit array picks the per-type formatter, whose
// prefix ("LogicStaticArraySlice" / "BitStaticArraySlice") distinguishes it
// from the runtime-slice formatter ("LogicArraySlice" / "BitArraySlice").

TEST(TestLogicArray, FormatterLogicStaticSlice) {
    auto a = "01XZ"_l;  // static LogicArray<4>
    auto s = a.slice<Range{2, Direction::DOWNTO, 1}>();
    EXPECT_EQ(std::format("{}", s), "LogicStaticArraySlice[2 downto 1]{\"1X\"}");
}

TEST(TestBitArray, FormatterBitStaticSlice) {
    auto a = "0101"_b;  // static BitArray<4>
    auto s = a.slice<Range{2, Direction::DOWNTO, 1}>();
    EXPECT_EQ(std::format("{}", s), "BitStaticArraySlice[2 downto 1]{\"10\"}");
}

TEST(TestBitArray, ZeroWidth) {
    BitArray<0> a{};

    // A null vector is empty.
    EXPECT_EQ(a.range().length(), 0u);
    EXPECT_EQ(a.begin(), a.end());

    // Empty _b literal produces the null BitArray.
    auto lit = ""_b;
    static_assert(std::is_same_v<decltype(lit), BitArray<0>>);
    EXPECT_EQ(lit.begin(), lit.end());

    // Reductions on the null vector have the VHDL identities:
    //   null.and_reduce() = '1', null.or_reduce() = '0', null.xor_reduce() = '0'
    EXPECT_EQ(a.and_reduce(), '1'_b);
    EXPECT_EQ(a.or_reduce(), '0'_b);
    EXPECT_EQ(a.xor_reduce(), '0'_b);

    EXPECT_TRUE(a == a);
    EXPECT_EQ(to_string(a), "");
    EXPECT_EQ(std::format("{}", a), "BitArray[-1 downto 0]{\"\"}");
    static_assert(std::is_same_v<decltype(concat(a, a)), BitArray<0>>);
    EXPECT_THROW((void)a[0], std::out_of_range);
}

TEST(TestLogicArray, LogicContainersFromBitRanges) {
    static_assert(!std::is_convertible_v<BitArray<4>, LogicArray<4>>);
    static_assert(!std::is_convertible_v<BitVector, LogicVector>);
    BitArray<4> const bits("0101");
    LogicArray<4> const expected_array("0101");
    LogicVector const expected_vector("0101");

    EXPECT_EQ(LogicArray<4>(bits), expected_array);
    EXPECT_EQ(LogicArray<4>(BitVector("0101")), expected_array);
    EXPECT_EQ(LogicArray<4>(bits.as<Unsigned<4>>()), expected_array);
    EXPECT_EQ(LogicVector(bits), expected_vector);
    EXPECT_EQ(LogicVector(BitVector("0101")), expected_vector);
    EXPECT_EQ(LogicVector(BitVector("0101").as<DynSigned>()), expected_vector);
    EXPECT_EQ(LogicVector(std::vector<Bit>(bits.begin(), bits.end())), expected_vector);
    LogicVector const ranged(bits, Range{0, Direction::TO, 3});
    EXPECT_EQ(ranged.range(), (Range{0, Direction::TO, 3}));
}

TEST(LogicArrayEquality, StaticAndDynamicCompareRangeAndElements) {
    EXPECT_EQ(BitArray<4>("0101"), BitVector("0101"));
    EXPECT_EQ(BitVector("0101"), BitArray<4>("0101"));
    EXPECT_NE(BitArray<4>("0101"), BitVector("0111"));
    EXPECT_NE(BitArray<4>("0101"), BitVector("0101", Range(0, Direction::TO, 3)));
    EXPECT_NE(BitArray<4>("0101"), BitVector("00101"));
    EXPECT_EQ(BitArray<100>{}, BitVector(100));
    EXPECT_NE(~BitArray<100>{}, BitVector(100));
    EXPECT_EQ(~BitArray<100>{}, ~BitVector(100));
    EXPECT_EQ(LogicArray<4>("01XZ"), LogicVector("01XZ"));
    EXPECT_EQ(LogicVector("01XZ"), LogicArray<4>("01XZ"));
    EXPECT_NE(LogicArray<4>("01XZ"), LogicVector("01XW"));
    EXPECT_NE(LogicArray<4>("01XZ"), LogicVector("01XZ", Range(0, Direction::TO, 3)));
}

TEST(LogicVectorSetRange, RelabelsInPlace) {
    LogicVector l("01XZ");
    l.set_range(Range(0, Direction::TO, 3));
    EXPECT_EQ(l.range(), Range(0, Direction::TO, 3));
    EXPECT_EQ(l[0], Logic('0'));
    EXPECT_EQ(l[3], Logic('Z'));
    EXPECT_THROW(l.set_range(Range(4, Direction::DOWNTO, 0)), std::invalid_argument);

    BitVector b("0011");
    b.set_range(Range(10, Direction::DOWNTO, 7));
    EXPECT_EQ(b.range(), Range(10, Direction::DOWNTO, 7));
    EXPECT_EQ(b[10], Bit('0'));
    EXPECT_EQ(b[7], Bit('1'));
    EXPECT_EQ(to_string(b), "0011");
    EXPECT_THROW(b.set_range(Range(2, Direction::DOWNTO, 0)), std::invalid_argument);
}

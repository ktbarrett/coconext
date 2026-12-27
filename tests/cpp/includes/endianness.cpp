// Includes exactly one coconext header, to check that the header is complete by itself.

#include <gtest/gtest.h>

#include <coconext/types/endianness.hpp>

using namespace coconext::types;

TEST(Includes, Endianness) { EXPECT_NE(Endianness::BIG, Endianness::LITTLE); }

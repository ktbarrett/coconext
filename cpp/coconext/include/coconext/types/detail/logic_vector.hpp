#ifndef COCONEXT_DETAIL_LOGIC_VECTOR_HPP
#define COCONEXT_DETAIL_LOGIC_VECTOR_HPP

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <initializer_list>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include <coconext/types/detail/bigint_common.hpp>
#include <coconext/types/detail/bit_vector.hpp>
#include <coconext/types/detail/concepts.hpp>
#include <coconext/types/detail/dyn_bigint.hpp>
#include <coconext/types/detail/logic.hpp>
#include <coconext/types/detail/logic_array_base.hpp>
#include <coconext/types/detail/string_literal.hpp>
#include <coconext/types/detail/vector.hpp>
#include <coconext/types/range.hpp>

// The LogicVector ctors below delegate to VectorImpl ctors that are only constexpr in
// C++23. BitVector uses DynUInt storage instead.
#if __cplusplus >= 202302L
#define COCONEXT_DYN_LOGIC_ARRAY_CONSTEXPR constexpr
#else
#define COCONEXT_DYN_LOGIC_ARRAY_CONSTEXPR
#endif

namespace coconext::types {

template <>
class Vector<Logic> : public detail::VectorImpl<Logic> {
  public:
    using detail::VectorImpl<Logic>::VectorImpl;
    using detail::VectorImpl<Logic>::operator=;

    explicit COCONEXT_DYN_LOGIC_ARRAY_CONSTEXPR Vector(size_t length)
        : detail::VectorImpl<Logic>(detail::logic_downto_range(length)) {}

    COCONEXT_DYN_LOGIC_ARRAY_CONSTEXPR Vector(std::initializer_list<Logic> init)
        : detail::VectorImpl<Logic>(init, detail::logic_downto_range(init.size())) {}

    template <std::ranges::sized_range R>
        requires std::constructible_from<Logic, std::ranges::range_value_t<R>>
              && (!std::derived_from<std::remove_cvref_t<R>, detail::VectorImpl<Logic>>)
    explicit COCONEXT_DYN_LOGIC_ARRAY_CONSTEXPR Vector(R const& obj)
        : Vector(obj, detail::logic_downto_range(std::ranges::size(obj))) {}

    Vector(Vector<Bit> const& bits, Range range) : detail::VectorImpl<Logic>(range) {
        if (bits.size() != range.length()) {
            throw std::invalid_argument(
                "Input of size " + std::to_string(bits.size())
                + " does not match range length " + std::to_string(range.length())
            );
        }
        auto const& value = detail::storage(bits);
        auto out = begin();
        for (size_t i = value.num_words(); i-- > 0;) {
            detail::Word const word = value.word(i);
            size_t bit =
                std::min<size_t>(detail::word_bits, size() - i * detail::word_bits);
            for (; bit >= 8; bit -= 8) {
                detail::Word const bytes = detail::unpack_byte_bits(word >> (bit - 8));
                for (size_t j = 8; j-- > 0;) {
                    *out++ = Logic::value_type((bytes >> (8 * j)) & 1);
                }
            }
            while (bit-- > 0) {
                *out++ = Logic::value_type((word >> bit) & 1);
            }
        }
    }

    explicit COCONEXT_DYN_LOGIC_ARRAY_CONSTEXPR Vector(std::string_view s)
        : Vector(s, detail::logic_downto_range(detail::count_non_underscore(s))) {}
    explicit COCONEXT_DYN_LOGIC_ARRAY_CONSTEXPR Vector(char const* s)
        : Vector(std::string_view(s)) {}

    COCONEXT_DYN_LOGIC_ARRAY_CONSTEXPR Vector(std::string_view s, Range r)
        : detail::VectorImpl<Logic>(r) {
        // Fast path for a string of only '0' and '1'.
        if (s.size() == r.length()) {
            unsigned seen = 0;
            auto out = begin();
            for (char const c : s) {
                unsigned const value = static_cast<unsigned char>(c) ^ unsigned { '0' };
                seen |= value;
                *out++ = Logic(static_cast<Logic::value_type>(value & 1U));
            }
            if (seen <= 1) {
                return;
            }
        }
        detail::parse_elements(*this, s);
    }
    COCONEXT_DYN_LOGIC_ARRAY_CONSTEXPR Vector(char const* s, Range r)
        : Vector(std::string_view(s), r) {}

    COCONEXT_DYN_LOGIC_ARRAY_CONSTEXPR Vector& inplace_not() & {
        for (auto&& v : *this) {
            v = ~v;
        }
        return *this;
    }

    COCONEXT_DYN_LOGIC_ARRAY_CONSTEXPR Vector&& inplace_not() && {
        inplace_not();
        return std::move(*this);
    }

    COCONEXT_DYN_LOGIC_ARRAY_CONSTEXPR auto and_reduce() const {
        using Elem = Logic;
        Elem result{Elem::_1};
        for (Elem v : *this) {
            result = result & v;
        }
        return result;
    }

    COCONEXT_DYN_LOGIC_ARRAY_CONSTEXPR auto or_reduce() const {
        using Elem = Logic;
        Elem result{Elem::_0};
        for (Elem v : *this) {
            result = result | v;
        }
        return result;
    }

    COCONEXT_DYN_LOGIC_ARRAY_CONSTEXPR auto xor_reduce() const {
        using Elem = Logic;
        Elem result{Elem::_0};
        for (Elem v : *this) {
            result = result ^ v;
        }
        return result;
    }

    std::optional<Vector<Bit>> resolve(ResolveMethod method = ResolveMethod::WEAK) const;
};

inline std::optional<Vector<Bit>> Vector<Logic>::resolve(ResolveMethod method) const {
    detail::DynUInt bits(size());
    auto it = begin();
    for (size_t i = bits.num_words(); i-- > 0;) {
        auto const last =
            it + std::min<size_t>(detail::word_bits, size() - i * detail::word_bits);
        detail::Word word = 0;
        detail::Word seen = 0;
        for (auto p = it; p != last;) {
            if (last - p >= 8) {
                detail::Word bytes = 0;
                for (size_t j = 0; j < 8; ++j) {
                    bytes = (bytes << 8) | static_cast<detail::Word>(p[j].value());
                }
                seen |= bytes;
                word = (word << 8) | detail::pack_byte_bits(bytes & 0x0101010101010101);
                p += 8;
            } else {
                auto const value = static_cast<detail::Word>(p->value());
                seen |= value;
                word = (word << 1) | (value & 1);
                ++p;
            }
        }
        // The word is complete if all elements are 0 or 1.
        if ((seen & ~detail::Word{0x0101010101010101}) != 0) {
            word = 0;
            for (auto p = it; p != last; ++p) {
                auto const r = p->resolve(method);
                if (!r) {
                    return std::nullopt;
                }
                word = (word << 1) | static_cast<detail::Word>(static_cast<bool>(*r));
            }
        }
        bits.set_word(i, word);
        it = last;
    }
    return Vector<Bit>(std::move(bits), range());
}

using LogicVector = Vector<Logic>;

}  // namespace coconext::types

template <>
struct std::formatter<coconext::types::Vector<coconext::types::Logic>>
    : coconext::types::detail::LogicArrayFormatter<"LogicVector"> {};

#undef COCONEXT_DYN_LOGIC_ARRAY_CONSTEXPR

#endif  // COCONEXT_DETAIL_LOGIC_VECTOR_HPP

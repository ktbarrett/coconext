// Helpers shared by the type binding translation units.
#ifndef PYCOCONEXT_TYPES_COMMON_HPP
#define PYCOCONEXT_TYPES_COMMON_HPP

#include <format>
#include <stdexcept>
#include <string>
#include <string_view>

#include <coconext/types/direction.hpp>
#include <coconext/types/endianness.hpp>
#include <coconext/types/logic.hpp>
#include <coconext/types/range.hpp>

namespace pycoconext {

inline coconext::types::ResolveMethod to_resolve_method(std::string_view method) {
    using coconext::types::ResolveMethod;
    if (method == "error") {
        return ResolveMethod::ERROR;
    } else if (method == "weak") {
        return ResolveMethod::WEAK;
    } else if (method == "zeros") {
        return ResolveMethod::ZEROS;
    } else if (method == "ones") {
        return ResolveMethod::ONES;
    } else if (method == "random") {
        return ResolveMethod::RANDOM;
    } else {
        throw std::invalid_argument("Unknown resolve method");
    }
}

inline coconext::types::Endianness to_endianness(std::string_view byteorder) {
    using coconext::types::Endianness;
    if (byteorder == "big") {
        return Endianness::BIG;
    } else if (byteorder == "little") {
        return Endianness::LITTLE;
    } else {
        throw std::invalid_argument("byteorder must be either 'little' or 'big'");
    }
}

inline std::string range_repr(coconext::types::Range const& r) {
    return std::format("Range({}, '{}', {})", r.left, to_string(r.direction), r.right);
}

}  // namespace pycoconext

#endif  // PYCOCONEXT_TYPES_COMMON_HPP

// Helpers shared by the type binding translation units.
#ifndef PYCOCONEXT_TYPES_COMMON_HPP
#define PYCOCONEXT_TYPES_COMMON_HPP

#include <format>
#include <string>

#include <coconext/types/direction.hpp>
#include <coconext/types/range.hpp>

namespace pycoconext {

inline std::string range_repr(coconext::types::Range const& r) {
    return std::format("Range({}, '{}', {})", r.left, to_string(r.direction), r.right);
}

}  // namespace pycoconext

#endif  // PYCOCONEXT_TYPES_COMMON_HPP

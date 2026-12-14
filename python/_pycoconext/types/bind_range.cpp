// Python bindings for coconext range types.
#include <nanobind/nanobind.h>
#include <nanobind/stl/optional.h>     // IWYU pragma: keep -- std::optional caster
#include <nanobind/stl/string.h>       // IWYU pragma: keep -- std::string caster
#include <nanobind/stl/string_view.h>  // IWYU pragma: keep -- std::string_view caster

#include <cstddef>
#include <optional>
#include <stdexcept>
#include <string_view>

#include <coconext/types/detail/hash.hpp>
#include <coconext/types/direction.hpp>
#include <coconext/types/range.hpp>

#include "common.hpp"

namespace nb = nanobind;
using namespace nb::literals;

using namespace coconext::types;
using pycoconext::range_repr;

namespace {

nb::object to_py_range(Range const& r) {
    nb::handle const range_type(
        reinterpret_cast<PyObject*>(&PyRange_Type)  // NOLINT(misc-include-cleaner)
    );
    Range::value_type const step = r.direction == Direction::TO ? 1 : -1;
    return range_type(r.left, r.right + step, step);
}

Range from_py_range(nb::handle range_obj) {
    auto const start = nb::cast<Range::value_type>(range_obj.attr("start"));
    auto const stop = nb::cast<Range::value_type>(range_obj.attr("stop"));
    auto const step = nb::cast<Range::value_type>(range_obj.attr("step"));
    if (step != 1 && step != -1) {
        throw std::invalid_argument("step must be 1 or -1");
    }
    return Range(start, step == 1 ? Direction::TO : Direction::DOWNTO, stop - step);
}

}  // namespace

void register_range(nb::module_& m) {
    nb::class_<Range>(m, "Range")
        .def(
            "__init__",
            [](Range* self,
               Range::value_type left,
               std::string_view direction,
               Range::value_type right) {
                new (self) Range(left, to_direction(direction), right);
            },
            "left"_a.noconvert(),
            "direction"_a,
            "right"_a.noconvert()
        )
        .def(
            nb::init<Range::value_type, Range::value_type>(),
            "left"_a.noconvert(),
            "right"_a.noconvert()
        )
        .def("to_range", &to_py_range)
        .def_static("from_range", &from_py_range, "range"_a)
        .def_ro("left", &Range::left)
        .def_ro("right", &Range::right)
        .def_prop_ro(
            "direction", [](Range const& self) { return to_string(self.direction); }
        )
        .def("__len__", &Range::length)
        // Values that are not native integers take the slow path through range, for its
        // semantics.
        .def(
            "__contains__",
            [](Range const& self, nb::handle value) {
                Range::value_type v = 0;
                if (nb::try_cast(value, v, false)) {
                    return self.contains(v);
                }
                return nb::cast<bool>(to_py_range(self).attr("__contains__")(value));
            }
        )
        .def("__iter__", [](Range const& self) { return nb::iter(to_py_range(self)); })
        .def(
            "__reversed__",
            [](Range const& self) { return nb::iter(to_py_range(self.reverse())); }
        )
        .def(
            "__getitem__",
            [](Range const& self, Range::value_type index) {
                auto const length = static_cast<Range::value_type>(self.length());
                if (index < 0) {
                    index += length;
                }
                if (index < 0 || index >= length) {
                    throw nb::index_error("range object index out of range");
                }
                return self[static_cast<size_t>(index)];
            },
            nb::arg().noconvert()
        )
        .def(
            "__getitem__",
            [](Range const& self, nb::slice slice) {
                return from_py_range(to_py_range(self)[slice]);
            },
            nb::arg().noconvert()
        )
        // Python __eq__/__hash__ mirror cocotb's same-sequence semantics while C++ Range
        // equality is structural.
        .def(
            "__eq__",
            [](Range const& self, nb::handle other) -> nb::object {
                if (!nb::isinstance<Range>(other)) {
                    return nb::borrow(nb::not_implemented());
                }
                auto const& rhs = nb::cast<Range const&>(other);
                auto const len = self.length();
                if (len != rhs.length()) {
                    return nb::cast(false);
                }
                if (len == 0) {
                    return nb::cast(true);
                }
                if (self.left != rhs.left) {
                    return nb::cast(false);
                }
                if (len == 1) {
                    return nb::cast(true);
                }
                return nb::cast(self.direction == rhs.direction);
            }
        )
        .def(
            "__hash__",
            [](Range const& self) {
                auto const len = self.length();
                if (len == 0) {
                    return std::hash<size_t>{}(0);
                }
                if (len == 1) {
                    return std::hash<Range::value_type>{}(self.left);
                }
                return detail::hash_combine(self.left, self.right, self.direction);
            }
        )
        .def("__repr__", &range_repr)
        .def(
            "index",
            [](Range const& self,
               Range::value_type value,
               std::optional<Range::value_type> start,
               std::optional<Range::value_type> stop) {
                auto offset = self.offset_of(value);
                if (!offset.has_value()
                    || (start.has_value() && offset.value() < start.value())
                    || (stop.has_value() && offset.value() >= stop.value()))
                {
                    throw nb::value_error("Value not found in range");
                }
                return offset.value();
            },
            nb::arg().noconvert(),
            nb::arg().noconvert() = nb::none(),
            nb::arg().noconvert() = nb::none()
        )
        .def(
            "count",
            [](Range const& self, nb::handle value) {
                Range::value_type v = 0;
                if (nb::try_cast(value, v, false)) {
                    return self.contains(v) ? size_t{1} : size_t{0};
                }
                return nb::cast<size_t>(to_py_range(self).attr("count")(value));
            }
        )
        .def("__copy__", [](Range const& self) { return Range(self); })
        .def("__deepcopy__", [](Range const& self, nb::object const&) {
            return Range(self);
        });
}

// Python bindings for coconext range types.
#include <nanobind/make_iterator.h>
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

// A value that is not an index, or that overflows value_type, is in no Range.
std::optional<Range::value_type> to_value(nb::handle value) {
    Range::value_type v = 0;
    if (nb::try_cast(value, v, false)) {
        return v;
    }
    if (PyIndex_Check(value.ptr()) == 0) {  // NOLINT(misc-include-cleaner)
        return std::nullopt;
    }
    nb::object const index =
        nb::steal(PyNumber_Index(value.ptr()));  // NOLINT(misc-include-cleaner)
    if (!index.is_valid()) {
        throw nb::python_error();
    }
    // Before Python 3.10, PyNumber_Index can return an int subclass, which only the
    // converting cast accepts.
    if (nb::try_cast(index, v, true)) {
        return v;
    }
    return std::nullopt;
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
        .def(
            "to_range",
            [](Range const& r) {
                // NOLINTBEGIN(misc-include-cleaner)
                nb::handle const range_type(reinterpret_cast<PyObject*>(&PyRange_Type));
                // NOLINTEND(misc-include-cleaner)
                Range::value_type const step = r.direction == Direction::TO ? 1 : -1;
                return range_type(r.left, r.right + step, step);
            },
            nb::sig("def to_range(self) -> range")
        )
        .def_static(
            "from_range",
            [](nb::handle range_obj) {
                auto const start = nb::cast<Range::value_type>(range_obj.attr("start"));
                auto const stop = nb::cast<Range::value_type>(range_obj.attr("stop"));
                auto const step = nb::cast<Range::value_type>(range_obj.attr("step"));
                if (step != 1 && step != -1) {
                    throw std::invalid_argument("step must be 1 or -1");
                }
                return Range(
                    start, step == 1 ? Direction::TO : Direction::DOWNTO, stop - step
                );
            },
            "range"_a
        )
        .def_ro("left", &Range::left)
        .def_ro("right", &Range::right)
        .def_prop_ro(
            "direction", [](Range const& self) { return to_string(self.direction); }
        )
        .def("__len__", &Range::length)
        .def(
            "__contains__",
            [](Range const& self, nb::handle value) {
                auto const v = to_value(value);
                return v.has_value() && self.contains(*v);
            }
        )
        .def(
            "__iter__",
            [](Range const& self) {
                return nb::make_iterator(
                    nb::type<Range>(), "RangeIterator", self.begin(), self.end()
                );
            }
        )
        .def(
            "__reversed__",
            [](Range const& self) {
                return nb::make_iterator(
                    nb::type<Range>(), "RangeReverseIterator", self.rbegin(), self.rend()
                );
            }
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
            [](Range const& self, nb::slice const& slice) {
                auto const [start, stop, step, length] = slice.compute(self.length());
                if (step != 1 && step != -1) {
                    throw nb::value_error("step must be 1 or -1");
                }
                Range::value_type const dir = self.direction == Direction::TO ? 1 : -1;
                auto const at = [&](Range::value_type index) {
                    return self.left + (index * dir);
                };
                auto const direction =
                    step == 1 ? self.direction : self.reverse().direction;
                return Range(at(start), direction, at(stop - step));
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
               std::optional<nb::int_> const& start,
               std::optional<nb::int_> const& stop) {
                auto const offset = self.offset_of(value);
                if (!offset.has_value()) {
                    throw nb::value_error("Value not found in range");
                }
                if (start.has_value() || stop.has_value()) {
                    nb::slice const bounds(
                        start ? nb::handle(*start) : nb::none(),
                        stop ? nb::handle(*stop) : nb::none(),
                        nb::none()
                    );
                    auto const indices =
                        nb::cast<nb::tuple>(bounds.attr("indices")(self.length()));
                    auto const position = static_cast<size_t>(*offset);
                    if (position < nb::cast<size_t>(indices[0])
                        || position >= nb::cast<size_t>(indices[1]))
                    {
                        throw nb::value_error("Value not found in range");
                    }
                }
                return offset.value();
            },
            nb::arg().noconvert(),
            nb::arg().noconvert() = nb::none(),
            nb::arg().noconvert() = nb::none(),
            nb::sig(
                "def index(self, value: int, start: int | None = None, "
                "stop: int | None = None, /) -> int"
            )
        )
        .def(
            "count",
            [](Range const& self, nb::handle value) {
                auto const v = to_value(value);
                return v.has_value() && self.contains(*v) ? size_t{1} : size_t{0};
            }
        )
        .def("__copy__", [](Range const& self) { return Range(self); })
        .def(
            "__deepcopy__", [](Range const& self, nb::object const&) { return Range(self); }
        )
        .def("__reduce__", [](nb::handle_t<Range> self) {
            auto const& range = nb::cast<Range const&>(self);
            return nb::make_tuple(
                self.type(),
                nb::make_tuple(range.left, to_string(range.direction), range.right)
            );
        });
}

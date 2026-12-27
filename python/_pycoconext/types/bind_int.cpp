// Python bindings for coconext unsigned dynamic type.
#include <nanobind/make_iterator.h>
#include <nanobind/nanobind.h>
#include <nanobind/stl/string.h>  // IWYU pragma: keep

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <format>
#include <stdexcept>
#include <string>

#include <coconext/types/detail/bigint.hpp>
#include <coconext/types/detail/common_math.hpp>
#include <coconext/types/detail/concepts.hpp>
#include <coconext/types/direction.hpp>
#include <coconext/types/dyn_signed.hpp>
#include <coconext/types/logic.hpp>
#include <coconext/types/range.hpp>

#include "python_integer.hpp"

namespace nb = nanobind;
using namespace nb::literals;

using namespace coconext::types;
using namespace coconext::types::detail;
using coconext::python::bits_from_pyint;
using coconext::python::IntFit;
using coconext::python::native_from_pyint;
using coconext::python::NativeInt;
using coconext::python::pyint_from_bits;
using coconext::python::pyint_from_bits_signed;
using coconext::python::to_element;

namespace {

// Python ints, and objects with `__index__` such as NumPy integers.
nb::int_ to_pyint(nb::handle value, char const* type_error) {
    // NOLINTBEGIN(misc-include-cleaner)
    if (PyLong_Check(value.ptr())) {
        return nb::borrow<nb::int_>(value);
    }
    if (PyIndex_Check(value.ptr()) == 0) {
        throw nb::type_error(type_error);
    }
    PyObject* const index = PyNumber_Index(value.ptr());
    // NOLINTEND(misc-include-cleaner)
    if (index == nullptr) {
        throw nb::python_error();
    }
    return nb::steal<nb::int_>(index);
}

Range width_range(nb::handle width) {
    NativeInt const native =
        native_from_pyint(to_pyint(width, "Expected Range or int for parameter 'range'"));
    if (native.is_negative()) {
        throw nb::value_error("Width must not be negative");
    }
    if (native.overflow != 0) {
        throw nb::value_error("Width is too large");
    }
    return int_downto_range(static_cast<size_t>(native.value));
}

// Raises the same errors as the C++ constructors from a native integer.
template <typename Integer>
Integer integer_from_python(nb::int_ value, Range range) {
    NativeInt const native = native_from_pyint(value);
    if (native.overflow == 0) {
        return Integer(native.value, range);
    }
    constexpr bool is_signed = std::same_as<Integer, DynSigned>;
    require_downto_operands(range);
    if (range.length() == 0) {
        throw std::invalid_argument(
            is_signed ? "DynSigned(0) has no integer representation"
                      : "DynUnsigned(0) has no integer representation"
        );
    }
    constexpr auto fit = is_signed ? IntFit::SIGNED : IntFit::UNSIGNED;
    try {
        return Integer(bits_from_pyint(value, range.length(), fit, "Integer value"), range);
    } catch (nb::builtin_exception const& e) {
        throw std::overflow_error(e.what());
    }
}

}  // namespace

auto python_div = [](DynSigned const& a, DynSigned const& b) {
    if (!static_cast<bool>(b)) {
        throw std::domain_error("Division by zero");
    }

    DynSigned q = a / b;
    DynSigned r = a - (q * b);

    if (static_cast<bool>(r)) {
        if ((a < DynSigned(0, a.size())) != (b < DynSigned(0, b.size()))) {
            q -= DynSigned(1, q.size());
        }
    }
    return q;
};

auto python_imod = [](DynSigned& lhs, DynSigned const& rhs) -> DynSigned& {
    auto result = lhs.mod(rhs);
    lhs = DynSigned(DynSInt(storage(result), lhs.size()), lhs.range());
    return lhs;
};

void register_unsigned(nb::module_& m) {
    nb::class_<DynUnsigned>(m, "Unsigned")
        .def(
            "__init__",
            [](DynUnsigned* self, nb::handle value, Range range) {
                new (self) DynUnsigned(
                    integer_from_python<DynUnsigned>(
                        to_pyint(value, "Expected int for parameter 'value'"), range
                    )
                );
            },
            "value"_a,
            "range"_a,
            nb::sig("def __init__(self, value: int, range: Range) -> None")
        )
        .def(
            "__init__",
            [](DynUnsigned* self, nb::handle value, nb::handle width) {
                new (self) DynUnsigned(
                    integer_from_python<DynUnsigned>(
                        to_pyint(value, "Expected int for parameter 'value'"),
                        width_range(width)
                    )
                );
            },
            "value"_a,
            "range"_a,
            nb::sig("def __init__(self, value: int, range: int) -> None")
        )
        .def_prop_ro("range", &DynUnsigned::range)
        .def_prop_ro("left", [](DynUnsigned const& self) { return self.range().left; })
        .def_prop_ro("right", [](DynUnsigned const& self) { return self.range().right; })
        .def_prop_ro(
            "direction",
            [](DynUnsigned const& self) { return to_string(self.range().direction); }
        )
        .def(
            "__or__",
            [](DynUnsigned const& self, DynUnsigned const& other) { return self | other; }
        )
        .def(
            "__and__",
            [](DynUnsigned const& self, DynUnsigned const& other) { return self & other; }
        )
        .def(
            "__xor__",
            [](DynUnsigned const& self, DynUnsigned const& other) { return self ^ other; }
        )
        .def("__invert__", [](DynUnsigned const& self) { return ~self; })

        .def(
            "__getitem__",
            [](DynUnsigned const& self, Range::value_type index) {
                return self.index(index);
            }
        )

        .def("__neg__", [](DynUnsigned const& self) { return -self; })
        .def("__pos__", [](DynUnsigned const& self) { return +self; })

        .def(
            "__setitem__",
            [](DynUnsigned& self, Range::value_type index, nb::handle value) {
                self[index] = to_element<Bit>(value);
            }
        )

        .def(
            "__format__",
            [](DynUnsigned const& self, std::string spec) {
                if (spec.empty() || spec.back() == 'd') {
                    require_downto_operands(self.range());
                }
                auto const& val = storage(self);
                std::string str_r;

                if (spec.empty() || spec.back() == 'd') {
                    str_r = val.to_decimal_string();
                } else if (spec.back() == 'b') {
                    str_r = val.to_binary_string();
                } else if (spec.back() == 'x' || spec.back() == 'X') {
                    str_r = val.to_hexadecimal_string();
                } else if (spec.back() == 'o') {
                    str_r = val.to_octal_string();
                } else {
                    throw std::invalid_argument("Invalid format specifier for Unsigned");
                }

                return std::format("Unsigned{}{{{}}}", self.range(), str_r);
            },
            "format_spec"_a = ""
        )

        .def(
            "__eq__",
            [](DynUnsigned const& self, DynUnsigned const& other) { return self == other; },
            nb::is_operator()
        )

        .def(
            "__lt__",
            [](DynUnsigned const& self, DynUnsigned const& other) { return self < other; }
        )
        .def(
            "__gt__",
            [](DynUnsigned const& self, DynUnsigned const& other) { return self > other; }
        )
        .def(
            "__le__",
            [](DynUnsigned const& self, DynUnsigned const& other) { return self <= other; }
        )
        .def(
            "__ge__",
            [](DynUnsigned const& self, DynUnsigned const& other) { return self >= other; }
        )

        .def(
            "__lshift__",
            [](DynUnsigned const& self, size_t const& shift_amount) {
                return self << shift_amount;
            }
        )

        .def(
            "__ilshift__",
            [](DynUnsigned& self, size_t const& shift_amount) {
                return self <<= shift_amount;
            }
        )

        .def(
            "__rshift__",
            [](DynUnsigned const& self, size_t shift_amount) {
                return self >> shift_amount;
            }
        )

        .def(
            "__irshift__",
            [](DynUnsigned& self, size_t shift_amount) { return self >>= shift_amount; }
        )

        .def(
            "__int__",
            [](DynUnsigned const& self) {
                require_downto_operands(self.range());
                return pyint_from_bits(storage(self));
            }
        )

        .def("__len__", [](DynUnsigned const& self) { return self.size(); })
        .def(
            "__iter__",
            [](DynUnsigned const& self) {
                return nb::make_iterator(
                    nb::type<DynUnsigned>(), "UnsignedIterator", self.begin(), self.end()
                );
            },
            nb::keep_alive<0, 1>()
        )
        .def(
            "__reversed__",
            [](DynUnsigned const& self) {
                return nb::make_iterator(
                    nb::type<DynUnsigned>(),
                    "UnsignedReverseIterator",
                    self.rbegin(),
                    self.rend()
                );
            },
            nb::keep_alive<0, 1>()
        )
        .def("__bool__", [](DynUnsigned const& self) { return static_cast<bool>(self); })

        .def(
            "__add__",
            [](DynUnsigned const& self, DynUnsigned const& other) { return self + other; }
        )
        .def(
            "__iadd__",
            [](DynUnsigned& self, DynUnsigned const& other) { return self += other; }
        )
        .def(
            "__iadd__",
            [](DynUnsigned& self, int64_t const& other) { return self += other; }
        )
        .def(
            "__iadd__",
            [](DynUnsigned& self, DynSigned const& other) { return self += other; }
        )
        .def(
            "__mul__",
            [](DynUnsigned const& self, DynUnsigned const& other) { return self * other; }
        )
        .def(
            "__imul__",
            [](DynUnsigned& self, DynUnsigned const& other) { return self *= other; }
        )
        .def(
            "__imul__",
            [](DynUnsigned& self, int64_t const& other) { return self *= other; }
        )
        .def(
            "__imul__",
            [](DynUnsigned& self, DynSigned const& other) { return self *= other; }
        )
        .def(
            "__truediv__",
            [](DynUnsigned const& self, DynUnsigned const& other) { return self / other; }
        )
        .def(
            "__itruediv__",
            [](DynUnsigned& self, DynUnsigned const& other) { return self /= other; }
        )
        .def(
            "__itruediv__",
            [](DynUnsigned& self, int64_t const& other) { return self /= other; }
        )
        .def(
            "__itruediv__",
            [](DynUnsigned& self, DynSigned const& other) { return self /= other; }
        )
        .def(
            "__floordiv__",
            [](DynUnsigned const& self, DynUnsigned const& other) { return self / other; }
        )
        .def(
            "__ifloordiv__",
            [](DynUnsigned& self, DynUnsigned const& other) { return self /= other; }
        )
        .def(
            "__ifloordiv__",
            [](DynUnsigned& self, int64_t const& other) { return self /= other; }
        )
        .def(
            "__ifloordiv__",
            [](DynUnsigned& self, DynSigned const& other) { return self /= other; }
        )
        .def(
            "__mod__",
            [](DynUnsigned const& self, DynUnsigned const& other) { return self % other; }
        )
        .def(
            "__imod__",
            [](DynUnsigned& self, DynUnsigned const& other) { return self %= other; }
        )
        .def(
            "__imod__",
            [](DynUnsigned& self, int64_t const& other) { return self %= other; }
        )
        .def(
            "__imod__",
            [](DynUnsigned& self, DynSigned const& other) { return self %= other; }
        )
        .def(
            "__sub__",
            [](DynUnsigned const& self, DynUnsigned const& other) { return self - other; }
        )
        .def(
            "__isub__",
            [](DynUnsigned& self, DynUnsigned const& other) { return self -= other; }
        )
        .def(
            "__isub__",
            [](DynUnsigned& self, int64_t const& other) { return self -= other; }
        )
        .def("__isub__", [](DynUnsigned& self, DynSigned const& other) {
            return self -= other;
        });
}

void register_signed(nb::module_& m) {
    nb::class_<DynSigned>(m, "Signed")
        .def(
            "__init__",
            [](DynSigned* self, nb::handle value, Range range) {
                new (self) DynSigned(
                    integer_from_python<DynSigned>(
                        to_pyint(value, "Expected int for parameter 'value'"), range
                    )
                );
            },
            "value"_a,
            "range"_a,
            nb::sig("def __init__(self, value: int, range: Range) -> None")
        )
        .def(
            "__init__",
            [](DynSigned* self, nb::handle value, nb::handle width) {
                new (self) DynSigned(
                    integer_from_python<DynSigned>(
                        to_pyint(value, "Expected int for parameter 'value'"),
                        width_range(width)
                    )
                );
            },
            "value"_a,
            "range"_a,
            nb::sig("def __init__(self, value: int, range: int) -> None")
        )
        .def_prop_ro("range", &DynSigned::range)
        .def_prop_ro("left", [](DynSigned const& self) { return self.range().left; })
        .def_prop_ro("right", [](DynSigned const& self) { return self.range().right; })
        .def_prop_ro(
            "direction",
            [](DynSigned const& self) { return to_string(self.range().direction); }
        )
        .def(
            "__or__",
            [](DynSigned const& self, DynSigned const& other) { return self | other; }
        )
        .def(
            "__and__",
            [](DynSigned const& self, DynSigned const& other) { return self & other; }
        )
        .def(
            "__xor__",
            [](DynSigned const& self, DynSigned const& other) { return self ^ other; }
        )
        .def("__invert__", [](DynSigned const& self) { return ~self; })

        .def(
            "__getitem__",
            [](DynSigned const& self, Range::value_type index) { return self.index(index); }
        )

        .def("__neg__", [](DynSigned const& self) { return -self; })
        .def("__pos__", [](DynSigned const& self) { return +self; })

        .def(
            "__setitem__",
            [](DynSigned& self, Range::value_type index, nb::handle value) {
                self[index] = to_element<Bit>(value);
            }
        )

        .def(
            "__format__",
            [](DynSigned const& self, std::string spec) {
                if (spec.empty() || spec.back() == 'd') {
                    require_downto_operands(self.range());
                }
                auto const& val = storage(self);
                std::string str_r;

                if (spec.empty() || spec.back() == 'd') {
                    str_r = val.to_decimal_string(true);
                } else if (spec.back() == 'b') {
                    str_r = val.to_binary_string();
                } else if (spec.back() == 'x' || spec.back() == 'X') {
                    str_r = val.to_hexadecimal_string();
                } else if (spec.back() == 'o') {
                    str_r = val.to_octal_string();
                } else {
                    throw std::invalid_argument("Invalid format specifier for Unsigned");
                }

                return std::format("Signed{}{{{}}}", self.range(), str_r);
            },
            "format_spec"_a = ""
        )

        .def(
            "__eq__",
            [](DynSigned const& self, DynSigned const& other) { return self == other; },
            nb::is_operator()
        )

        .def(
            "__lt__",
            [](DynSigned const& self, DynSigned const& other) { return self < other; }
        )
        .def(
            "__gt__",
            [](DynSigned const& self, DynSigned const& other) { return self > other; }
        )
        .def(
            "__le__",
            [](DynSigned const& self, DynSigned const& other) { return self <= other; }
        )
        .def(
            "__ge__",
            [](DynSigned const& self, DynSigned const& other) { return self >= other; }
        )

        .def(
            "__lshift__",
            [](DynSigned const& self, size_t const& shift_amount) {
                return self << shift_amount;
            }
        )

        .def(
            "__ilshift__",
            [](DynSigned& self, size_t const& shift_amount) {
                return self <<= shift_amount;
            }
        )

        .def(
            "__rshift__",
            [](DynSigned const& self, size_t shift_amount) { return self >> shift_amount; }
        )

        .def(
            "__irshift__",
            [](DynSigned& self, size_t shift_amount) { return self >>= shift_amount; }
        )

        .def(
            "__int__",
            [](DynSigned const& self) {
                require_downto_operands(self.range());
                return pyint_from_bits_signed(storage(self));
            }
        )

        .def("__len__", [](DynSigned const& self) { return self.size(); })
        .def(
            "__iter__",
            [](DynSigned const& self) {
                return nb::make_iterator(
                    nb::type<DynSigned>(), "SignedIterator", self.begin(), self.end()
                );
            },
            nb::keep_alive<0, 1>()
        )
        .def(
            "__reversed__",
            [](DynSigned const& self) {
                return nb::make_iterator(
                    nb::type<DynSigned>(),
                    "SignedReverseIterator",
                    self.rbegin(),
                    self.rend()
                );
            },
            nb::keep_alive<0, 1>()
        )
        .def("__bool__", [](DynSigned const& self) { return static_cast<bool>(self); })

        .def(
            "__add__",
            [](DynSigned const& self, DynSigned const& other) { return self + other; }
        )
        .def(
            "__iadd__",
            [](DynSigned& self, DynUnsigned const& other) { return self += other; }
        )
        .def(
            "__iadd__", [](DynSigned& self, int64_t const& other) { return self += other; }
        )
        .def(
            "__iadd__",
            [](DynSigned& self, DynSigned const& other) { return self += other; }
        )
        .def(
            "__mul__",
            [](DynSigned const& self, DynSigned const& other) { return self * other; }
        )
        .def(
            "__imul__",
            [](DynSigned& self, DynUnsigned const& other) { return self *= other; }
        )
        .def(
            "__imul__", [](DynSigned& self, int64_t const& other) { return self *= other; }
        )
        .def(
            "__imul__",
            [](DynSigned& self, DynSigned const& other) { return self *= other; }
        )
        .def("__truediv__", python_div, nb::is_operator())
        .def(
            "__itruediv__",
            [](DynSigned& self, DynUnsigned const& other) { return self /= other; }
        )
        .def(
            "__itruediv__",
            [](DynSigned& self, int64_t const& other) { return self /= other; }
        )
        .def(
            "__itruediv__",
            [](DynSigned& self, DynSigned const& other) { return self /= other; }
        )
        .def("__floordiv__", python_div, nb::is_operator())
        .def(
            "__ifloordiv__",
            [](DynSigned& self, DynUnsigned const& other) { return self /= other; }
        )
        .def(
            "__ifloordiv__",
            [](DynSigned& self, int64_t const& other) { return self /= other; }
        )
        .def(
            "__ifloordiv__",
            [](DynSigned& self, DynSigned const& other) { return self /= other; }
        )
        .def(
            "__mod__",
            [](DynSigned const& self, DynSigned const& other) { return self.mod(other); }
        )
        .def("__imod__", python_imod)
        .def(
            "__imod__",
            [](DynSigned& self, DynUnsigned const& other) {
                return python_imod(self, +other);
            }
        )
        .def(
            "__imod__",
            [](DynSigned& self, int64_t const& other) {
                return python_imod(self, DynSigned(other, 64));
            }
        )
        .def(
            "__sub__",
            [](DynSigned const& self, DynSigned const& other) { return self - other; }
        )
        .def(
            "__isub__",
            [](DynSigned& self, DynUnsigned const& other) { return self -= other; }
        )
        .def(
            "__isub__", [](DynSigned& self, int64_t const& other) { return self -= other; }
        )
        .def("__isub__", [](DynSigned& self, DynSigned const& other) {
            return self -= other;
        });
}

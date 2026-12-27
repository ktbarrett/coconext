// Python bindings for the dynamically ranged fixed-point types.
#include <nanobind/make_iterator.h>
#include <nanobind/nanobind.h>
#include <nanobind/operators.h>
#include <nanobind/stl/pair.h>         // IWYU pragma: keep
#include <nanobind/stl/string.h>       // IWYU pragma: keep
#include <nanobind/stl/string_view.h>  // IWYU pragma: keep

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string_view>
#include <utility>

#include <coconext/types/detail/concepts.hpp>
#include <coconext/types/detail/dyn_fixed_base.hpp>
#include <coconext/types/direction.hpp>
#include <coconext/types/dyn_sfixed.hpp>
#include <coconext/types/dyn_signed.hpp>
#include <coconext/types/dyn_ufixed.hpp>
#include <coconext/types/logic.hpp>
#include <coconext/types/logic_array.hpp>
#include <coconext/types/range.hpp>
#include <coconext/types/resize_mode.hpp>

#include "python_integer.hpp"

namespace nb = nanobind;
using namespace nb::literals;
using namespace coconext::python;
using namespace coconext::types;
using namespace coconext::types::detail;

namespace {

template <DynFixedOperand Fixed>
constexpr std::string_view python_name() {
    return std::same_as<Fixed, DynSfixed> ? "Sfixed" : "Ufixed";
}

// Python ints have no declared width; give the value the smallest Signed range that holds
// it.
DynSigned pyint_as_signed(nb::int_ value) {
    size_t const width = nb::cast<size_t>(value.attr("bit_length")()) + 1;
    return DynSigned(
        DynSInt(bits_from_pyint(value, width, IntFit::SIGNED, "Integer"), width)
    );
}

template <typename Operand>
decltype(auto) fixed_operand(Operand const& value) {
    if constexpr (std::same_as<Operand, nb::int_>) {
        return integer_as_fixed(pyint_as_signed(value));
    } else if constexpr (DynIntegerOperand<Operand>) {
        return integer_as_fixed(value);
    } else {
        return value;
    }
}

template <DynFixedOperand Fixed>
DynUInt raw_bits(Fixed const& value) {
    if constexpr (std::same_as<Fixed, DynSfixed>) {
        return storage(value).logical_bits();
    } else {
        return storage(value);
    }
}

template <typename Make>
auto value_error_on_out_of_range(Make make) {
    try {
        return make();
    } catch (std::out_of_range const& e) {
        throw nb::value_error(e.what());
    }
}

// Only for range changes that keep every bit of the value.
template <DynFixedOperand Target, DynFixedOperand Source>
Target widened(Source const& value, Range range) {
    if constexpr (std::same_as<Target, Source>) {
        return value.resize(range);
    } else {
        return Target(value, range);
    }
}

template <DynFixedOperand Fixed>
void require_divisor(Fixed const& rhs) {
    dyn_fixed_detail::require_numeric_range(rhs.range());
    if (!static_cast<bool>(rhs)) {
        // NOLINTNEXTLINE(misc-include-cleaner)
        PyErr_SetString(PyExc_ZeroDivisionError, "fixed-point division by zero");
        throw nb::python_error();
    }
}

template <DynFixedOperand LHS, DynFixedOperand RHS>
auto python_modulo(LHS const& lhs, RHS const& rhs) {
    require_divisor(rhs);
    if constexpr (std::same_as<LHS, RHS>) {
        return lhs.mod(rhs);
    } else {
        return (+lhs).mod(+rhs);
    }
}

// Removing the exact modulo makes the division integral. Preserve the units bit even when
// either input has a positive right bound.
template <DynFixedOperand LHS, DynFixedOperand RHS>
auto python_divmod(LHS const& lhs, RHS const& rhs) {
    using Result = decltype(lhs / rhs);
    auto remainder = python_modulo(lhs, rhs);
    auto dividend = lhs - remainder;
    Range const dividend_range{
        dividend.range().left,
        Direction::DOWNTO,
        std::min(dividend.range().right, rhs.range().left)
    };
    auto quotient = widened<DynSfixed>(dividend, dividend_range) / rhs;
    Range const integer_range{
        std::max(quotient.range().left, Range::value_type{0}), Direction::DOWNTO, 0
    };
    return std::pair{widened<Result>(quotient, integer_range), std::move(remainder)};
}

// Same rules as the C++ compound assignment operators.
template <DynFixedOperand Fixed, DynFixedOperand Result>
Fixed& assign_wrapped(Fixed& self, Result const& result) {
    if constexpr (std::same_as<Fixed, Result>) {
        self = result.resize(self.range(), overflow_mode::wrap, round_mode::round_to_zero);
    } else if constexpr (std::same_as<Fixed, DynSfixed>) {
        self =
            (+result).resize(self.range(), overflow_mode::wrap, round_mode::round_to_zero);
    } else {
        if (storage(result).is_negative()) {
            throw std::out_of_range(
                "Compound arithmetic does not allow a negative DynUfixed result"
            );
        }
        self = DynUfixed(result, result.range())
                   .resize(self.range(), overflow_mode::wrap, round_mode::round_to_zero);
    }
    return self;
}

template <typename Fixed>
void bind_fixed(nb::module_& m) {
    constexpr std::string_view name = python_name<Fixed>();
    auto cls = nb::class_<Fixed>(m, name.data());
    cls.attr("__hash__") = nb::none();
    cls.def(nb::init<Range>(), "range"_a)
        .def(nb::init<Fixed const&>(), "value"_a)
        .def(
            "__init__",
            [](Fixed* self, nb::int_ value, Range range) {
                dyn_fixed_detail::require_numeric_range(range);
                new (self) Fixed(value_error_on_out_of_range([&] {
                    return Fixed(pyint_as_signed(value), range);
                }));
            },
            "value"_a,
            "range"_a
        )
        .def(
            "__init__",
            [](Fixed* self,
               double value,
               Range range,
               overflow_mode overflow,
               round_mode rounding) {
                new (self) Fixed(value_error_on_out_of_range([&] {
                    return Fixed(value, range, overflow, rounding);
                }));
            },
            "value"_a.noconvert(),
            "range"_a,
            nb::kw_only(),
            "overflow"_a = overflow_mode::saturate,
            "rounding"_a = round_mode::round_to_even
        )
        .def(
            "__init__",
            [](Fixed* self, BitVector value) {
                new (self) Fixed(std::move(value).template as<Fixed>());
            },
            "value"_a
        )
        .def_prop_ro("range", &Fixed::range)
        .def_prop_ro("left", [](Fixed const& self) { return self.range().left; })
        .def_prop_ro("right", [](Fixed const& self) { return self.range().right; })
        .def_prop_ro(
            "direction", [](Fixed const& self) { return to_string(self.range().direction); }
        )
        .def("__len__", &Fixed::size)
        .def("__float__", [](Fixed const& self) { return static_cast<double>(self); })
        .def(
            "__int__",
            [](Fixed const& self) {
                dyn_fixed_detail::require_numeric_range(self.range());
                nb::int_ const raw = std::same_as<Fixed, DynSfixed>
                                       ? pyint_from_bits_signed(raw_bits(self))
                                       : pyint_from_bits(raw_bits(self));
                auto const right = self.range().right;
                if (right >= 0) {
                    return nb::borrow<nb::int_>(raw << nb::int_(right));
                }
                nb::int_ const shift(dyn_fixed_detail::index_distance(0, right));
                nb::object const fraction_mask = (nb::int_(1) << shift) - nb::int_(1);
                if ((raw & fraction_mask).not_equal(nb::int_(0))) {
                    throw nb::value_error(
                        "Value has a fraction. Resize to a range with no fraction bits "
                        "first."
                    );
                }
                return nb::borrow<nb::int_>(raw >> shift);
            }
        )
        .def("__bool__", [](Fixed const& self) { return static_cast<bool>(self); })
        .def(
            "__getitem__",
            [](Fixed const& self, Range::value_type index) { return self[index]; }
        )
        .def(
            "__setitem__",
            [](Fixed& self, Range::value_type index, nb::object value) {
                self[index] = nb::cast<Bit>(nb::type<Bit>()(value));
            }
        )
        .def(
            "__iter__",
            [](Fixed const& self) {
                return nb::make_iterator(
                    nb::type<Fixed>(), "Iterator", self.begin(), self.end()
                );
            },
            nb::keep_alive<0, 1>()
        )
        .def(
            "__reversed__",
            [](Fixed const& self) {
                return nb::make_iterator(
                    nb::type<Fixed>(), "ReverseIterator", self.rbegin(), self.rend()
                );
            },
            nb::keep_alive<0, 1>()
        )
        .def("reverse", &Fixed::reverse)
        .def("and_reduce", &Fixed::and_reduce)
        .def("or_reduce", &Fixed::or_reduce)
        .def("xor_reduce", &Fixed::xor_reduce)
        .def("__copy__", [](Fixed const& self) { return Fixed(self); })
        .def("__deepcopy__", [](Fixed const& self, nb::dict) { return Fixed(self); })
        .def(+nb::self)
        .def(-nb::self)
        .def(~nb::self)
        .def(nb::self & nb::self)
        .def(nb::self | nb::self)
        .def(nb::self ^ nb::self)
        .def(nb::self << int64_t{}, nb::arg().noconvert())
        .def(nb::self >> int64_t{}, nb::arg().noconvert())
        .def(
            nb::self <<= int64_t{}, nb::arg().noconvert(), nb::rv_policy::reference_internal
        )
        .def(
            nb::self >>= int64_t{}, nb::arg().noconvert(), nb::rv_policy::reference_internal
        )
        .def(
            "__eq__",
            [](Fixed const& a, Fixed const& b) { return a == b; },
            nb::is_operator()
        )
        .def(
            "__lt__",
            [](Fixed const& a, Fixed const& b) { return a < b; },
            nb::is_operator()
        )
        .def(
            "__le__",
            [](Fixed const& a, Fixed const& b) { return a <= b; },
            nb::is_operator()
        )
        .def(
            "__gt__",
            [](Fixed const& a, Fixed const& b) { return a > b; },
            nb::is_operator()
        )
        .def(
            "__ge__",
            [](Fixed const& a, Fixed const& b) { return a >= b; },
            nb::is_operator()
        )
        .def(
            "resize",
            [](
                Fixed const& self, Range range, overflow_mode overflow, round_mode rounding
            ) { return self.resize(range, overflow, rounding); },
            "range"_a,
            nb::kw_only(),
            "overflow"_a = overflow_mode::saturate,
            "rounding"_a = round_mode::round_to_even
        )
        .def(
            "divide",
            &Fixed::divide,
            "other"_a,
            nb::kw_only(),
            "rounding"_a = round_mode::round_to_even,
            "guard_bits"_a = fixed_guard_bits
        )
        .def(
            "reciprocal",
            &Fixed::reciprocal,
            nb::kw_only(),
            "rounding"_a = round_mode::round_to_even,
            "guard_bits"_a = fixed_guard_bits
        )
        .def(
            "rem",
            &Fixed::rem,
            "other"_a,
            nb::kw_only(),
            "rounding"_a = round_mode::round_to_even,
            "guard_bits"_a = fixed_guard_bits
        )
        .def(
            "remainder",
            &Fixed::remainder,
            "other"_a,
            nb::kw_only(),
            "rounding"_a = round_mode::round_to_even,
            "guard_bits"_a = fixed_guard_bits
        )
        .def(
            "divrem",
            &Fixed::divrem,
            "other"_a,
            nb::kw_only(),
            "rounding"_a = round_mode::round_to_even,
            "guard_bits"_a = fixed_guard_bits
        );

    if constexpr (std::same_as<Fixed, DynSfixed>) {
        cls.def("__abs__", &Fixed::abs)
            .def(
                "mod",
                &Fixed::mod,
                "other"_a,
                nb::kw_only(),
                "overflow"_a = overflow_mode::saturate,
                "rounding"_a = round_mode::round_to_even,
                "guard_bits"_a = fixed_guard_bits
            )
            .def(
                "modulo",
                &Fixed::modulo,
                "other"_a,
                nb::kw_only(),
                "overflow"_a = overflow_mode::saturate,
                "rounding"_a = round_mode::round_to_even,
                "guard_bits"_a = fixed_guard_bits
            )
            .def(
                "divmod",
                &Fixed::divmod,
                "other"_a,
                nb::kw_only(),
                "overflow"_a = overflow_mode::saturate,
                "rounding"_a = round_mode::round_to_even,
                "guard_bits"_a = fixed_guard_bits
            );
    } else {
        cls.def("__abs__", [](Fixed const& self) { return Fixed(self); })
            .def(
                "mod",
                &Fixed::mod,
                "other"_a,
                nb::kw_only(),
                "rounding"_a = round_mode::round_to_even,
                "guard_bits"_a = fixed_guard_bits
            )
            .def(
                "modulo",
                &Fixed::modulo,
                "other"_a,
                nb::kw_only(),
                "rounding"_a = round_mode::round_to_even,
                "guard_bits"_a = fixed_guard_bits
            )
            .def(
                "divmod",
                &Fixed::divmod,
                "other"_a,
                nb::kw_only(),
                "rounding"_a = round_mode::round_to_even,
                "guard_bits"_a = fixed_guard_bits
            );
    }

    auto compound_arithmetic = [&]<typename Operand>() {
        cls.def(
               "__iadd__",
               [](Fixed& a, Operand const& b) -> Fixed& { return a += fixed_operand(b); },
               nb::is_operator(),
               nb::rv_policy::reference_internal
        )
            .def(
                "__isub__",
                [](Fixed& a, Operand const& b) -> Fixed& { return a -= fixed_operand(b); },
                nb::is_operator(),
                nb::rv_policy::reference_internal
            )
            .def(
                "__imul__",
                [](Fixed& a, Operand const& b) -> Fixed& { return a *= fixed_operand(b); },
                nb::is_operator(),
                nb::rv_policy::reference_internal
            )
            .def(
                "__itruediv__",
                [](Fixed& a, Operand const& b) -> Fixed& {
                    auto const& rhs = fixed_operand(b);
                    require_divisor(rhs);
                    return a /= rhs;
                },
                nb::is_operator(),
                nb::rv_policy::reference_internal
            )
            .def(
                "__imod__",
                [](Fixed& a, Operand const& b) -> Fixed& {
                    return assign_wrapped(a, python_modulo(a, fixed_operand(b)));
                },
                nb::is_operator(),
                nb::rv_policy::reference_internal
            )
            .def(
                "__ifloordiv__",
                [](Fixed& a, Operand const& b) -> Fixed& {
                    return assign_wrapped(a, python_divmod(a, fixed_operand(b)).first);
                },
                nb::is_operator(),
                nb::rv_policy::reference_internal
            );
    };
    auto arithmetic = [&]<typename Operand>() {
        compound_arithmetic.template operator()<Operand>();
        cls.def(
               "__add__",
               [](Fixed const& a, Operand const& b) { return a + fixed_operand(b); },
               nb::is_operator()
        )
            .def(
                "__sub__",
                [](Fixed const& a, Operand const& b) { return a - fixed_operand(b); },
                nb::is_operator()
            )
            .def(
                "__mul__",
                [](Fixed const& a, Operand const& b) { return a * fixed_operand(b); },
                nb::is_operator()
            )
            .def(
                "__truediv__",
                [](Fixed const& a, Operand const& b) {
                    auto const& rhs = fixed_operand(b);
                    require_divisor(rhs);
                    return a / rhs;
                },
                nb::is_operator()
            )
            .def(
                "__mod__",
                [](Fixed const& a, Operand const& b) {
                    return python_modulo(a, fixed_operand(b));
                },
                nb::is_operator()
            )
            .def(
                "__floordiv__",
                [](Fixed const& a, Operand const& b) {
                    return python_divmod(a, fixed_operand(b)).first;
                },
                nb::is_operator()
            )
            .def(
                "__divmod__",
                [](Fixed const& a, Operand const& b) {
                    return python_divmod(a, fixed_operand(b));
                },
                nb::is_operator()
            );
        if constexpr (!DynFixedOperand<Operand>) {
            cls.def(
                   "__radd__",
                   [](Fixed const& a, Operand const& b) { return fixed_operand(b) + a; },
                   nb::is_operator()
            )
                .def(
                    "__rsub__",
                    [](Fixed const& a, Operand const& b) { return fixed_operand(b) - a; },
                    nb::is_operator()
                )
                .def(
                    "__rmul__",
                    [](Fixed const& a, Operand const& b) { return fixed_operand(b) * a; },
                    nb::is_operator()
                )
                .def(
                    "__rtruediv__",
                    [](Fixed const& a, Operand const& b) {
                        require_divisor(a);
                        return fixed_operand(b) / a;
                    },
                    nb::is_operator()
                )
                .def(
                    "__rmod__",
                    [](Fixed const& a, Operand const& b) {
                        return python_modulo(fixed_operand(b), a);
                    },
                    nb::is_operator()
                )
                .def(
                    "__rfloordiv__",
                    [](Fixed const& a, Operand const& b) {
                        return python_divmod(fixed_operand(b), a).first;
                    },
                    nb::is_operator()
                )
                .def(
                    "__rdivmod__",
                    [](Fixed const& a, Operand const& b) {
                        return python_divmod(fixed_operand(b), a);
                    },
                    nb::is_operator()
                );
        }
    };
    arithmetic.template operator()<DynSfixed>();
    arithmetic.template operator()<DynUfixed>();
    arithmetic.template operator()<DynSigned>();
    arithmetic.template operator()<DynUnsigned>();
    arithmetic.template operator()<nb::int_>();
}

}  // namespace

void register_fixed(nb::module_& m) {
    nb::enum_<overflow_mode>(m, "OverflowMode")
        .value("WRAP", overflow_mode::wrap)
        .value("SATURATE", overflow_mode::saturate);
    nb::enum_<round_mode>(m, "RoundMode")
        .value("TRUNCATE", round_mode::truncate)
        .value("ROUND", round_mode::round)
        .value("ROUND_TO_EVEN", round_mode::round_to_even)
        .value("ROUND_TO_ZERO", round_mode::round_to_zero)
        .value("ROUND_TO_POS", round_mode::round_to_pos);

    bind_fixed<DynSfixed>(m);
    bind_fixed<DynUfixed>(m);
}

// NOLINTBEGIN(misc-include-cleaner)
#include <nanobind/make_iterator.h>
#include <nanobind/nanobind.h>
#include <nanobind/stl/optional.h>
#include <nanobind/stl/string.h>
#include <nanobind/stl/string_view.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <format>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include <coconext/types/direction.hpp>
#include <coconext/types/dyn_signed.hpp>
#include <coconext/types/logic.hpp>
#include <coconext/types/logic_array.hpp>
#include <coconext/types/range.hpp>

#include "common.hpp"

namespace nb = nanobind;
using namespace nb::literals;

using namespace coconext::types;
using namespace coconext::types::detail;
using pycoconext::range_repr;
using pycoconext::resolve_compat;
using pycoconext::to_resolve_method;

namespace {

template <typename VectorT>
constexpr bool is_logic_vector = std::is_same_v<VectorT, LogicVector>;

template <typename VectorT>
constexpr char const* py_name() {
    return is_logic_vector<VectorT> ? "LogicArray" : "BitArray";
}

// The optional `range` arg: a Range, an int (length, DOWNTO), or None.
std::optional<Range> parse_range_arg(nb::handle range_obj) {
    if (range_obj.is_none()) {
        return std::nullopt;
    }
    if (nb::isinstance<Range>(range_obj)) {
        return nb::cast<Range>(range_obj);
    }
    // TODO add C++ constructors that take a length in place of a Range.
    if (nb::isinstance<nb::int_>(range_obj)) {
        auto const n = nb::cast<int64_t>(range_obj);
        if (n < 0) {
            throw nb::value_error("range length must be non-negative");
        }
        return logic_downto_range(static_cast<size_t>(n));
    }
    throw nb::type_error("Expected Range or int for parameter 'range'");
}

Range required_range_arg(nb::handle range_obj) {
    auto range = parse_range_arg(range_obj);
    if (!range.has_value()) {
        throw nb::type_error("Missing required arguments: 'range'");
    }
    return *range;
}

// Construct the element through its Python class, so that Python values convert the same
// way as in `Logic(value)`.
template <typename Elem>
Elem to_element(nb::handle value) {
    Elem elem;
    if (nb::try_cast(value, elem)) {
        return elem;
    }
    return nb::cast<Elem>(nb::type<Elem>()(value));
}

// cocotb compares elements with `==`, which is False for values that do not convert.
template <typename Elem>
std::optional<Elem> try_element(nb::handle value) {
    try {
        return to_element<Elem>(value);
    } catch (nb::python_error const&) {
        return std::nullopt;
    }
}

// -- Python int <-> bit patterns ----------------------------------------------

enum class IntFit {
    UNSIGNED,
    SIGNED,
    EITHER,
    WRAP
};

IntFit parse_on_overflow(std::string_view on_overflow, IntFit strict) {
    if (on_overflow == "error") {
        return strict;
    }
    if (on_overflow == "wrap") {
        return IntFit::WRAP;
    }
    throw nb::value_error("Invalid value for on_overflow. Expected 'error' or 'wrap'.");
}

// Two's-complement pattern of a Python int in `width` bits. The range check runs on the
// Python int, so the value can be wider than any native type.
DynUInt bits_from_pyint(nb::handle value, size_t width, IntFit fit, std::string_view what) {
    nb::object v = nb::borrow(value);
    if (width == 0) {
        throw nb::value_error(std::format("{} will not fit in a null range", what).c_str());
    }
    nb::object const modulus = nb::int_(1) << nb::int_(width);
    if (fit != IntFit::WRAP) {
        nb::object const half = modulus >> nb::int_(1);
        nb::object lo = -half;
        nb::object hi = modulus;
        if (fit == IntFit::UNSIGNED) {
            lo = nb::int_(0);
        } else if (fit == IntFit::SIGNED) {
            hi = half;
        }
        if (v < lo || v >= hi) {
            throw nb::value_error(
                std::format(
                    "{} {} will not fit in {} bits",
                    what,
                    nb::cast<std::string_view>(nb::repr(v)),
                    width
                )
                    .c_str()
            );
        }
    }
    nb::object const bits = v & (modulus - nb::int_(1));
    if (width <= 64) {
        return DynUInt(nb::cast<uint64_t>(bits), width);
    }
    // PyNumber_ToBase gives a "0x" prefix, which the DynUInt parser requires for
    // hexadecimal.
    nb::str hex = nb::steal<nb::str>(PyNumber_ToBase(bits.ptr(), 16));
    if (!hex.is_valid()) {
        throw nb::python_error();
    }
    return DynUInt(nb::cast<std::string_view>(hex), width);
}

nb::int_ pyint_from_bits(DynUInt const& bits) {
    if (bits.size() <= 64) {
        return nb::int_(bits.to_native_integer<uint64_t>());
    }
    std::string const hex = bits.to_hexadecimal_string();
    PyObject* result = PyLong_FromString(hex.c_str(), nullptr, 16);
    if (result == nullptr) {
        throw nb::python_error();
    }
    return nb::steal<nb::int_>(result);
}

nb::int_ pyint_from_bits_signed(DynUInt const& bits) {
    size_t const width = bits.size();
    if (width <= 64) {
        return nb::int_(DynSInt(bits, width).to_native_integer<int64_t>());
    }
    nb::int_ value = pyint_from_bits(bits);
    if (bits.get_bit(width - 1)) {
        return nb::borrow<nb::int_>(value - (nb::int_(1) << nb::int_(width)));
    }
    return value;
}

template <typename VectorT>
VectorT vector_from_bits(DynUInt&& bits, Range range) {
    if constexpr (is_logic_vector<VectorT>) {
        return LogicVector(BitVector(std::move(bits), range), range);
    } else {
        return BitVector(std::move(bits), range);
    }
}

// Resolved bit pattern, or nullopt when the vector holds values other than 0, 1, L, and H.
template <typename VectorT>
std::optional<DynUInt> bits_of(VectorT const& self) {
    if constexpr (is_logic_vector<VectorT>) {
        auto resolved = self.resolve();
        if (!resolved.has_value()) {
            return std::nullopt;
        }
        return storage(std::move(*resolved));
    } else {
        return storage(self);
    }
}

template <typename VectorT>
DynUInt checked_bits(VectorT const& self) {
    if (self.size() == 0) {
        throw nb::value_error("Cannot convert null vector to integer");
    }
    auto bits = bits_of(self);
    if (!bits.has_value()) {
        throw nb::value_error(
            std::format(
                "Can't convert {} to int: it contains non-0/1 values", py_name<VectorT>()
            )
                .c_str()
        );
    }
    return std::move(*bits);
}

template <typename VectorT>
nb::int_ to_unsigned(VectorT const& self) {
    return pyint_from_bits(checked_bits(self));
}

template <typename VectorT>
nb::int_ to_signed(VectorT const& self) {
    return pyint_from_bits_signed(checked_bits(self));
}

// -- Construction ----------------------------------------------------------------

template <typename VectorT>
VectorT make_vector(nb::handle value, std::optional<Range> range) {
    using Elem = typename VectorT::value_type;
    if (nb::isinstance<nb::str>(value)) {
        // TODO support '_' separators in the C++ string constructors and remove this.
        std::string literal(nb::cast<std::string_view>(value));
        std::erase(literal, '_');
        return VectorT(
            std::string_view(literal), range.value_or(logic_downto_range(literal.size()))
        );
    }
    if (nb::isinstance<nb::int_>(value)) {
        if (!range.has_value()) {
            throw nb::type_error("Missing required arguments: 'range'");
        }
        return vector_from_bits<VectorT>(
            bits_from_pyint(value, range->length(), IntFit::EITHER, "Value"), *range
        );
    }
    if (nb::isinstance<VectorT>(value)) {
        auto const& other = nb::cast<VectorT const&>(value);
        return VectorT(other, range.value_or(other.range()));
    }
    if (nb::isinstance<nb::iterable>(value)) {
        std::vector<Elem> items;
        for (nb::handle item : nb::borrow<nb::iterable>(value)) {
            items.push_back(to_element<Elem>(item));
        }
        return VectorT(items, range.value_or(logic_downto_range(items.size())));
    }
    throw nb::type_error(
        std::format("Unsupported type for {} construction", py_name<VectorT>()).c_str()
    );
}

// -- Indexing --------------------------------------------------------------------

// cocotb rules: both bounds must be indexes of the array, and the slice must have the
// direction of the array.
Range logic_array_slice(Range const& r, nb::handle slice) {
    if (!slice.attr("step").is_none()) {
        throw nb::index_error("do not specify step");
    }
    nb::object const start = slice.attr("start");
    nb::object const stop = slice.attr("stop");
    auto const left = start.is_none() ? r.left : nb::cast<Range::value_type>(start);
    auto const right = stop.is_none() ? r.right : nb::cast<Range::value_type>(stop);
    auto const left_offset = r.offset_of(left);
    auto const right_offset = r.offset_of(right);
    if (!left_offset.has_value() || !right_offset.has_value()) {
        throw nb::index_error(
            std::format("index {} out of range", left_offset ? right : left).c_str()
        );
    }
    if (*left_offset > *right_offset) {
        throw nb::index_error(
            std::format(
                "slice [{}:{}] direction does not match array direction [{}:{}]",
                left,
                right,
                r.left,
                r.right
            )
                .c_str()
        );
    }
    return Range{left, r.direction, right};
}

// C++ rules: the C++ slice operator checks that the result is a subsequence.
Range bit_array_slice(Range const& r, nb::handle slice) {
    if (!slice.attr("step").is_none()) {
        throw nb::index_error("do not specify step");
    }
    nb::object const start = slice.attr("start");
    nb::object const stop = slice.attr("stop");
    return Range{
        start.is_none() ? r.left : nb::cast<Range::value_type>(start),
        r.direction,
        stop.is_none() ? r.right : nb::cast<Range::value_type>(stop)
    };
}

// -- Comparison ------------------------------------------------------------------

// Equality compares the values only, not the ranges.
template <typename VectorT>
bool values_equal(VectorT const& a, VectorT const& b) {
    return a.size() == b.size() && std::ranges::equal(a, b);
}

template <typename VectorT>
nb::object array_eq(VectorT const& self, nb::handle other) {
    if (nb::isinstance<nb::int_>(other)) {
        if (self.size() == 0) {
            return nb::cast(false);
        }
        auto const bits = bits_of(self);
        if (!bits.has_value()) {
            return nb::cast(false);
        }
        nb::int_ const mine =
            other < nb::int_(0) ? pyint_from_bits_signed(*bits) : pyint_from_bits(*bits);
        return nb::cast(mine.equal(other));
    }
    if (nb::isinstance<nb::str>(other)) {
        std::string upper(nb::cast<std::string_view>(other));
        std::ranges::transform(upper, upper.begin(), [](unsigned char c) {
            return static_cast<char>(std::toupper(c));
        });
        return nb::cast(to_string(self) == upper);
    }
    if (nb::isinstance<VectorT>(other)) {
        return nb::cast(values_equal(self, nb::cast<VectorT const&>(other)));
    }
    if (nb::isinstance<nb::list>(other) || nb::isinstance<nb::tuple>(other)) {
        try {
            return nb::cast(values_equal(self, make_vector<VectorT>(other, std::nullopt)));
        } catch (nb::python_error const& e) {
            if (e.matches(PyExc_ValueError)) {
                return nb::cast(false);
            }
            if (e.matches(PyExc_TypeError)) {
                return nb::borrow(nb::not_implemented());
            }
            throw;
        }
    }
    return nb::borrow(nb::not_implemented());
}

// Mirrors cocotb's LogicArray.__format__: pad to the width of the array, then let Python
// apply the alternate form and digit grouping.
template <typename VectorT>
std::string format_vector(VectorT const& self, std::string_view spec) {
    if (spec.empty()) {
        return to_string(self);
    }
    std::string alternate;
    size_t base_len = 0;
    if (spec.starts_with('#')) {
        alternate = "#";
        spec.remove_prefix(1);
        base_len = 2;
    }
    std::string grouping;
    if (spec.starts_with('_') || spec.starts_with(',')) {
        grouping = spec.front();
        spec.remove_prefix(1);
    }
    if (spec != "b" && spec != "x" && spec != "X" && spec != "d" && spec != "o") {
        throw nb::value_error(
            std::format("Unsupported format specifier: '{}'", spec).c_str()
        );
    }
    nb::int_ const value = to_unsigned(self);
    size_t const n = self.size();
    size_t length = 0;
    std::string prefix;
    if (spec == "b") {
        length = n + (grouping.empty() ? 0 : (n - 1) / 4) + base_len;
    } else if (spec == "d") {
        length = (n + 9) / 10;
        length += (grouping.empty() ? 0 : (length - 1) / 3) + base_len;
        if (!alternate.empty()) {
            prefix = "0d";
            alternate.clear();
        }
    } else if (spec == "o") {
        length = (n + 2) / 3 + base_len;
        length += grouping.empty() ? 0 : (length - 1) / 4;
    } else {
        length = (n + 3) / 4;
        length += (grouping.empty() ? 0 : (length - 1) / 4) + base_len;
    }
    std::string const py_spec = std::format("{}0{}{}{}", alternate, length, grouping, spec);
    nb::str out =
        nb::steal<nb::str>(PyObject_Format(value.ptr(), nb::str(py_spec.c_str()).ptr()));
    if (!out.is_valid()) {
        throw nb::python_error();
    }
    return prefix + nb::cast<std::string>(out);
}

template <typename It>
nb::typed<nb::iterator, std::iter_value_t<It>> iterate_elements(It first, It last) {
    using Elem = std::iter_value_t<It>;
    nb::list items;
    for (; first != last; ++first) {
        items.append(Elem(*first));
    }
    return nb::borrow<nb::typed<nb::iterator, Elem>>(nb::iter(items));
}

// cocotb semantics: start and stop are indexes of the array, and stop is included.
template <typename VectorT>
Range::value_type index_in(
    VectorT const& self,
    nb::handle value,
    std::optional<Range::value_type> start,
    std::optional<Range::value_type> stop
) {
    auto const& r = self.range();
    auto const elem = try_element<typename VectorT::value_type>(value);
    for (auto idx : Range{start.value_or(r.left), r.direction, stop.value_or(r.right)}) {
        if (elem == self[idx]) {
            return idx;
        }
    }
    throw nb::value_error(
        std::format("{} not in array", nb::cast<std::string_view>(nb::repr(value))).c_str()
    );
}

}  // namespace

void register_logic_array(nb::module_& m) {
    // -- LogicArray ----------------------------------------------------------

    nb::class_<LogicVector> logic_array(m, "LogicArray");
    logic_array
        .def(
            "__init__",
            [](LogicVector* self, nb::handle value, nb::handle range) {
                new (self)
                    LogicVector(make_vector<LogicVector>(value, parse_range_arg(range)));
            },
            "value"_a,
            "range"_a = nb::none()
        )
        .def_static(
            "from_unsigned",
            [](nb::int_ const& value, nb::handle range_obj, std::string_view on_overflow) {
                Range const range = required_range_arg(range_obj);
                IntFit const fit = parse_on_overflow(on_overflow, IntFit::UNSIGNED);
                if (value < nb::int_(0)) {
                    throw nb::value_error("Expected unsigned integer, got negative value");
                }
                return vector_from_bits<LogicVector>(
                    bits_from_pyint(value, range.length(), fit, "Unsigned integer"), range
                );
            },
            "value"_a,
            "range"_a,
            nb::kw_only(),
            "on_overflow"_a = "error"
        )
        .def_static(
            "from_signed",
            [](nb::int_ const& value, nb::handle range_obj, std::string_view on_overflow) {
                Range const range = required_range_arg(range_obj);
                IntFit const fit = parse_on_overflow(on_overflow, IntFit::SIGNED);
                return vector_from_bits<LogicVector>(
                    bits_from_pyint(value, range.length(), fit, "Signed integer"), range
                );
            },
            "value"_a,
            "range"_a,
            nb::kw_only(),
            "on_overflow"_a = "error"
        )
        .def_static(
            "from_bytes",
            [](nb::handle value, nb::handle range_obj, std::string_view byteorder) {
                size_t const width = nb::len(value) * 8;
                Range const range =
                    parse_range_arg(range_obj).value_or(logic_downto_range(width));
                if (range.length() != width) {
                    throw nb::value_error("Range must be exactly equal to bytes width");
                }
                nb::handle const int_type(reinterpret_cast<PyObject*>(&PyLong_Type));
                nb::object const as_int = int_type.attr("from_bytes")(
                    value, nb::str(byteorder.data(), byteorder.size())
                );
                return vector_from_bits<LogicVector>(
                    bits_from_pyint(as_int, width, IntFit::WRAP, "Bytes"), range
                );
            },
            "value"_a,
            "range"_a = nb::none(),
            nb::kw_only(),
            "byteorder"_a
        )

        // -- to conversions -----
        .def("to_unsigned", &to_unsigned<LogicVector>)
        .def("to_signed", &to_signed<LogicVector>)
        .def(
            "to_bytes",
            [](LogicVector const& self, std::string_view byteorder) {
                return nb::cast<nb::bytes>(to_unsigned(self).attr("to_bytes")(
                    (self.size() + 7) / 8, nb::str(byteorder.data(), byteorder.size())
                ));
            },
            nb::kw_only(),
            "byteorder"_a
        )

        // -- range / left / direction / right / is_resolvable ---------------
        .def_prop_rw(
            "range",
            [](LogicVector const& self) { return self.range(); },
            [](LogicVector& self, Range const& new_range) {
                if (new_range.length() != self.size()) {
                    throw nb::value_error(
                        std::format(
                            "{} not the same length as old range: {}",
                            range_repr(new_range),
                            range_repr(self.range())
                        )
                            .c_str()
                    );
                }
                self = LogicVector(self, new_range);
            }
        )
        .def_prop_ro("left", [](LogicVector const& self) { return self.range().left; })
        .def_prop_ro("right", [](LogicVector const& self) { return self.range().right; })
        .def_prop_ro(
            "direction",
            [](LogicVector const& self) { return to_string(self.range().direction); }
        )
        .def_prop_ro(
            "is_resolvable",
            [](LogicVector const& self) { return self.resolve().has_value(); }
        )

        // -- Container protocol ---------------------------------------------
        .def("__len__", [](LogicVector const& self) { return self.size(); })
        // The iterators own the elements, because the range setter replaces the element
        // storage.
        .def(
            "__iter__",
            [](LogicVector const& self) {
                return iterate_elements(self.begin(), self.end());
            }
        )
        .def(
            "__reversed__",
            [](LogicVector const& self) {
                return iterate_elements(self.rbegin(), self.rend());
            }
        )
        .def(
            "__contains__",
            [](LogicVector const& self, nb::handle value) {
                auto const elem = try_element<Logic>(value);
                return elem.has_value() && self.index_of(*elem).has_value();
            }
        )

        // -- Indexing -------------------------------------------------------
        .def(
            "__getitem__",
            [](LogicVector const& self, Range::value_type idx) { return self[idx]; },
            nb::arg().noconvert()
        )
        .def(
            "__getitem__",
            [](LogicVector const& self, nb::slice slice) {
                Range const sub = logic_array_slice(self.range(), slice);
                return LogicVector(self[sub], sub);
            }
        )
        .def(
            "__setitem__",
            [](LogicVector& self, Range::value_type idx, nb::handle value) {
                self[idx] = to_element<Logic>(value);
            },
            nb::arg().noconvert(),
            nb::arg()
        )
        .def(
            "__setitem__",
            [](LogicVector& self, nb::slice slice, nb::handle value) {
                Range const sub = logic_array_slice(self.range(), slice);
                self[sub] =
                    make_vector<LogicVector>(value, logic_downto_range(sub.length()));
            }
        )

        // -- list-like search methods ---------------------------------------
        .def(
            "index",
            &index_in<LogicVector>,
            "value"_a,
            "start"_a = nb::none(),
            "stop"_a = nb::none()
        )
        .def(
            "count",
            [](LogicVector const& self, nb::handle value) {
                auto const elem = try_element<Logic>(value);
                return elem.has_value() ? std::ranges::count(self, *elem) : 0;
            }
        )

        // -- Bitwise --------------------------------------------------------
        .def(
            "__and__",
            [](LogicVector const& a, LogicVector const& b) { return a & b; },
            nb::is_operator()
        )
        .def(
            "__or__",
            [](LogicVector const& a, LogicVector const& b) { return a | b; },
            nb::is_operator()
        )
        .def(
            "__xor__",
            [](LogicVector const& a, LogicVector const& b) { return a ^ b; },
            nb::is_operator()
        )
        .def(
            "__invert__", [](LogicVector const& a) { return ~a; }, nb::is_operator()
        )

        // -- Comparison -----------------------------------------------------
        .def(
            "__eq__",
            [](LogicVector const& self, nb::handle other) {
                return nb::borrow<nb::typed<nb::object, bool>>(array_eq(self, other));
            },
            nb::is_operator()
        )

        // -- Resolution -----------------------------------------------------
        .def(
            "resolve",
            [](LogicVector const& self, std::string_view resolver) {
                auto const method = to_resolve_method(resolver);
                LogicVector resolved(self.range());
                std::ranges::transform(self, resolved.begin(), [method](Logic v) {
                    return resolve_compat(v, method);
                });
                return resolved;
            },
            "resolver"_a
        )

        // -- Special methods ------------------------------------------------
        .def("__str__", [](LogicVector const& self) { return to_string(self); })
        .def("__int__", &to_unsigned<LogicVector>)
        .def(
            "__bool__",
            [](LogicVector const& self) {
                return self.size() != 0 && checked_bits(self).popcount() != 0;
            }
        )
        .def("__index__", &to_unsigned<LogicVector>)
        .def(
            "__repr__",
            [](LogicVector const& self) {
                return std::format(
                    "LogicArray('{}', {})", to_string(self), range_repr(self.range())
                );
            }
        )
        .def("__format__", &format_vector<LogicVector>)
        // TODO this should be implemented
        .def(
            "__copy__",
            [](LogicVector const&) -> LogicVector {
                PyErr_SetString(
                    PyExc_NotImplementedError, "copy.copy on LogicArray is not supported"
                );
                throw nb::python_error();
            }
        )
        .def("__deepcopy__", [](LogicVector const& self, nb::dict /* memo */) {
            return LogicVector(self);
        });
    logic_array.attr("__hash__") = nb::none();

    // -- BitArray ------------------------------------------------------------

    nb::class_<BitVector> bit_array(m, "BitArray");
    bit_array
        .def(
            "__init__",
            [](BitVector* self, nb::handle value, nb::handle range) {
                new (self) BitVector(make_vector<BitVector>(value, parse_range_arg(range)));
            },
            "value"_a,
            "range"_a = nb::none()
        )
        .def_prop_ro("range", [](BitVector const& self) { return self.range(); })
        .def_prop_ro("left", [](BitVector const& self) { return self.range().left; })
        .def_prop_ro("right", [](BitVector const& self) { return self.range().right; })
        .def_prop_ro(
            "direction",
            [](BitVector const& self) { return to_string(self.range().direction); }
        )
        .def("__len__", [](BitVector const& self) { return self.size(); })
        .def(
            "__iter__",
            [](BitVector const& self) {
                return nb::make_iterator(
                    nb::type<BitVector>(), "BitArrayIterator", self.begin(), self.end()
                );
            },
            nb::keep_alive<0, 1>()
        )
        .def(
            "__reversed__",
            [](BitVector const& self) {
                return nb::make_iterator(
                    nb::type<BitVector>(),
                    "BitArrayReverseIterator",
                    self.rbegin(),
                    self.rend()
                );
            },
            nb::keep_alive<0, 1>()
        )
        .def(
            "__contains__",
            [](BitVector const& self, Bit const& v) { return self.index_of(v).has_value(); }
        )
        .def(
            "__getitem__",
            [](BitVector const& self, Range::value_type idx) { return self[idx]; },
            nb::arg().noconvert()
        )
        .def(
            "__getitem__",
            [](BitVector const& self, nb::slice slice) {
                Range const sub = bit_array_slice(self.range(), slice);
                return BitVector(self[sub], sub);
            }
        )
        .def(
            "__setitem__",
            [](BitVector& self, Range::value_type idx, nb::handle value) {
                self[idx] = to_element<Bit>(value);
            },
            nb::arg().noconvert(),
            nb::arg()
        )
        .def(
            "__setitem__",
            [](BitVector& self, nb::slice slice, nb::handle value) {
                Range const sub = bit_array_slice(self.range(), slice);
                self[sub] = make_vector<BitVector>(value, logic_downto_range(sub.length()));
            }
        )
        .def(
            "index",
            &index_in<BitVector>,
            "value"_a,
            "start"_a = nb::none(),
            "stop"_a = nb::none()
        )
        .def(
            "count",
            [](BitVector const& self, Bit const& v) { return std::ranges::count(self, v); }
        )
        .def(
            "__and__",
            [](BitVector const& a, BitVector const& b) { return a & b; },
            nb::is_operator()
        )
        .def(
            "__or__",
            [](BitVector const& a, BitVector const& b) { return a | b; },
            nb::is_operator()
        )
        .def(
            "__xor__",
            [](BitVector const& a, BitVector const& b) { return a ^ b; },
            nb::is_operator()
        )
        .def(
            "__invert__", [](BitVector const& a) { return ~a; }, nb::is_operator()
        )
        .def(
            "__eq__",
            [](BitVector const& self, nb::handle other) {
                return nb::borrow<nb::typed<nb::object, bool>>(array_eq(self, other));
            },
            nb::is_operator()
        )
        .def(
            "resolve",
            [](BitVector const& self, std::string_view resolver) {
                static_cast<void>(to_resolve_method(resolver));
                return self;
            },
            "resolver"_a
        )
        .def("__str__", [](BitVector const& self) { return to_string(self); })
        .def(
            "__repr__",
            [](BitVector const& self) {
                return std::format(
                    "BitArray('{}', {})", to_string(self), range_repr(self.range())
                );
            }
        )
        .def("__format__", &format_vector<BitVector>)
        .def("__copy__", [](BitVector const& self) { return BitVector(self); })
        .def("__deepcopy__", [](BitVector const& self, nb::dict /* memo */) {
            return BitVector(self);
        });
    bit_array.attr("__hash__") = nb::none();
}

// NOLINTEND(misc-include-cleaner)

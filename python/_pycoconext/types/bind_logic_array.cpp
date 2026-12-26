// NOLINTBEGIN(misc-include-cleaner)
#include <nanobind/make_iterator.h>
#include <nanobind/nanobind.h>
#include <nanobind/stl/optional.h>
#include <nanobind/stl/string.h>
#include <nanobind/stl/string_view.h>

#include <algorithm>
#include <cctype>
#include <cmath>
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
        auto const literal = nb::cast<std::string_view>(value);
        return range.has_value() ? VectorT(literal, *range) : VectorT(literal);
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

// Strip '_' and uppercase a string literal value (cocotb convention).
std::string normalize_logic_string(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        if (c != '_') {
            out += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        }
    }
    return out;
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
        length = static_cast<size_t>(static_cast<double>(n) * std::log10(2.0)) + 1;
        length += grouping.empty() ? 0 : (length - 1) / 3;
        if (!alternate.empty()) {
            prefix = "0d";
            alternate.clear();
        }
    } else if (spec == "o") {
        length = (n + 2) / 3;
        length += (grouping.empty() ? 0 : (length - 1) / 4) + base_len;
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
            [](LogicVector& self, Range const& new_range) { self.set_range(new_range); }
        )
        .def_prop_ro("left", [](LogicVector const& self) { return self.range().left; })
        .def_prop_ro("right", [](LogicVector const& self) { return self.range().right; })
        .def_prop_ro(
            "direction",
            [](LogicVector const& self) { return to_string(self.range().direction); }
        )
        .def_prop_ro(
            "is_resolvable",
            [](LogicVector const& self) {
                return self.resolve(ResolveMethod::ERROR).has_value();
            }
        )

        // -- Container protocol ---------------------------------------------
        .def("__len__", [](LogicVector const& self) { return self.size(); })
        .def(
            "__iter__",
            [](LogicVector const& self) {
                return nb::make_iterator(
                    nb::type<LogicVector>(), "LogicArrayIterator", self.begin(), self.end()
                );
            },
            nb::keep_alive<0, 1>()
        )
        .def(
            "__reversed__",
            [](LogicVector const& self) {
                return nb::make_iterator(
                    nb::type<LogicVector>(),
                    "LogicArrayReverseIterator",
                    self.rbegin(),
                    self.rend()
                );
            },
            nb::keep_alive<0, 1>()
        )
        .def(
            "__contains__",
            [](LogicVector const& self, Logic const& v) {
                return self.index_of(v).has_value();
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
            [](LogicVector& self, nb::slice slice) {
                auto r = self.range();
                Range::value_type start =
                    slice.attr("start").is_none()
                        ? r.left
                        : nb::cast<Range::value_type>(slice.attr("start"));
                Range::value_type stop =
                    slice.attr("stop").is_none()
                        ? r.right
                        : nb::cast<Range::value_type>(slice.attr("stop"));

                if (!slice.attr("step").is_none()) {
                    throw nb::index_error("do not specify step");
                }
                if (r.direction == Direction::DOWNTO && start < stop) {
                    throw nb::index_error(
                        "slice direction does not match array direction (expected start >= "
                        "stop for DOWNTO)"
                    );
                }
                if (r.direction == Direction::TO && start > stop) {
                    throw nb::index_error(
                        "slice direction does not match array direction (expected start <= "
                        "stop for TO)"
                    );
                }

                Range sub{start, r.direction, stop};
                auto slice_view = self[sub];
                return LogicVector(slice_view, sub);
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
            [](LogicVector& self, nb::slice slice, nb::object const& value) {
                auto r = self.range();
                Range::value_type start =
                    slice.attr("start").is_none()
                        ? r.left
                        : nb::cast<Range::value_type>(slice.attr("start"));
                Range::value_type stop =
                    slice.attr("stop").is_none()
                        ? r.right
                        : nb::cast<Range::value_type>(slice.attr("stop"));

                if (!slice.attr("step").is_none()) {
                    throw nb::index_error("do not specify step");
                }

                if (r.direction == Direction::DOWNTO && start < stop) {
                    throw nb::index_error(
                        "slice direction does not match array direction (expected start >= "
                        "stop for DOWNTO)"
                    );
                }
                if (r.direction == Direction::TO && start > stop) {
                    throw nb::index_error(
                        "slice direction does not match array direction (expected start <= "
                        "stop for TO)"
                    );
                }

                Range sub{start, r.direction, stop};
                auto slice_view = self[sub];
                slice_view =
                    make_vector<LogicVector>(value, logic_downto_range(sub.length()));
            }
        )

        // -- list-like search methods ---------------------------------------
        .def(
            "index",
            [](LogicVector const& self,
               nb::object const& v,
               std::optional<int64_t> start,
               std::optional<int64_t> stop) {
                Logic logic_v;
                try {
                    logic_v = to_element<Logic>(v);
                } catch (...) {
                    PyErr_Clear();
                    throw nb::value_error("value not in array");
                }

                auto r = self.range();

                auto to_offset = [&](std::optional<int64_t> idx, int64_t def) {
                    if (!idx) {
                        return def;
                    }
                    int64_t off = (r.direction == Direction::DOWNTO) ? (r.left - *idx)
                                                                     : (*idx - r.left);
                    return std::max<int64_t>(
                        0, std::min<int64_t>(off, static_cast<int64_t>(self.size()))
                    );
                };

                auto start_it = self.begin() + to_offset(start, 0);
                auto stop_it = self.begin() + to_offset(stop, self.size());

                auto it = std::find(start_it, stop_it, logic_v);

                if (it == stop_it) {
                    throw nb::value_error("value not in array");
                }

                int64_t found_off = std::distance(self.begin(), it);
                return (r.direction == Direction::DOWNTO) ? (r.left - found_off)
                                                          : (r.left + found_off);
            },
            "value"_a,
            "start"_a = nb::none(),
            "stop"_a = nb::none()
        )
        .def(
            "count",
            [](LogicVector const& self, Logic const& v) {
                return std::ranges::count(self, v);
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
            [](LogicVector const& self, LogicVector const& other) {
                if (self.size() != other.size()) {
                    return false;
                }
                return std::equal(self.begin(), self.end(), other.begin());
            },
            nb::is_operator()
        )
        .def(
            "__eq__",
            [](LogicVector const& self, std::string_view other) {
                return to_string(self) == normalize_logic_string(other);
            },
            nb::is_operator()
        )
        .def(
            "__eq__",
            [](LogicVector const& self, nb::int_ const& other) {
                if (self.size() == 0) {
                    return false;
                }
                auto bits = bits_of(self);
                if (!bits.has_value()) {
                    return false;
                }
                nb::int_ const mine = other < nb::int_(0) ? pyint_from_bits_signed(*bits)
                                                          : pyint_from_bits(*bits);
                return mine.equal(other);
            },
            nb::is_operator()
        )
        .def(
            "__eq__",
            [](LogicVector const& self, nb::handle other) -> nb::object {
                if (!nb::isinstance<nb::list>(other) && !nb::isinstance<nb::tuple>(other)) {
                    return nb::not_implemented();
                }
                try {
                    nb::handle la_class = nb::type<LogicVector>();
                    auto rhs = nb::cast<LogicVector>(
                        la_class(nb::cast<nb::object>(other), nb::none())
                    );
                    return nb::cast(self == rhs);
                } catch (...) {
                    return nb::cast(false);
                }
            },
            nb::is_operator()
        )

        // -- Resolution -----------------------------------------------------
        .def(
            "resolve",
            [](LogicVector const& self, std::string_view resolver) {
                auto method = to_resolve_method(resolver);

                Vector<Logic> resolved{self.range()};
                auto out = resolved.begin();

                for (auto const& v : self) {
                    auto r = v.resolve(method);
                    Logic l;

                    if (!r) {
                        if (resolver == "weak") {
                            if (v == Logic("W")) {
                                l = Logic("X");
                            } else {
                                l = v;
                            }
                        } else {
                            throw nb::value_error(
                                "Cannot resolve LogicArray with the given resolver."
                            );
                        }
                    } else {
                        l = Logic(*r);
                    }

                    *out++ = l;
                }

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
            [](BitVector& self, nb::slice slice) {
                auto r = self.range();
                Range::value_type start;
                Range::value_type stop;
                if (slice.attr("start").is_none()) {
                    start = r.left;
                } else {
                    start = nb::cast<Range::value_type>(slice.attr("start"));
                }
                if (slice.attr("stop").is_none()) {
                    stop = r.right;
                } else {
                    stop = nb::cast<Range::value_type>(slice.attr("stop"));
                }
                if (!slice.attr("step").is_none()) {
                    throw nb::index_error("do not specify step");
                }

                Range sub{start, r.direction, stop};
                auto slice_view = self[sub];
                return BitVector(slice_view, sub);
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
            [](BitVector& self, nb::slice slice, nb::object const& value) {
                auto r = self.range();
                Range::value_type start;
                Range::value_type stop;
                if (slice.attr("start").is_none()) {
                    start = r.left;
                } else {
                    start = nb::cast<Range::value_type>(slice.attr("start"));
                }
                if (slice.attr("stop").is_none()) {
                    stop = r.right;
                } else {
                    stop = nb::cast<Range::value_type>(slice.attr("stop"));
                }
                if (!slice.attr("step").is_none()) {
                    throw nb::index_error("do not specify step");
                }

                Range sub{start, r.direction, stop};
                auto slice_view = self[sub];
                slice_view =
                    make_vector<BitVector>(value, logic_downto_range(sub.length()));
            }
        )
        .def(
            "index",
            [](BitVector const& self,
               nb::object const& v,
               std::optional<int64_t> start,
               std::optional<int64_t> stop) {
                Bit bit_v;
                try {
                    bit_v = to_element<Bit>(v);
                } catch (...) {
                    PyErr_Clear();
                    throw nb::value_error("value not in array");
                }

                auto r = self.range();

                auto to_offset = [&](std::optional<int64_t> idx, int64_t def) {
                    if (!idx) {
                        return def;
                    }
                    int64_t off = (r.direction == Direction::DOWNTO) ? (r.left - *idx)
                                                                     : (*idx - r.left);
                    return std::max<int64_t>(
                        0, std::min<int64_t>(off, static_cast<int64_t>(self.size()))
                    );
                };

                auto start_it = self.begin() + to_offset(start, 0);
                auto stop_it = self.begin() + to_offset(stop, self.size());

                auto it = std::find(start_it, stop_it, bit_v);

                if (it == stop_it) {
                    throw nb::value_error("value not in array");
                }

                int64_t found_off = std::distance(self.begin(), it);
                return (r.direction == Direction::DOWNTO) ? (r.left - found_off)
                                                          : (r.left + found_off);
            },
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
            [](BitVector const& self, BitVector const& other) {
                if (self.size() != other.size()) {
                    return false;
                }
                return std::equal(self.begin(), self.end(), other.begin());
            },
            nb::is_operator()
        )
        .def(
            "__eq__",
            [](BitVector const& self, std::string_view other) {
                return to_string(self) == normalize_logic_string(other);
            },
            nb::is_operator()
        )
        .def(
            "__eq__",
            [](BitVector const& self, nb::handle other) {
                if (!nb::isinstance<nb::list>(other) && !nb::isinstance<nb::tuple>(other)) {
                    return false;
                }
                nb::handle ba_class = nb::type<BitVector>();
                auto rhs =
                    nb::cast<BitVector>(ba_class(nb::cast<nb::object>(other), nb::none()));
                return self == rhs;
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

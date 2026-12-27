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
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include <coconext/types/direction.hpp>
#include <coconext/types/dyn_signed.hpp>
#include <coconext/types/endianness.hpp>
#include <coconext/types/logic.hpp>
#include <coconext/types/logic_array.hpp>
#include <coconext/types/range.hpp>

#include "common.hpp"

namespace nb = nanobind;
using namespace nb::literals;

using namespace coconext::types;
using namespace coconext::types::detail;
using pycoconext::range_repr;
using pycoconext::to_endianness;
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

// The value is valid only if `overflow` is 0. If not, `overflow` is the sign of the int.
struct NativeInt {
    int64_t value;
    int overflow;

    bool is_negative() const { return overflow < 0 || (overflow == 0 && value < 0); }
};

NativeInt native_from_pyint(nb::handle value) {
    int overflow = 0;
    int64_t const native = PyLong_AsLongLongAndOverflow(value.ptr(), &overflow);
    return {native, overflow};
}

// Python values convert the same way as in `Logic(value)`. The call of the Python class is
// slow, so valid strings and ints do not use it.
template <typename Elem>
Elem to_element(nb::handle value) {
    Elem elem;
    if (nb::try_cast(value, elem)) {
        return elem;
    }
    if (nb::isinstance<nb::str>(value)) {
        try {
            return Elem(nb::cast<std::string_view>(value));
        } catch (std::invalid_argument const&) {
            // The Python class raises the error.
        }
    } else if (nb::isinstance<nb::int_>(value)) {
        auto const [native, overflow] = native_from_pyint(value);
        if (overflow == 0 && (native == 0 || native == 1)) {
            return Elem(native == 1);
        }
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

bool native_fits(int64_t value, size_t width, IntFit fit) {
    if (fit == IntFit::WRAP) {
        return true;
    }
    if (value < 0) {
        return fit != IntFit::UNSIGNED && (width >= 64 || (value >> (width - 1)) == -1);
    }
    size_t const digits = fit == IntFit::SIGNED ? width - 1 : width;
    return digits >= 63 || (value >> digits) == 0;
}

[[noreturn]] void throw_does_not_fit(
    nb::handle value, size_t width, std::string_view what
) {
    throw nb::value_error(
        std::format(
            "{} {} will not fit in {} bits",
            what,
            nb::cast<std::string_view>(nb::repr(value)),
            width
        )
            .c_str()
    );
}

nb::handle pyint_type() { return reinterpret_cast<PyObject*>(&PyLong_Type); }

Word word_from_bytes(std::span<unsigned char const> bytes, size_t index, Endianness order) {
    size_t const size = bytes.size();
    Word word = 0;
    size_t const first = index * sizeof(Word);
    if (order == Endianness::BIG) {
        for (size_t i = first; i < std::min(size, first + sizeof(Word)); ++i) {
            unsigned char const byte = bytes[size - 1 - i];
            word |= static_cast<Word>(byte) << (8 * (i - first));
        }
    } else {
        for (size_t i = first; i < std::min(size, first + sizeof(Word)); ++i) {
            unsigned char const byte = bytes[i];
            word |= static_cast<Word>(byte) << (8 * (i - first));
        }
    }
    return word;
}

DynUInt bits_from_bytes(
    std::span<unsigned char const> bytes, size_t width, Endianness order
) {
    DynUInt bits(width);
    for (size_t i = 0; i < bits.num_words(); ++i) {
        bits.set_word(i, word_from_bytes(bytes, i, order));
    }
    return bits;
}

template <bool Signed>
nb::bytes bytes_from_bits(DynInt<Signed> const& bits, size_t size, Endianness order) {
    auto result = nb::steal<nb::bytes>(
        PyBytes_FromStringAndSize(nullptr, static_cast<Py_ssize_t>(size))
    );
    if (!result.is_valid()) {
        throw nb::python_error();
    }
    char* const out = PyBytes_AsString(result.ptr());
    if (order == Endianness::BIG) {
        for (size_t i = 0; i < size; ++i) {
            Word const word = bits.word(i / sizeof(Word));
            out[size - 1 - i] = static_cast<char>(word >> (8 * (i % sizeof(Word))));
        }
    } else {
        for (size_t i = 0; i < size; ++i) {
            Word const word = bits.word(i / sizeof(Word));
            out[i] = static_cast<char>(word >> (8 * (i % sizeof(Word))));
        }
    }
    return result;
}

// `value` does not fit in int64_t.
DynUInt bits_from_large_pyint(
    nb::handle value, bool negative, size_t width, IntFit fit, std::string_view what
) {
    if (width <= 64) {
        if (fit == IntFit::WRAP) {
            uint64_t const low = PyLong_AsUnsignedLongLongMask(value.ptr());
            return DynUInt(low & (~uint64_t{0} >> (64 - width)), width);
        }
        if (width == 64 && fit != IntFit::SIGNED && !negative) {
            uint64_t const native = PyLong_AsUnsignedLongLong(value.ptr());
            if (PyErr_Occurred() == nullptr) {
                return DynUInt(native, width);
            }
            PyErr_Clear();
        }
        throw_does_not_fit(value, width, what);
    }
    nb::object wrapped = nb::borrow(value);
    if (fit == IntFit::WRAP) {
        wrapped = wrapped & ((nb::int_(1) << nb::int_(width)) - nb::int_(1));
        negative = false;
    }
    if (negative && fit == IntFit::UNSIGNED) {
        throw_does_not_fit(value, width, what);
    }
    bool const is_signed = negative || fit == IntFit::SIGNED;
    size_t const words = (width + word_bits - 1) / word_bits;
    size_t const size = words * sizeof(Word);
    nb::object bytes;
    try {
        auto const to_bytes = pyint_type().attr("to_bytes");
        bytes = is_signed ? to_bytes(wrapped, size, "little", "signed"_a = true)
                          : to_bytes(wrapped, size, "little");
    } catch (nb::python_error const& e) {
        if (!e.matches(PyExc_OverflowError)) {
            throw;
        }
        throw_does_not_fit(value, width, what);
    }
    std::span<unsigned char const> const data(
        reinterpret_cast<unsigned char const*>(PyBytes_AsString(bytes.ptr())), size
    );
    DynUInt bits = bits_from_bytes(data, width, Endianness::LITTLE);
    // The bytes cover full words. The value fits if its extension from `width` bits gives
    // the same top word.
    Word const top = word_from_bytes(data, words - 1, Endianness::LITTLE);
    Word const extended = is_signed ? DynSInt(bits).word(words - 1) : bits.word(words - 1);
    if (extended != top) {
        throw_does_not_fit(value, width, what);
    }
    return bits;
}

// Two's-complement pattern of a Python int in `width` bits.
DynUInt bits_from_pyint(nb::handle value, size_t width, IntFit fit, std::string_view what) {
    if (width == 0) {
        throw nb::value_error(std::format("{} will not fit in a null range", what).c_str());
    }
    NativeInt const native = native_from_pyint(value);
    if (native.overflow != 0) {
        return bits_from_large_pyint(value, native.is_negative(), width, fit, what);
    }
    if (!native_fits(native.value, width, fit)) {
        throw_does_not_fit(value, width, what);
    }
    if (width <= 64) {
        auto const low = static_cast<uint64_t>(native.value);
        return DynUInt(low & (~uint64_t{0} >> (64 - width)), width);
    }
    return DynUInt(DynSInt(native.value, width));
}

template <bool Signed>
nb::int_ large_pyint_from_bits(DynInt<Signed> const& bits) {
    nb::bytes const bytes =
        bytes_from_bits(bits, bits.num_words() * sizeof(Word), Endianness::LITTLE);
    auto const from_bytes = pyint_type().attr("from_bytes");
    return nb::borrow<nb::int_>(
        Signed ? from_bytes(bytes, "little", "signed"_a = true)
               : from_bytes(bytes, "little")
    );
}

nb::int_ pyint_from_bits(DynUInt const& bits) {
    if (bits.size() <= 64) {
        return nb::int_(bits.to_native_integer<uint64_t>());
    }
    return large_pyint_from_bits(bits);
}

nb::int_ pyint_from_bits_signed(DynUInt const& bits) {
    DynSInt const value(bits);
    if (value.size() <= 64) {
        return nb::int_(value.to_native_integer<int64_t>());
    }
    return large_pyint_from_bits(value);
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

// -- Indexing --------------------------------------------------------------------

// The C++ subsequence rule (null slices are allowed), with the IndexError of Python
// indexing.
Range slice_range(Range const& r, nb::handle slice) {
    if (!slice.attr("step").is_none()) {
        throw nb::index_error("do not specify step");
    }
    nb::object const start = slice.attr("start");
    nb::object const stop = slice.attr("stop");
    Range const sub{
        start.is_none() ? r.left : nb::cast<Range::value_type>(start),
        r.direction,
        stop.is_none() ? r.right : nb::cast<Range::value_type>(stop)
    };
    if (!sub.is_subsequence_of(r)) {
        throw nb::index_error(
            std::format(
                "slice {} is not a subsequence of {}", range_repr(sub), range_repr(r)
            )
                .c_str()
        );
    }
    return sub;
}

// -- Comparison ------------------------------------------------------------------

// cocotb compares the values only, not the ranges.
bool values_equal(LogicVector const& a, LogicVector const& b) {
    return a.size() == b.size() && std::ranges::equal(a, b);
}

nb::object logic_array_eq(LogicVector const& self, nb::handle other) {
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
        auto const text = nb::cast<std::string_view>(other);
        return nb::cast(
            self.size() == text.size()
            && std::ranges::equal(self, text, [](Logic elem, char c) {
                   return char(elem) == std::toupper(c);
               })
        );
    }
    if (nb::isinstance<LogicVector>(other)) {
        return nb::cast(values_equal(self, nb::cast<LogicVector const&>(other)));
    }
    if (nb::isinstance<nb::list>(other) || nb::isinstance<nb::tuple>(other)) {
        try {
            return nb::cast(
                values_equal(self, make_vector<LogicVector>(other, std::nullopt))
            );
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
                if (width == 0) {
                    throw nb::value_error("Bytes will not fit in a null range");
                }
                Endianness const order = to_endianness(byteorder);
                nb::bytes const bytes(value);
                std::span<unsigned char const> const data(
                    static_cast<unsigned char const*>(bytes.data()), bytes.size()
                );
                return vector_from_bits<LogicVector>(
                    bits_from_bytes(data, width, order), range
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
                DynUInt const bits = checked_bits(self);
                return bytes_from_bits(
                    bits, (self.size() + 7) / 8, to_endianness(byteorder)
                );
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
            [](LogicVector const& self) { return self.resolve().has_value(); }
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
                Range const sub = slice_range(self.range(), slice);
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
                Range const sub = slice_range(self.range(), slice);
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
                return nb::borrow<nb::typed<nb::object, bool>>(logic_array_eq(self, other));
            },
            nb::is_operator()
        )

        // -- Resolution -----------------------------------------------------
        .def(
            "resolve",
            [](LogicVector const& self, std::string_view resolver) {
                auto resolved = self.resolve(to_resolve_method(resolver));
                if (!resolved.has_value()) {
                    throw nb::value_error(
                        "LogicArray is not resolvable under the given method"
                    );
                }
                return std::move(*resolved);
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
        .def("__copy__", [](LogicVector const& self) { return LogicVector(self); })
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
                Range const sub = slice_range(self.range(), slice);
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
                Range const sub = slice_range(self.range(), slice);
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
            [](BitVector const& a, BitVector const& b) { return a == b; },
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

#ifndef COCONEXT_PYTHON_INTEGER_HPP
#define COCONEXT_PYTHON_INTEGER_HPP

#include <nanobind/nanobind.h>
#include <nanobind/stl/string_view.h>  // IWYU pragma: keep

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <span>
#include <stdexcept>
#include <string_view>

#include <coconext/types/detail/dyn_bigint.hpp>
#include <coconext/types/endianness.hpp>

namespace coconext::python {

namespace nb = nanobind;
using namespace nb::literals;

using types::Endianness;
using types::detail::DynInt;
using types::detail::DynSInt;
using types::detail::DynUInt;
using types::detail::Word;
using types::detail::word_bits;

// The value is valid only if `overflow` is 0. If not, `overflow` is the sign of the int.
struct NativeInt {
    int64_t value;
    int overflow;

    bool is_negative() const { return overflow < 0 || (overflow == 0 && value < 0); }
};

inline NativeInt native_from_pyint(nb::handle value) {
    int overflow = 0;
    // NOLINTBEGIN(misc-include-cleaner)
    int64_t const native = PyLong_AsLongLongAndOverflow(value.ptr(), &overflow);
    // NOLINTEND(misc-include-cleaner)
    return {native, overflow};
}

enum class IntFit {
    UNSIGNED,
    SIGNED,
    EITHER,
    WRAP
};

inline bool native_fits(int64_t value, size_t width, IntFit fit) {
    if (fit == IntFit::WRAP) {
        return true;
    }
    if (value < 0) {
        return fit != IntFit::UNSIGNED && (width >= 64 || (value >> (width - 1)) == -1);
    }
    size_t const digits = fit == IntFit::SIGNED ? width - 1 : width;
    return digits >= 63 || (value >> digits) == 0;
}

[[noreturn]] inline void throw_does_not_fit(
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

inline nb::handle pyint_type() {
    return reinterpret_cast<PyObject*>(&PyLong_Type);  // NOLINT(misc-include-cleaner)
}

// These handles leak their references on purpose. Static destruction occurs after
// Py_Finalize, so an nb::object here would decrement a reference count after the
// interpreter stops and crash.
inline nb::handle pyint_to_bytes() {
    static nb::handle const method = nb::getattr(pyint_type(), "to_bytes").release();
    return method;
}

inline nb::handle pyint_from_bytes() {
    static nb::handle const method = nb::getattr(pyint_type(), "from_bytes").release();
    return method;
}

inline nb::handle little_str() {
    static nb::handle const str = nb::str("little").release();
    return str;
}

inline Word word_from_bytes(
    std::span<unsigned char const> bytes, size_t index, Endianness order
) {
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

inline DynUInt bits_from_bytes(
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
    // NOLINTBEGIN(misc-include-cleaner)
    auto result = nb::steal<nb::bytes>(
        PyBytes_FromStringAndSize(nullptr, static_cast<Py_ssize_t>(size))
    );
    // NOLINTEND(misc-include-cleaner)
    if (!result.is_valid()) {
        throw nb::python_error();
    }
    char* const out = PyBytes_AsString(result.ptr());  // NOLINT(misc-include-cleaner)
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
inline DynUInt bits_from_large_pyint(
    nb::handle value, bool negative, size_t width, IntFit fit, std::string_view what
) {
    if (width <= 64) {
        if (fit == IntFit::WRAP) {
            uint64_t const low =
                PyLong_AsUnsignedLongLongMask(value.ptr());  // NOLINT(misc-include-cleaner)
            return DynUInt(low & (~uint64_t{0} >> (64 - width)), width);
        }
        if (width == 64 && fit != IntFit::SIGNED && !negative) {
            uint64_t const native =
                PyLong_AsUnsignedLongLong(value.ptr());  // NOLINT(misc-include-cleaner)
            if (PyErr_Occurred() == nullptr) {           // NOLINT(misc-include-cleaner)
                return DynUInt(native, width);
            }
            PyErr_Clear();  // NOLINT(misc-include-cleaner)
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
        nb::handle const to_bytes = pyint_to_bytes();
        bytes = is_signed ? to_bytes(wrapped, size, little_str(), "signed"_a = true)
                          : to_bytes(wrapped, size, little_str());
    } catch (nb::python_error const& e) {
        if (!e.matches(PyExc_OverflowError)) {  // NOLINT(misc-include-cleaner)
            throw;
        }
        throw_does_not_fit(value, width, what);
    }
    // NOLINTBEGIN(misc-include-cleaner)
    std::span<unsigned char const> const data(
        reinterpret_cast<unsigned char const*>(PyBytes_AsString(bytes.ptr())), size
    );
    // NOLINTEND(misc-include-cleaner)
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
inline DynUInt bits_from_pyint(
    nb::handle value, size_t width, IntFit fit, std::string_view what
) {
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
inline nb::int_ large_pyint_from_bits(DynInt<Signed> const& bits) {
    nb::bytes const bytes =
        bytes_from_bits(bits, bits.num_words() * sizeof(Word), Endianness::LITTLE);
    nb::handle const from_bytes = pyint_from_bytes();
    return nb::borrow<nb::int_>(
        Signed ? from_bytes(bytes, little_str(), "signed"_a = true)
               : from_bytes(bytes, little_str())
    );
}

inline nb::int_ pyint_from_bits(DynUInt const& bits) {
    if (bits.size() <= 64) {
        return nb::int_(bits.to_native_integer<uint64_t>());
    }
    return large_pyint_from_bits(bits);
}

inline nb::int_ pyint_from_bits_signed(DynSInt const& value) {
    if (value.size() <= 64) {
        return nb::int_(value.to_native_integer<int64_t>());
    }
    return large_pyint_from_bits(value);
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

}  // namespace coconext::python

#endif  // COCONEXT_PYTHON_INTEGER_HPP

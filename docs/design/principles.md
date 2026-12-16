# Principles

coconext is a library for other people to use. These rules apply to all of its APIs.

## Priorities

In this order:

1. Readability of user code. The code that users write with the library must read naturally: `noun.verb(argument)`, names that do not surprise, little ceremony.
2. Usability. Errors must be clear and found early. Internal complexity is acceptable if it makes external use simpler.
3. Performance of the static-range types. When a type has a compile-time `Range`, generic code must fold offsets, bounds checks, and length compares to constants. Do not slow the static path to share code with the dynamic path.

Existing designs are not fixed. If a cleaner design satisfies these priorities better, propose it.

## One way to say a thing

Before you add an API, make sure it is not a second spelling of an existing operation. For example, a dynamic constructor that takes the range of its source was rejected because it is the same operation as `as()`.

## Strict first

When a rule can be strict or loose, start strict. It is easy to allow more later and hard to take an allowance back. Equality is an example: see [types/equality.md](types/equality.md).

## Members or free functions

Use member functions by default. Use a free function only when:

1. A type that coconext does not own must take part (third-party adaptation), or
2. The function must form an overload set with a standard free function of the same name (for example `find` with `std::ranges::find`).

Other coconext types do not count as third-party: they can have the same members. Provide both forms when the member improves readability and one of the two reasons above also applies.

## No customization points

coconext owns every type that takes part in the array machinery. There are no trait classes and no CPOs. Code reads the range directly: `t.range()` at run time, `T::static_range` for a static type. Users adapt other types by converting them to a coconext type.

Rejected: trait classes (`range_of<T>`) and a `tag_invoke` CPO. Both add indirection with no benefit when all participating types are in the library.

## Concepts are classifiers

A concept that says what kind of type something is (`RangedSequence`, `StaticRangedSequence`, `LogicType`, `LogicArrayType`) contains only that classification. A requirement of one use site, for example that the element type is formattable, goes on that use site.

## Packed types use word kernels

Operations on whole bit-packed values go through the word kernels of `detail::Int` and `detail::DynInt`. A loop over `get_bit`/`set_bit` is a defect. Do not make an intermediate copy only to get the correct type: a non-inplace operator makes exactly one object, and a compound operator allocates nothing.

Measure performance with both GCC and Clang. Clang does not fold a kernel that takes the operation as a run-time value; make the operation a template parameter.

# Agent instructions for coconext

coconext is a staging area for new cocotb features. It contains:

- `cpp/coconext/`: the C++ library. The HDL value types are under `cpp/coconext/include/coconext/types/`, and the scheduler is beside them.
- `cpp/coconext_nb/`: header-only nanobind helpers for user extension modules.
- `cpp/gpi/`: cocotb's simulator interface (GPI) libraries.
- `python/_pycoconext/`: the `_pycoconext` Python extension, which binds the C++ types. The generated stub is `python/_pycoconext.pyi`.
- `python/coconext/`: the Python package. `python/cocotb/`, `python/cocotb_tools/`, and `python/cocotb_previews/` are cocotb, merged from upstream.
- `tests/`: `tests/cpp` (gtest), `tests/python` (C++ extension tests), `tests/pytest` and `tests/integration_tests` (Python), and the simulator tests.

## Design documents

Read `docs/design/README.md` before you change the types, the Python bindings, or the equality, conversion, or numeric rules. It lists the design decisions and the alternatives that were rejected. Do not propose a rejected alternative again unless you have new information.

If a change alters a documented decision, update the document in the same commit.

## Build and test

- `make dev_build`: build and install the package in editable mode with strict warnings and coverage, and regenerate `python/_pycoconext.pyi`.
- `make` or `make dev_tests`: the full developer suite.
- `make cpp_tests`, `make python_tests`, `make integration_tests`: the suites that do not need a simulator, after `make dev_build`.
- `make simulator_tests`: the tests that launch an HDL simulator. Select one with `SIM=...` and `TOPLEVEL_LANG=...`.
- `make clang_tidy`: include-cleaner on `cpp/coconext/src` and `python/_pycoconext`.

See `DEVELOPING.md` for more.

## Rules for changes

- Build and test C++ changes with both GCC and Clang, in C++20 and C++23. CI uses Clang 18. Most failures found after the fact are Clang-specific.
- Run `clang-format` on changed C++ files and `ruff format` on changed Python files before you commit. The pre-commit hooks (run with `prek`) check both.
- `make clang_tidy` reports CPython API names, such as `PyObject` and `PyRange_Type`, as not directly included. include-cleaner wants the CPython sub-header that declares each name, but CPython supports only including `Python.h`, which does not satisfy it. Do not add CPython includes. Suppress the check with `// NOLINT(misc-include-cleaner)` on the line that has the name. If clang-format wraps the statement, a trailing `NOLINT` can move to a different line, so put the statement between `// NOLINTBEGIN(misc-include-cleaner)` and `// NOLINTEND(misc-include-cleaner)` instead. Do not explain the suppression in a code comment.
- CI regenerates `python/_pycoconext.pyi` and fails if it changed. Commit the regenerated stub with any binding change.
- Code comments are for developers who read the implementation. Do not put user documentation or design rationale in comments: rationale goes in the commit message or in `docs/design/`.
- When a change removes functionality, delete the tests of the removed behavior. Change only the tests that used it as setup.
- `tests/pytest/`, `tests/test_cases/`, and `examples/` come from upstream cocotb, and changes there cause merge conflicts. Do not change a file there unless the behavior that it tests has changed. In that case, change only the lines that fail, and keep the assertions that still pass. Put new coconext tests in `tests/integration_tests/`, `tests/python/pytest/`, or `tests/cpp/`.
- Files under `python/cocotb/`, `python/cocotb_tools/`, `python/cocotb_previews/`, `cpp/gpi/`, and `docs/source/` come from upstream cocotb merges. Keep changes there small, so that the merges stay simple.

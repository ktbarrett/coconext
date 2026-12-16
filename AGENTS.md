# Agent instructions for coconext

coconext is a staging area for new cocotb features. It contains:

- `cpp/coconext/`: the C++ library. The HDL value types are under `cpp/coconext/include/coconext/types/`, and the scheduler is beside them.
- `cpp/coconext_nb/`: header-only nanobind helpers for user extension modules.
- `cpp/gpi/`: cocotb's simulator interface (GPI) libraries.
- `python/_pycoconext/`: the `_pycoconext` Python extension, which binds the C++ types. The generated stub is `python/_pycoconext.pyi`.
- `python/coconext/`: the Python package. `python/cocotb/` and `python/cocotb_tools/` are cocotb, merged from upstream.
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
- CI regenerates `python/_pycoconext.pyi` and fails if it changed. Commit the regenerated stub with any binding change.
- Code comments are for developers who read the implementation. Do not put user documentation or design rationale in comments: rationale goes in the commit message or in `docs/design/`.
- When a change removes functionality, delete the tests of the removed behavior. Change only the tests that used it as setup.
- Files under `python/cocotb/`, `python/cocotb_tools/`, `cpp/gpi/`, and `docs/source/` come from upstream cocotb merges. Keep changes there small, so that the merges stay simple.

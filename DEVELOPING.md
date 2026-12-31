Build Issues?
=============

Since we set `build-dir` to a non-temp directory there can be issues with the build reusing existing outputs.
If you run into issues just `rm -rf build/`.

Running Tests
=============

Run ``make`` (or ``make dev_tests``) for the complete developer test suite. It
builds with coverage, compiler warnings, and warnings-as-errors enabled, then
runs the C++, Python, cocotb compatibility, and simulator-backed suites.
The Makefile enables ``COCONEXT_DEVELOPER_MODE`` for developer builds; the
option defaults to ``OFF`` for release tests and downstream CMake builds.
Select a simulator environment with, for example::

    make SIM=icarus TOPLEVEL_LANG=verilog CXX_STANDARD=23

After ``make dev_build``, the simulator-free suites can be run independently
with ``make cpp_tests``, ``make python_tests``, or ``make integration_tests``.
The Python suite covers both the reusable C++ nanobind adapters and the Python
extension's direct bindings. Run ``make simulator_tests`` for tests that
launch an HDL simulator. The upstream cocotb regression portion of the
compatibility suite runs when ``COCOTB_DIR_PATH`` points to a cocotb checkout.

The developer suites compile ``tests/cpp`` and ``tests/python`` against the
source headers, through the build-tree CMake package config in
``build/cmake/coconext``. Run ``make release_test`` to test a package in
``dist/`` instead: it installs the package and compiles the tests against the
installed headers. If ``dist/`` has only an sdist, the install builds it with
``CC``, ``CXX``, and ``CXX_STANDARD``.

Continuous Integration
======================

``docs/design/test-plan.md`` gives the supported configurations and the rules
that select the CI jobs. ``.github/generate-envs.py`` makes the jobs of each
job set; run it with the name of a job set to see the jobs.

- ``CI`` (``test-dev.yaml``) runs the coverage set and the package set on each
  PR and each push to ``dev``.
- ``Toolchain`` (``toolchain.yaml``) runs the toolchain set on each push to
  ``dev``. Start it manually to test a PR branch with all toolchains.
- ``Release`` (``release.yaml``) builds the wheels and the sdist, runs the
  release set against them, and publishes to PyPI on tag pushes. Start it
  manually to run the full release regression.

Generating Compilation DB
=========================

Build the project by running ``make dev_build``.
The compilation DB should now be under `build/compile_commands.json`.

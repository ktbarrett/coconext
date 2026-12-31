# Test plan

This document gives the supported configurations, the test suites, and the rules that select the CI jobs. `.github/generate-envs.py` makes the job lists from these rules. If you change a rule or a supported value, update this document in the same commit.

## Support tiers

Users can assume that each combination of the values in tier 1 and in tier 2 works, except the combinations in [Not supported](#not-supported).

### Tier 1

Tier 1 has wheels on PyPI. It is for users who install coconext with `pip`.

| Dimension | Values |
| --- | --- |
| Python | 3.9, 3.10, 3.11, 3.12, 3.13, 3.14, 3.14t, 3.15, 3.15t |
| OS | Linux x86_64 (glibc 2.28 or later), macOS arm64 (15.0 or later) |
| Simulator | Icarus (Verilog), GHDL (VHDL, VPI), NVC (VHDL, VHPI), Verilator (Verilog) |

### Tier 2

Tier 2 is a build from source that CI tracks: a build of the sdist, and C++ code that compiles against the installed package. It adds these values to the OSes of tier 1:

| Dimension | Values |
| --- | --- |
| Compiler | GCC (Linux), Clang (Linux), Apple Clang (macOS) |
| C++ standard | C++20, C++23 |

Tier 2 must work on `dev` and in each release. A PR does not need to keep it working. CI uses the default version of each compiler on the runner image.

### Tier 3

Tier 3 is each other build from source, for example with a compiler version that is not the default of the runner image. CI does not track tier 3, and its support is best effort. These platforms are in tier 3:

| Platform | Reason |
| --- | --- |
| Linux on arm64 | No users. |
| musl Linux | No users. |
| Windows | It makes all other work more difficult. It moves to tier 1 when the rest of coconext is complete. |
| GHDL on macOS | No users. |
| GCC on macOS | Clang is the official compiler of macOS. |
| Commercial simulators | CI has no licenses for them. |

### Dev builds

Dev builds are supported only with the default toolchain of each OS and C++20: GCC on Linux, and Apple Clang on macOS. A dev build with a different toolchain or C++ standard can show warnings that CI does not find.

### Not supported

| Configuration | Reason |
| --- | --- |
| macOS on x86_64 | Apple deprecated it, and it will soon be gone. |

### Simulator and runner versions

The tests use the most recent release of each simulator. CI pins each version, and a person updates the pins in a dedicated commit. CI also uses fixed runner images, such as `ubuntu-24.04`, and not `ubuntu-latest`. If a simulator or an image changes without a commit, the coverage changes between PRs.

CI installs a simulator with its setup action when one exists: `nickg/setup-nvc`, `ktbarrett/setup-verilator`, and `ghdl/setup-ghdl`. Otherwise CI builds the simulator from source at the pinned release. Icarus has no setup action, so CI builds it from source on Linux. On macOS, CI installs Icarus from Homebrew, which follows the most recent release closely. This version is not pinned. Ubuntu packages are not used, because they are not the most recent releases.

CI tests GHDL with the mcode backend only. The GHDL runtime, which the GPI uses, is the same for all backends.

## Test suites

| Make target | Contents | Needs a simulator |
| --- | --- | --- |
| `cpp_tests` | gtest suite in `tests/cpp`, including the header self-containment tests in `tests/cpp/includes` | No |
| `python_tests` | `tests/python`: a nanobind test module built against `coconext_nb`, and its pytest suite | No |
| `integration_tests` | `tests/integration_tests` and `tests/pytest` | No |
| `simulator_tests` | `tests/simulator` | Yes |
| `cocotb_tests` | `run_tests.py all`: `tests/test_cases` and `examples` | Yes |

The full suite is all five targets. Each CI job runs the full suite with one simulator.

## Build modes

- Dev build (`make dev_tests`): an editable install in developer mode, with coverage, `-Werror`, and `-Og`. `tests/cpp` and `tests/python` compile the source headers in `cpp/coconext/include` and `cpp/coconext_nb/include` through a build-tree CMake package config. Only the Makefile uses this config. `coconext-config --cmake-prefix` does not change, because editable installs are for developers only. gcov records the source paths directly.
- Package test (`make release_test`): install a wheel or an sdist from `dist/`, with developer mode off. `tests/cpp` and `tests/python` compile against the installed package through `coconext-config --cmake-prefix`. This mode checks that the package has all the headers, libraries, and CMake files that a user needs.
- Custom build: build and install the sdist with a toolchain from tier 2, then run the package test. This is a non-developer build, with optimization and with `NDEBUG`. The library and the tests use the same toolchain and C++ standard.

## Release builds

The release builds are the files that the release uploads to PyPI:

- One wheel for each Python version on each OS.
- One sdist.

cibuildwheel builds each wheel with C++20 and the default toolchain of its image: the GCC of `manylinux_2_28` on Linux, and Apple Clang on macOS. No other toolchain or C++ standard builds a release file.

The wheels are not ABI3. The cocotb `simulator` extension in `python/_pygpi` uses the full CPython API, with static `PyTypeObject`s. nanobind compiles `_pycoconext` with the stable ABI only for Python 3.12 or later without free threading. ABI3 wheels are deferred until the `simulator` extension can use the Limited API.

## Job sets

A job set that uses one Python version uses the newest Python version without free threading.

### Coverage set

Runs on each PR and each push to `dev`. Each job runs the full suite on a dev build and uploads the coverage to Codecov. Codecov sends its status after all coverage jobs finish.

The coverage set tests tier 1 with the default toolchain of each OS and C++20:

- On Linux, there is one job for each Python version. The Python coverage needs each version, because the code has version-conditional parts and the Python versions have compatibility differences. The simulators rotate across these jobs, so that each simulator runs.
- On macOS, there is one job for each simulator. The jobs use the oldest Python version, the newest Python version, and the newest free-threaded Python version.

Apple Clang is a Clang, so the code that only Clang compiles stays in the coverage report.

Rules:

- The set is the same for each PR and for each push to `dev`. A push to `dev` updates the base coverage that Codecov uses to compare PRs.
- No path filter, label, or changed-file check can remove a job from the set.
- If you change the set, do it in a dedicated commit, and give the coverage change in the commit message.
- The jobs with Python 3.10 or later check that `python/_pycoconext.pyi` did not change.

### Package set

Runs on each PR and each push to `dev`. Each job builds a release file as the release workflow does, and runs the package test without coverage. The set finds the errors that a dev build cannot find: missing files in the package and errors in the install layout.

The set has one wheel job for each OS and one sdist job, with the default toolchain of Linux and C++20. cibuildwheel builds each wheel for one CPython version only. The coverage set finds the Python-dependent errors, so the package set uses one Python version.

### Toolchain set

Runs on each push to `dev` and on manual dispatch (`workflow_dispatch`) for any branch, so that a developer can run it on a PR branch. The set does not collect coverage, so it does not change the coverage set.

The set has one custom build for each toolchain and C++ standard on each OS. The jobs check that the sdist builds and works with each toolchain. They use one Python version, and they do not test the simulators.

A failure in the toolchain set must be fixed before the next release.

### Release set

Runs on each tag push and on manual dispatch. There is no scheduled run. Only a tag push publishes to PyPI, and only after all tests pass.

The release workflow builds the release files. Then it runs the package test on them, without coverage:

- Wheels: each Python version with each simulator on each OS. `tests/cpp` and `tests/python` compile with the default toolchain of the OS and C++20.
- sdist: a custom build with each toolchain and C++ standard on each OS. These are the same jobs as the toolchain set, on the released sdist. Users can build coconext from the released sdist with any toolchain of tier 2.

### Other checks

- `clang-tidy.yaml` runs `make clang_tidy` on each PR and on each push to `dev`.
- pre-commit.ci runs the `.pre-commit-config.yaml` hooks.

## Job generation

`.github/generate-envs.py` defines each supported value one time: the Python versions, the OSes, the simulators of each OS, the compilers of each OS, and the C++ standards. Each job set is a function that makes its jobs from these lists by the rules above. To add or remove a supported value, change its list.

The script checks only the rules that the lists do not make true by themselves: each simulator and OS pair is in the coverage set, and each Python version is in the coverage set.

A change to a supported value can also need a change outside the script:

- Python version: `requires-python` in `pyproject.toml` and the maximum version in `setup.py`.
- Simulator: an install step and a version pin in `regression-tests.yaml`.
- Compiler: an install step, if the runner image does not have it.
- OS: the runner setup steps, the simulator install steps, and `build` in the cibuildwheel configuration in `pyproject.toml`.

## Rejected alternatives

- Compile the dev tests against the installed header copy, and rewrite the paths with `-ffile-prefix-map` (`1bed786a`). gcovr expects coverage of the source files and has no path mapping. The rewrite connects the dev tests to the install layout through a compiler flag, and the tests compile a copy of the headers that is out of date until the next install. The package set now checks the installed package.
- Map the installed paths with a Codecov path fix (`2824782a`). The gcovr filters removed the installed paths before the upload, so the fix had no effect. It also mapped `coconext_nb` to the wrong source directory.
- Add `tests/cpp` and `tests/python` as subdirectories of the main CMake project. This makes `pip install -e .` build the tests and get their dependencies. The package test needs `tests/cpp` and `tests/python` as standalone projects that use an installed package.
- Collect coverage in all jobs. Most jobs add no coverage data, and the PR must wait for them.
- Select the coverage jobs from the changed files. The coverage then changes from PR to PR and between a PR and `dev`.
- Test tier 2 on each PR. Tier 2 must work on `dev` and in each release, not on each PR. Its jobs make each PR wait longer.
- Build release files with more than one toolchain or C++ standard. PyPI has one wheel for each Python version and OS, so the other builds are never distributed.
- Test tier 2 with dev builds from the source tree. A dev build does not use the sdist, so it does not show that the uploaded files build with that toolchain. The cost is that `-Werror` is not checked with the other toolchains.
- Cross the sdist toolchains with each Python version or each simulator in the release. The sdist jobs check that the package builds with each toolchain. The wheel jobs test the Python versions and the simulators.
- Run the full matrix on a weekly schedule. Nobody reads the results. A manual dispatch of the release workflow does the same work when a person needs it.
- Test each Python version in the package set. The coverage set finds the Python-dependent errors.
- Run only the oldest, the newest, and the free-threaded Python versions in the coverage set. The middle versions also have version-conditional code and compatibility differences, and their coverage must be in the report.
- Install simulators from the Ubuntu packages. The packages are not the most recent releases.
- Test a GHDL nightly build. The coverage then changes between PRs without a commit.
- List each job in this document. The list copies the output of `generate-envs.py`, so each change must edit two places, and the two can disagree. This document records the rules.
- Check each rule of this document in `generate-envs.py`. Most rules are true because the script makes the sets from the lists, and each check is one more thing to change when a rule changes.

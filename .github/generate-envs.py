#!/usr/bin/env python3

"""Generate the CI jobs of a job set.

The job sets and their rules are described in docs/design/test-plan.md.
"""

from __future__ import annotations

import argparse
import json
import sys
from typing import Any, Callable

PYTHON_VERSIONS = [
    "3.9",
    "3.10",
    "3.11",
    "3.12",
    "3.13",
    "3.14",
    "3.14t",
    "3.15",
    "3.15t",
]

CXX_STANDARDS = ["20", "23"]

SIMULATORS: dict[str, dict[str, str]] = {
    "icarus": {"toplevel_lang": "verilog", "simulator-version": "v13_0"},
    "ghdl": {
        "toplevel_lang": "vhdl",
        "vhdl-gpi-interface": "vpi",
        "simulator-version": "5.1.1",
    },
    "nvc": {"toplevel_lang": "vhdl", "simulator-version": "1.23.1"},
    "verilator": {"toplevel_lang": "verilog", "simulator-version": "v5.052"},
}

COMPILERS: dict[str, dict[str, str]] = {
    "gcc": {"cc": "gcc", "cxx": "g++", "gcov": "gcov"},
    "clang": {"cc": "clang", "cxx": "clang++", "gcov": "llvm-cov gcov"},
    "apple-clang": {"cc": "clang", "cxx": "clang++", "gcov": "gcov"},
}

# The first compiler of each OS is its default toolchain.
OSES: dict[str, dict[str, Any]] = {
    "linux": {
        "runner": "ubuntu-24.04",
        "wheel-platform": "manylinux_x86_64",
        "compilers": ["gcc", "clang"],
        "simulators": ["icarus", "ghdl", "nvc", "verilator"],
    },
    "macos": {
        "runner": "macos-26",
        "wheel-platform": "macosx_arm64",
        "compilers": ["apple-clang"],
        "simulators": ["icarus", "nvc", "verilator"],
    },
}

OLDEST_PYTHON = PYTHON_VERSIONS[0]
NEWEST_PYTHON = [v for v in PYTHON_VERSIONS if not v.endswith("t")][-1]
NEWEST_FREE_THREADED_PYTHON = [v for v in PYTHON_VERSIONS if v.endswith("t")][-1]
DEFAULT_CXX_STANDARD = CXX_STANDARDS[0]


def python_tuple(version: str) -> tuple[int, ...]:
    return tuple(int(part) for part in version.rstrip("t").split("."))


def make_job(
    *,
    os: str,
    python: str,
    simulator: str,
    mode: str,
    compiler: str | None = None,
    cxx_standard: str = DEFAULT_CXX_STANDARD,
) -> dict[str, Any]:
    default_compiler: str = OSES[os]["compilers"][0]
    if compiler is None:
        compiler = default_compiler
    job: dict[str, Any] = {
        "os": OSES[os]["runner"],
        "python-version": python,
        "simulator": simulator,
        **SIMULATORS[simulator],
        **COMPILERS[compiler],
        "compiler": compiler,
        "cxx-standard": cxx_standard,
        "mode": mode,
        "make-targets": "dev_tests" if mode == "dev" else "release_test",
        "coverage": mode == "dev",
        "check-stubs": mode == "dev" and python_tuple(python) >= (3, 10),
    }

    name_parts = [f"Python {python}", simulator]
    if os != "linux":
        name_parts.append(os)
    if compiler != default_compiler:
        name_parts.append(compiler)
    if cxx_standard != DEFAULT_CXX_STANDARD:
        name_parts.append(f"C++{cxx_standard}")
    if mode != "dev":
        name_parts.append(mode)
    job["name"] = " | ".join(name_parts)
    return job


def coverage_set() -> list[dict[str, Any]]:
    linux_simulators = OSES["linux"]["simulators"]
    jobs = [
        make_job(
            os="linux",
            python=python,
            simulator=linux_simulators[i % len(linux_simulators)],
            mode="dev",
        )
        for i, python in enumerate(PYTHON_VERSIONS)
    ]
    macos_pythons = [OLDEST_PYTHON, NEWEST_PYTHON, NEWEST_FREE_THREADED_PYTHON]
    jobs += [
        make_job(os="macos", python=python, simulator=simulator, mode="dev")
        for simulator, python in zip(OSES["macos"]["simulators"], macos_pythons)
    ]

    covered_pythons = {job["python-version"] for job in jobs}
    assert covered_pythons == set(PYTHON_VERSIONS), "each Python version must run"
    covered_simulators = {(job["os"], job["simulator"]) for job in jobs}
    for os_info in OSES.values():
        for simulator in os_info["simulators"]:
            assert (os_info["runner"], simulator) in covered_simulators, (
                f"{simulator} on {os_info['runner']} must run"
            )
    return jobs


def package_set() -> list[dict[str, Any]]:
    jobs = [
        make_job(
            os=os,
            python=NEWEST_PYTHON,
            simulator=os_info["simulators"][0],
            mode="wheel",
        )
        for os, os_info in OSES.items()
    ]
    jobs.append(
        make_job(
            os="linux",
            python=NEWEST_PYTHON,
            simulator=OSES["linux"]["simulators"][0],
            mode="sdist",
        )
    )
    return jobs


def toolchain_set() -> list[dict[str, Any]]:
    jobs = []
    for os, os_info in OSES.items():
        toolchains = [
            (compiler, cxx_standard)
            for compiler in os_info["compilers"]
            for cxx_standard in CXX_STANDARDS
        ]
        simulators = os_info["simulators"]
        jobs += [
            make_job(
                os=os,
                python=NEWEST_PYTHON,
                simulator=simulators[i % len(simulators)],
                mode="sdist",
                compiler=compiler,
                cxx_standard=cxx_standard,
            )
            for i, (compiler, cxx_standard) in enumerate(toolchains)
        ]
    return jobs


def release_set() -> list[dict[str, Any]]:
    jobs = [
        make_job(os=os, python=python, simulator=simulator, mode="wheel")
        for os, os_info in OSES.items()
        for python in PYTHON_VERSIONS
        for simulator in os_info["simulators"]
    ]
    return jobs + toolchain_set()


JOB_SETS: dict[str, Callable[[], list[dict[str, Any]]]] = {
    "coverage": coverage_set,
    "package": package_set,
    "toolchain": toolchain_set,
    "release": release_set,
}


def wheel_build(job_set: str) -> dict[str, Any]:
    """The runners that build wheels, and the cibuildwheel selector for the job set.

    An empty selector builds all wheels of the cibuildwheel configuration.
    """
    if job_set == "package":
        python = NEWEST_PYTHON.replace(".", "")
        selector = " ".join(
            f"cp{python}-{os_info['wheel-platform']}" for os_info in OSES.values()
        )
    else:
        selector = ""
    return {
        "runners": [os_info["runner"] for os_info in OSES.values()],
        "selector": selector,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("job_set", choices=JOB_SETS)
    parser.add_argument("--output-format", choices=("gha", "json"), default="json")
    parser.add_argument(
        "--gha-output-file",
        type=argparse.FileType("a", encoding="utf-8"),
        help="The $GITHUB_OUTPUT file.",
    )
    args = parser.parse_args()

    envs = JOB_SETS[args.job_set]()
    build = wheel_build(args.job_set)

    if args.output_format == "gha":
        assert args.gha_output_file is not None
        print(f"envs={json.dumps(envs)}", file=args.gha_output_file)
        print(
            f"wheel-runners={json.dumps(build['runners'])}",
            file=args.gha_output_file,
        )
        print(f"wheel-selector={build['selector']}", file=args.gha_output_file)
        print("Generated the following test configurations:")

    print(json.dumps(envs, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())

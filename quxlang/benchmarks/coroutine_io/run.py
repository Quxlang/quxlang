#!/usr/bin/env python3
"""Measure Quxlang and Go I/O throughput as the number of live tasks increases."""

import argparse
import json
import os
from pathlib import Path
import platform
import resource
import shutil
import statistics
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parent
REPOSITORY = ROOT.parents[2]
sys.path.insert(0, str(ROOT.parent))
from measurement import measure_case, minimum_seconds

WORKLOADS = ("file-read", "file-write", "tcp-echo")
PAGE_SIZE = 4096
DEFAULT_CONCURRENCY = (1, 16, 64, 256, 1024, 4096)


class SampleFailure(RuntimeError):
    """A workload did not complete or verify at the selected concurrency."""


def positive_integer(value):
    number = int(value)
    if number < 1:
        raise argparse.ArgumentTypeError("expected a positive integer")
    return number


def tcp_descriptor_limit(concurrencies):
    """Raise the soft limit so each TCP sample can open both ends of every connection."""
    soft, hard = resource.getrlimit(resource.RLIMIT_NOFILE)
    needed = 2 * max(concurrencies) + 32
    if soft != resource.RLIM_INFINITY and soft < needed:
        target = needed if hard == resource.RLIM_INFINITY else min(needed, hard)
        try:
            resource.setrlimit(resource.RLIMIT_NOFILE, (target, hard))
            soft = target
        except (ValueError, OSError) as error:
            print(f"Could not raise the descriptor limit: {error}", file=sys.stderr)
    return soft


def build_binaries(qxc, work_dir, bundle, target_os, cpu):
    standard_modules = REPOSITORY / "quxlang/tests/testdata/testbundle/modules"
    for name in ("system", "posix", "runtime", "std", "io", "process", "net"):
        shutil.copytree(standard_modules / name, bundle / "modules" / name)
    shutil.copytree(ROOT / "modules/main", bundle / "modules/main")
    config = (ROOT / "qxcbuild.yml").read_text()
    config = config.replace("platform: macos", f"platform: {target_os}")
    config = config.replace("cpu: ARM64", f"cpu: {cpu}")
    (bundle / "qxcbuild.yml").write_text(config)

    quxlang_output = work_dir / "quxlang"
    binaries = {"quxlang": quxlang_output / "output/coroutine_io", "go": work_dir / "go"}
    commands = {
        "quxlang": [str(qxc), "build", str(bundle), str(quxlang_output), "native"],
        "go": ["go", "build", "-o", str(binaries["go"]), str(ROOT / "main.go")],
    }
    go_environment = dict(os.environ, GOCACHE=str(work_dir / "go-cache"))
    for name, command in commands.items():
        log_path = work_dir / f"{name}-build.log"
        with log_path.open("w") as log:
            result = subprocess.run(
                command, stdout=log, stderr=subprocess.STDOUT,
                env=go_environment if name == "go" else None,
            )
        if result.returncode:
            raise SystemExit(f"{name} build failed. See {log_path}")
    return binaries, commands


def expected_pages(concurrency):
    """Construct the expected file independently of the timed executables."""
    pages = bytearray(PAGE_SIZE * concurrency)
    for index in range(concurrency):
        marker = 1 + index % 251
        pages[index * PAGE_SIZE] = marker
        pages[(index + 1) * PAGE_SIZE - 1] = marker
    return pages


def run_case(binaries, fixture, workload, concurrency, args, descriptor_limit, case_index):
    expected = expected_pages(concurrency) if workload != "tcp-echo" else b""

    def execute(language, iterations):
        if workload == "tcp-echo" and descriptor_limit != resource.RLIM_INFINITY and descriptor_limit < 2 * concurrency + 4:
            raise SampleFailure(f"host descriptor limit is {descriptor_limit}")
        if workload == "file-read":
            fixture.write_bytes(expected)
        elif workload == "file-write":
            fixture.write_bytes(bytes(len(expected)))
        command = [str(binaries[language]), workload, str(concurrency)]
        command.extend((str(iterations), str(fixture)))
        try:
            result = subprocess.run(command, capture_output=True, text=True, timeout=args.timeout)
        except subprocess.TimeoutExpired as error:
            raise SampleFailure(f"exceeded the {args.timeout}s sample limit") from error
        if result.returncode:
            diagnostic = f"{result.stderr}\n{result.stdout}".strip()
            raise SampleFailure(f"exit {result.returncode}: {diagnostic}")
        try:
            backend, workers, nanoseconds = result.stdout.split()
            workers = int(workers)
            elapsed = int(nanoseconds)
        except ValueError as error:
            raise SampleFailure(f"invalid sample output {result.stdout!r}") from error
        if elapsed <= 0 or workers <= 0:
            raise SampleFailure("sample duration and scheduler worker count must be positive")
        if workload == "file-write" and fixture.read_bytes() != expected:
            raise SampleFailure("positioned writes failed fixture verification")
        return {
            "seconds": elapsed / 1e9,
            "nanoseconds": elapsed,
            "backend": backend,
            "scheduler_workers": workers,
        }

    outcomes = {}
    languages = list(binaries)
    if case_index % 2:
        languages.reverse()
    for language in languages:
        try:
            if args.verify_only:
                sample = execute(language, 16)
                outcomes[language] = {"status": "verified", "sample": sample}
                print(f"  {language}: verified with {sample['scheduler_workers']} scheduler workers", flush=True)
                continue
            measurement = measure_case([language], execute, 16, args.repetitions, args.min_seconds)
            operations = measurement["work"] * concurrency
            samples = measurement["samples"][language]
            nanoseconds = statistics.median(sample["nanoseconds"] for sample in samples) / operations
            workers = samples[0]["scheduler_workers"]
            backends = {sample["backend"] for sample in samples}
            if len(backends) != 1 or any(sample["scheduler_workers"] != workers for sample in samples):
                raise SampleFailure("backend or scheduler worker count changed between samples")
            operations_per_second = 1e9 / nanoseconds
            outcomes[language] = {
                "status": "measured",
                **measurement,
                "operations_per_sample": operations,
                "median_ns_per_operation": nanoseconds,
                "median_operations_per_second": operations_per_second,
            }
            print(f"  {language}: {operations_per_second:,.0f} ops/s with {workers} scheduler workers", flush=True)
        except SampleFailure as error:
            outcomes[language] = {"status": "failed", "error": str(error)}
            print(f"  {language}: {error}", flush=True)
    return {
        "workload": workload,
        "concurrency": concurrency,
        "live_tasks": concurrency * (2 if workload == "tcp-echo" else 1),
        "implementations": outcomes,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--qxc", type=Path,
                        default=REPOSITORY / "misc/build/buildspaces/system-clang/quxlang/Release/qxc")
    parser.add_argument("--work-dir", type=Path, default=REPOSITORY / "tmp/coroutine-io")
    parser.add_argument("--workloads", nargs="+", choices=WORKLOADS, default=WORKLOADS)
    parser.add_argument("--concurrency", type=positive_integer, nargs="+", default=DEFAULT_CONCURRENCY)
    parser.add_argument("--repetitions", type=positive_integer, default=3)
    parser.add_argument("--min-seconds", type=minimum_seconds, default=3.0)
    parser.add_argument("--timeout", type=positive_integer, help="optional time limit in seconds per process")
    parser.add_argument("--verify-only", action="store_true", help="check the selected cases with short runs")
    args = parser.parse_args()

    target_os = {"Darwin": "macos", "Linux": "linux"}.get(platform.system())
    cpu = {"arm64": "ARM64", "aarch64": "ARM64", "x86_64": "x64"}.get(platform.machine())
    if not target_os or not cpu or (target_os == "macos" and cpu != "ARM64"):
        parser.error("this benchmark supports macOS ARM64 and Linux ARM64 or x64")
    if not args.qxc.is_file():
        parser.error(f"Release qxc not found at {args.qxc}")
    if shutil.which("go") is None:
        parser.error("go is required")

    workloads = list(dict.fromkeys(args.workloads))
    concurrencies = sorted(set(args.concurrency))
    descriptor_limit = tcp_descriptor_limit(concurrencies) if "tcp-echo" in workloads else None
    work_dir = args.work_dir.resolve()
    work_dir.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="run-", dir=work_dir) as directory:
        run_dir = Path(directory)
        binaries, commands = build_binaries(args.qxc.resolve(), work_dir, run_dir / "bundle", target_os, cpu)
        print(f"{platform.platform()} | Quxlang native worker count | Go runtime defaults", flush=True)
        results = []
        for workload in workloads:
            for concurrency in concurrencies:
                print(f"{workload} concurrency={concurrency:,}", flush=True)
                results.append(run_case(binaries, run_dir / "fixture", workload, concurrency,
                                        args, descriptor_limit, len(results)))

    highest_completed = {
        workload: {
            language: max(
                (row["concurrency"] for row in results if row["workload"] == workload
                 and row["implementations"][language]["status"] != "failed"),
                default=None,
            )
            for language in binaries
        }
        for workload in workloads
    }
    for workload, levels in highest_completed.items():
        print(f"{workload} highest completed: " + ", ".join(
            f"{name} {count:,}" if count is not None else f"{name} none"
            for name, count in levels.items()
        ))
    report = {
        "host": platform.platform(),
        "logical_cpus": os.cpu_count(),
        "go_version": subprocess.check_output(["go", "version"], text=True).strip(),
        "build_commands": commands,
        "tcp_descriptor_limit": descriptor_limit,
        "highest_completed": highest_completed,
        "results": results,
    }
    destination = work_dir / ("verification.json" if args.verify_only else "results.json")
    destination.write_text(json.dumps(report, indent=2) + "\n")
    print(f"Report written to {destination}")
    if any(outcome["status"] == "failed" for row in results for outcome in row["implementations"].values()):
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())

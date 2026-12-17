#!/usr/bin/env python3
"""Build the HTTP Arena server and optional module tests in a single Release QXC job."""

import argparse
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parent
REPOSITORY = ROOT.parents[2]
STANDARD = REPOSITORY / "quxlang/tests/testdata/testbundle/modules"
MODULES = (
    "syscall", "posix", "runtime", "std", "io", "compress", "net", "crypto",
    "tls", "quic", "http", "protobuf", "grpc", "json", "xml",
)


def target(value):
    if not re.fullmatch(r"[a-z]+:[A-Za-z0-9_]+", value):
        raise argparse.ArgumentTypeError("expected PLATFORM:CPU, for example linux:ARM64")
    return tuple(value.split(":"))


def configuration(targets, tests):
    template = (ROOT / "qxcbuild.yml").read_text()
    settings, outputs = template.removeprefix("targets:\n").split("outputs:\n")
    if tests:
        outputs += """  tests:
    target: native
    type: unit_test_suite
    test_modules: [RUNTIME, std, io, compress, net, crypto, tls, quic, http, protobuf, grpc, json, xml]
    backend_llvm_options:
      build_type: Release
"""
    configurations = {}
    binaries = []
    for platform, cpu in targets:
        name = f"{platform}-{cpu.lower()}"
        module_config = settings.replace("  native:", f"  {name}:")
        module_config = module_config.replace("platform: macos", f"platform: {platform}")
        module_config = module_config.replace("cpu: ARM64", f"cpu: {cpu}")
        if name in configurations:
            raise ValueError(f"Duplicate target {name}")
        configurations[name] = module_config
        selected = outputs.replace("target: native", f"target: {name}")
        binaries.append(re.sub(r"^  (\w+):$", rf"  {name}/\1:", selected, flags=re.MULTILINE))
    return "targets:\n" + "".join(configurations.values()) + "outputs:\n" + "".join(binaries)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--qxc", default="qxc", help="Release qxc executable")
    parser.add_argument("--target", type=target, action="append", required=True, help="Repeatable PLATFORM:CPU pair")
    parser.add_argument("--out", type=Path, default=REPOSITORY / "tmp/http_arena")
    parser.add_argument("--tests", action="store_true", help="Also build the module test suites")
    args = parser.parse_args()
    scratch = REPOSITORY / "tmp"
    scratch.mkdir(exist_ok=True)
    args.out.mkdir(exist_ok=True, parents=True)
    with (tempfile.TemporaryDirectory(prefix="http-arena-", dir=scratch) as directory,
          tempfile.TemporaryDirectory(prefix=".build-", dir=args.out) as staging):
        bundle = Path(directory)
        for name in MODULES:
            shutil.copytree(STANDARD / name, bundle / "modules" / name)
        shutil.copytree(ROOT / "modules/main", bundle / "modules/main")
        (bundle / "qxcbuild.yml").write_text(configuration(args.target, args.tests))
        subprocess.run([args.qxc, "build", bundle, staging], check=True)
        # Publish complete executables with fresh file identities, including on repeated native builds.
        for binary in (Path(staging) / "output").glob("*/*"):
            destination = args.out / binary.relative_to(staging)
            destination.parent.mkdir(exist_ok=True, parents=True)
            binary.replace(destination)


if __name__ == "__main__":
    main()

"""Build the off-screen renderer and its ABI and module tests with the host QXC."""

import argparse
import shutil
import subprocess
from pathlib import Path
from tempfile import TemporaryDirectory

import yaml


DIRECTORY = Path(__file__).resolve().parent
PROGRAMS = DIRECTORY.parent / "testdata/programs"
SHARED_MODULES = DIRECTORY.parent / "testdata/testbundle/modules"
MODULES = ("RUNTIME", "system", "posix", "std", "io", "process", "compress", "png", "dynamic", "xdl", "offscreen")


def prepare_bundle(source, configuration, selected):
    """Select the original target settings and the module sources used by these outputs."""
    targets = {}
    outputs = {}
    modules = source / "modules"
    shutil.copytree(DIRECTORY / "abi", modules / "abi")
    shutil.copytree(PROGRAMS / "modules/offscreen_main", modules / "offscreen_main")
    for name in selected:
        target = configuration["targets"][name]
        target["modules"] = {key: target["modules"][key] for key in MODULES}
        for module in target["modules"].values():
            path = module["source"]
            if not (modules / path).exists():
                shutil.copytree(SHARED_MODULES / path, modules / path)
        target["modules"]["abi"] = {"source": "abi"}
        targets[name] = target
        for executable in ("offscreen", "abi"):
            outputs[f"{name}/{executable}"] = {
                "target": name,
                "type": "executable",
                "main_module": executable,
                "backend_llvm_options": {"build_type": "Release"},
            }
        outputs[f"{name}/tests"] = {
            "target": name,
            "type": "unit_test_suite",
            "test_modules": ["compress", "png", "dynamic", "xdl"],
            "backend_llvm_options": {"build_type": "Quick"},
        }
    (source / "qxcbuild.yml").write_text(yaml.safe_dump({"targets": targets, "outputs": outputs}))


def main():
    configuration = yaml.safe_load((PROGRAMS / "qxcbuild.yml").read_text())
    supported = [name for name, target in configuration["targets"].items() if "offscreen" in target["modules"]]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("targets", nargs="+", choices=supported)
    parser.add_argument("--qxc", default="qxc")
    parser.add_argument("--output", type=Path, default=DIRECTORY.parents[2] / "tmp/offscreen")
    arguments = parser.parse_args()
    arguments.output.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=arguments.output) as temporary:
        prepare_bundle(Path(temporary), configuration, arguments.targets)
        subprocess.run([arguments.qxc, "build", temporary, arguments.output], check=True)


if __name__ == "__main__":
    main()

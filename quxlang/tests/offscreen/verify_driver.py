"""Verify a static Quxlang Vulkan render and its Linux process trace."""

import argparse
import filecmp
import re
import subprocess
from pathlib import Path
from tempfile import TemporaryDirectory

from verify import static_executable, verify_coast


SYSTEM_LIBRARY = re.compile(
    r'(?:/|")(?:lib(?:c|m|mvec|dl|rt|pthread|resolv|util|vulkan)\.so(?:\.|["\s>])|'
    r'ld-linux|ld-musl|libc\.musl|lib(?:c|m|pthread|dl|rt)-[0-9])'
)


def verify_trace(path):
    """Require one execution and shared-process threads throughout the render."""
    executions = 0
    threads = 0
    with path.open(encoding="utf-8", errors="replace") as stream:
        for line in stream:
            if re.search(r"\bexecve(?:at)?\(", line):
                executions += 1
            if re.search(r"\b(?:clone3?|v?fork)\(", line):
                if "CLONE_THREAD" not in line:
                    raise ValueError(f"Unexpected child process in {line.rstrip()}")
                threads += 1
            if re.search(r"\bopen(?:at2?)?\(", line) and SYSTEM_LIBRARY.search(line):
                raise ValueError(f"Unexpected system library in {line.rstrip()}")
    if executions != 1:
        raise ValueError(f"Expected one execution, observed {executions}")
    print(f"Verified one program execution and {threads} thread creations in {path}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("renderer", type=Path)
    parser.add_argument("driver", type=Path)
    parser.add_argument("scene", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("-L", "--directory", type=Path, action="append", default=[])
    parser.add_argument("--preload", type=Path, action="append", default=[])
    parser.add_argument("--reference", type=Path, help="Require a byte-for-byte match to this PNG")
    options = parser.parse_args()
    if options.output.suffix.lower() != ".png":
        parser.error("The output path must end in .png")
    command = [static_executable(options.renderer)]
    for directory in options.directory:
        command.extend(["-L", directory])
    for preload in options.preload:
        command.extend(["--preload", preload])

    with TemporaryDirectory(dir=options.output.parent) as temporary:
        image = Path(temporary) / options.output.name
        trace = Path(temporary) / "process.log"
        calls = "%process,%file,ioctl"
        subprocess.run(
            ["strace", "-f", "-qq", "-yy", "-s", "4096", "-e", f"trace={calls}", "-o", trace,
             *command, options.driver, image, options.scene],
            check=True,
        )
        verify_trace(trace)
        verify_coast(image)
        if options.reference is not None and not filecmp.cmp(image, options.reference, shallow=False):
            raise ValueError(f"Image differs from {options.reference}")
        trace.replace(options.output.with_suffix(".strace"))
        image.replace(options.output)


if __name__ == "__main__":
    main()

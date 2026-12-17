"""Run the Linux ABI tests and verify the pixels read back from a Vulkan color attachment."""

import hashlib
import subprocess
from pathlib import Path
from tempfile import TemporaryDirectory

from PIL import Image, ImageStat


LIBRARIES = Path(__file__).resolve().parent
PIXEL_DIGEST = "c08faca3543bfb6aeac88fe5314afd11af94350199d13cc9dafc1a510c29526c"


def static_executable(program):
    """Require a static executable without a system interpreter or dependencies."""
    path = Path.cwd() / program
    headers = subprocess.check_output(["readelf", "-lWd", path], text=True)
    if "INTERP" in headers or "(NEEDED)" in headers:
        raise ValueError(f"{program} depends on a host dynamic linker")
    return path


def verify_image(output, size):
    """Check the chunk checksums, layout and alpha channel before examining the colors."""
    with Image.open(output, formats=["PNG"]) as image:
        image.verify()
    with Image.open(output, formats=["PNG"]) as image:
        if image.mode != "RGBA" or image.size != size or image.getextrema()[3] != (255, 255):
            raise ValueError(f"Unexpected image layout {image.mode} {image.size}")
        return image


def verify_asset_errors(command, directory):
    """Reject malformed triangle and shader data before opening the destination."""
    output = directory / "rejected.png"
    vertices = directory / "coast.bin"
    for name in ("shadow.vert", "coast.vert", "coast.frag"):
        (directory / f"{name}.spv").write_bytes(bytes(20))
    for data, diagnostic in ((bytes(1), "Invalid triangle buffer"), (bytes(12 * 48), "Expected a SPIR-V module")):
        vertices.write_bytes(data)
        result = subprocess.run([*command, output, directory], capture_output=True, text=True, timeout=30)
        if result.returncode != 1 or diagnostic not in result.stdout or output.exists():
            raise ValueError(f"Expected {diagnostic}, received {result}")


def verify_coast(output):
    """Allow small differences in floating-point shading and multisample coverage."""
    image = verify_image(output, (1920, 1200))
    regions = {
        "sun": ((1412, 240, 1512, 340), (248, 248, 215)),
        "lantern": ((664, 185, 745, 235), (219, 196, 90)),
        "tower stripe": ((658, 373, 752, 432), (198, 50, 47)),
        "roof": ((827, 531, 977, 588), (223, 57, 54)),
        "pine": ((460, 466, 487, 559), (33, 97, 99)),
        "cliff": ((573, 764, 790, 879), (71, 60, 87)),
        "shadow on water": ((64, 872, 119, 928), (18, 61, 94)),
        "sail": ((1641, 830, 1682, 900), (212, 202, 194)),
        "boat reflection": ((1570, 1030, 1740, 1170), (71, 120, 130)),
        "sunlight on water": ((1430, 540, 1543, 645), (253, 243, 210)),
    }
    for name, (bounds, expected) in regions.items():
        actual = ImageStat.Stat(image.crop(bounds)).mean[:3]
        if any(abs(a - b) > 5 for a, b in zip(actual, expected)):
            raise ValueError(f"Unexpected color in {name}, measured {actual} and expected {expected}")
    print(f"Verified {output.name} with pixel SHA-256 {hashlib.sha256(image.tobytes()).hexdigest()}")


def main():
    subprocess.run([static_executable("tests")], check=True, timeout=90)
    subprocess.run(
        [static_executable("abi"), LIBRARIES / "libstate.so", LIBRARIES / "client.so"],
        check=True, timeout=90,
    )
    renderer = static_executable("offscreen")
    driver = LIBRARIES / "libvk_swiftshader.so"
    with TemporaryDirectory(dir=Path.cwd()) as temporary:
        output = Path(temporary) / "sunset.png"
        missing = Path(temporary) / "missing.so"
        result = subprocess.run([renderer, "-L", LIBRARIES, missing, output], capture_output=True, text=True, timeout=10)
        if result.returncode != 1 or str(missing) not in result.stdout or output.exists():
            raise ValueError(f"Unexpected handling of a missing dependency {result}")
        command = [renderer, "-L", LIBRARIES, driver]
        verify_asset_errors(command, Path(temporary))
        subprocess.run([*command, output], check=True, timeout=90)
        digest = hashlib.sha256(verify_image(output, (640, 400)).tobytes()).hexdigest()
        if digest != PIXEL_DIGEST:
            raise ValueError(f"Unexpected RGBA pixel digest {digest}")
        coast = Path(temporary) / "coast.png"
        subprocess.run([*command, coast, LIBRARIES / "coast"], check=True, timeout=90)
        verify_coast(coast)
        output.replace(output.name)
        coast.replace(coast.name)
    print(f"Verified sunset.png with pixel SHA-256 {PIXEL_DIGEST}")


if __name__ == "__main__":
    main()

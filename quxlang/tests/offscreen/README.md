# Static Linux off-screen Vulkan test

A static Quxlang executable loads a Vulkan ICD and its dependencies through
`xdl::loader`. The driver imports glibc symbols from the Quxlang process.
XDL supplies the C, math, pthread and dynamic linking interfaces used by
the example. The executable runs with `ENVIRONMENT_IS_STATIC` true and
requires no system dynamic linker, glibc libraries or Vulkan loader.

The example negotiates the driver interface and resolves
`vk_icdGetInstanceProcAddr` from the ICD. Each render copies an RGBA8
attachment to a host-coherent buffer. The Quxlang PNG encoder reads the
pixels directly from that buffer.

## Building and testing with SwiftShader

The host build requires Python 3, PyYAML and a Release QXC. The following
commands run from the repository root on an ARM64 host with Docker.

```sh
python3 quxlang/tests/offscreen/build.py \
  --qxc misc/build/buildspaces/system-clang/quxlang/Release/qxc linux-arm64
docker build -t quxlang-offscreen:bookworm quxlang/tests/offscreen
docker run --rm --network none --user "$(id -u):$(id -g)" \
  -v "$PWD/tmp/offscreen/output/linux-arm64:/output" quxlang-offscreen:bookworm
```

The verifier writes both images to `tmp/offscreen/output/linux-arm64/`.

| File | Size | Scene |
| --- | --- | --- |
| `coast.png` | 1920 × 1200 | A lighthouse, a wooded island and a sailboat with shadows and reflections. |
| `sunset.png` | 640 × 400 | A pixel-art sunset drawn with rectangular attachment clears. |

The equivalent x86-64 target and output directory use `linux-x64`. The
build accepts both names in a single invocation and uses the settings
from the [program bundle](../testdata/programs/qxcbuild.yml). The executable, container and shared objects
must have matching architectures.

The Docker image contains Debian 12 Chromium's SwiftShader driver and
`libgcc_s.so.1`. SwiftShader executes Vulkan commands on the CPU. The test
requires no window system, GPU device or network access at run time.

## Testing with Mesa Lavapipe

The `lavapipe` stage installs Ubuntu 24.04's CPU Vulkan driver and the
Linux trace verifier. The following commands use the ARM64 build from the
previous section.

```sh
docker build --target lavapipe -t quxlang-offscreen:lavapipe quxlang/tests/offscreen
docker run --rm --network none --user "$(id -u):$(id -g)" \
  -v "$PWD/tmp/offscreen/output/linux-arm64:/output" quxlang-offscreen:lavapipe
```

The output directory receives `lavapipe.png` and `lavapipe.strace`. The
trace covers the renderer and all the driver threads it starts.

## Running a driver

The command accepts a driver path, a PNG destination and an optional scene
directory. Omitting the directory selects the sunset. Each `-L` adds a
trusted directory for recursive `DT_NEEDED` lookup. Each `--preload` loads
a library immediately, using the directories registered so far. A driver
can then obtain a handle to that library with `dlopen`.

```sh
./offscreen -L "$libraries" "$driver" coast.png "$scene"
./offscreen -L "$libraries" "$driver" sunset.png
```

The Docker build prepares the scene assets independently of the CPU
architecture. The following commands copy them into a local directory.

```sh
docker run --rm --network none --entrypoint tar quxlang-offscreen:bookworm \
  -C /opt/offscreen -cf - coast | tar -xf -
```

### Mesa on Linux and WSL

On Ubuntu 26.04 x86-64, the Mesa Vulkan package supplies Lavapipe. Its
dependency directory contains LLVM and the other shared libraries used
by the driver. The following commands run in Linux with the executable
and scene directory in the working directory.

```sh
libraries=/usr/lib/x86_64-linux-gnu
./offscreen -L "$libraries" "$libraries/libvulkan_lvp.so" lavapipe.png coast
```

Mesa Dozen translates Vulkan to Direct3D 12 on WSL. The tested setup uses
Mesa 26.0.8 built with `-Dvulkan-drivers=microsoft-experimental`, WSL's
DXCore and Direct3D libraries, OpenSSL and the AMD driver exposed by
Windows. The variable `amd_driver` names the installed `amdxc64.so` and
`dozen` names the built `libvulkan_dzn.so`. The driver reports that it
is a testing implementation without Vulkan conformance.

```sh
wsl=/usr/lib/wsl/lib
./offscreen -L "$libraries" \
  --preload "$wsl/libdxcore.so" --preload "$wsl/libd3d12.so" \
  --preload "$wsl/libd3d12core.so" --preload "$libraries/libssl.so.3" \
  --preload "$amd_driver" "$dozen" radeon.png coast
```

### Verifying a Linux driver

The standalone verifier requires Python 3 with Pillow, `readelf` and
`strace`. It checks the executable for an ELF interpreter and dynamic
dependencies, traces the process and its threads, rejects attempts to
open system runtime or Vulkan loader libraries and verifies the coast
image. The optional `--reference` argument requires a byte-for-byte PNG
match. The verifier saves the trace beside the PNG with a `.strace`
extension. The `-L` and `--preload` options select dependencies for the
driver.

```sh
python3 quxlang/tests/offscreen/verify_driver.py -L "$libraries" \
  ./offscreen "$libraries/libvulkan_lvp.so" coast verified.png
```

## 3D scene

The first stage of the Dockerfile prepares the scene directory.
`coast/geometry.py` constructs the mesh and writes `coast.bin` as a list
of triangles. Each vertex contains three little-endian vectors of four
32-bit floats. The vectors hold the position and material, the normal and
ambient visibility, and the color and emission. A sky triangle and two
water triangles follow the solid geometry. The build compiles `shadow.vert`,
`coast.vert` and `coast.frag` with `glslangValidator` and checks each
`.spv` file with `spirv-val`. Both camera projections use `camera.glsl`.

The Quxlang code in
[`landscape.qxs`](../testdata/programs/modules/offscreen_main/sources/landscape.qxs)
uploads the vertices and records three draws in one command buffer.

1. The depth pass renders the solids from the light into a 2048 × 2048
   shadow map. The fragment shader averages nine depth comparisons.
2. The reflection pass mirrors the scene across the water plane and renders
   it into a 960 × 600 texture.
3. The main pass draws the solids, sky and sea with depth testing and four
   samples per pixel. The water shader offsets reflection coordinates to
   simulate ripples. Vulkan resolves the color samples before readback.

The device must support sampled `D32_SFLOAT` depth images, four-sample
depth and RGBA8 color attachments and host-coherent buffers.

## Coverage and limits

The container runs the `compress`, `png`, `dynamic` and `xdl` module suites.
The C integration test loads two shared objects. The client imports an aligned
thread-local variable from a versioned dependency and starts a pthread.
The tests cover symbol versions, weak imports, dependency scopes, the
glibc stream and character table layouts, C variadic argument passing,
context restoration, math imports and constructor and destructor order.
The worker exercises independent TLS, mutexes, condition variables, key
destruction, once initialization, read-write locks and reusable barriers.

The verifier checks rejection of missing libraries, truncated triangles
and malformed shader headers. Pillow checks each PNG's structure,
dimensions and opacity. The sunset has a fixed SHA-256 digest over all
1,024,000 decoded RGBA bytes. The coast test compares average colors in
ten regions with a tolerance of five levels per channel to accommodate
differences in floating-point shading.

The executable runs native code with the process's privileges. The
application must trust each driver, dependency, directory and shader.
Import requirements vary by driver and release. XDL rejects unresolved
strong imports unless the application's extension supplies an address.
The example provides named diagnostic entries for known functions in
unused code paths. Calling one terminates the process with status 125.
General glibc compatibility, window-system integration and cross-library
C++ exception unwinding are outside this test's scope.

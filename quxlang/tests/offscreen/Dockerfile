FROM debian:bookworm-slim AS scene

WORKDIR /scene
RUN apt-get update && apt-get install -y --no-install-recommends python3 glslang-tools spirv-tools
COPY coast/ ./
RUN python3 geometry.py && \
    for shader in coast.vert coast.frag shadow.vert; do \
        glslangValidator -V --target-env vulkan1.0 "$shader" -o "$shader.spv" && \
        spirv-val --target-env vulkan1.0 "$shader.spv" || exit 1; \
    done

FROM ubuntu:24.04 AS lavapipe

WORKDIR /opt/offscreen
RUN apt-get update && \
    DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
        mesa-vulkan-drivers binutils python3-pil strace && \
    ln -s "$(dirname /usr/lib/*/libvulkan_lvp.so)" libraries
COPY --from=scene /scene/coast.bin /scene/*.spv ./coast/
COPY verify.py verify_driver.py ./
ENV HOME=/tmp
WORKDIR /output
ENTRYPOINT ["python3", "-B", "/opt/offscreen/verify_driver.py", "-L", "/opt/offscreen/libraries", \
    "/output/offscreen", "/opt/offscreen/libraries/libvulkan_lvp.so", "/opt/offscreen/coast", "/output/lavapipe.png"]

FROM debian:bookworm-slim AS swiftshader

WORKDIR /opt/offscreen
RUN apt-get update && \
    apt-get install -y --no-install-recommends binutils gcc libc6-dev python3-pil && \
    cd /tmp && apt-get download chromium-common && \
    dpkg-deb -x chromium-common_*.deb chromium && \
    cp chromium/usr/lib/chromium/libvk_swiftshader.so /opt/offscreen/ && \
    cp -L "$(gcc -print-file-name=libgcc_s.so.1)" /opt/offscreen/libgcc_s.so.1 && \
    rm -rf chromium chromium-common_*.deb /var/lib/apt/lists/*

COPY state.c state.map client.c ./
RUN gcc -std=c17 -O2 -fPIC -shared -Wl,-soname,libstate.so,--version-script=state.map state.c -o libstate.so && \
    gcc -std=c17 -O2 -fPIC -shared -fno-builtin -fstack-protector-strong -Wl,-z,now,-z,relro \
        client.c -L. -lstate -pthread -lm -o client.so

COPY --from=scene /scene/coast.bin /scene/*.spv ./coast/
COPY verify.py ./
WORKDIR /output
ENTRYPOINT ["python3", "/opt/offscreen/verify.py"]

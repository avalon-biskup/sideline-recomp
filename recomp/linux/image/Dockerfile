# Cross-build environment: arm64 or amd64 host -> x86-64 Linux. Ubuntu 22.04 base so the result runs on 22.04 (glibc 2.35) and later.
FROM ubuntu:22.04
RUN set -e; . /etc/os-release; rm -f /etc/apt/sources.list /etc/apt/sources.list.d/*; \
  K=/usr/share/keyrings/ubuntu-archive-keyring.gpg; \
  for s in "" -updates; do echo "deb [arch=amd64 signed-by=$K] http://archive.ubuntu.com/ubuntu $VERSION_CODENAME$s main universe"; echo "deb [arch=arm64 signed-by=$K] http://ports.ubuntu.com/ubuntu-ports $VERSION_CODENAME$s main universe"; done > /etc/apt/sources.list; \
  dpkg --add-architecture amd64; apt-get update -q
RUN DEBIAN_FRONTEND=noninteractive apt-get install -qy --no-install-recommends clang lld llvm cmake ninja-build pkg-config squashfs-tools file fonts-dejavu-core libstb-dev libwayland-bin \
  libc6-dev:amd64 libgcc-12-dev:amd64 linux-libc-dev:amd64 \
  libx11-dev:amd64 libxext-dev:amd64 libxcursor-dev:amd64 libxi-dev:amd64 libxrandr-dev:amd64 libxss-dev:amd64 libxfixes-dev:amd64 \
  libwayland-dev:amd64 libxkbcommon-dev:amd64 libdecor-0-dev:amd64 libegl-dev:amd64 libgl-dev:amd64 libgles-dev:amd64 libdrm-dev:amd64 libgbm-dev:amd64 \
  libpulse-dev:amd64 libpipewire-0.3-dev:amd64 libasound2-dev:amd64 libudev-dev:amd64 libdbus-1-dev:amd64
COPY SDL2-2.32.10.tar.gz x86_64.cmake /opt/
# static SDL2; X11, Wayland, PipeWire, PulseAudio, ALSA, udev... are loaded at run time only if the system has them
RUN set -e; cd /opt; tar xzf SDL2-2.32.10.tar.gz; export PKG_CONFIG_LIBDIR=/usr/lib/x86_64-linux-gnu/pkgconfig:/usr/share/pkgconfig; \
  cmake -G Ninja -S SDL2-2.32.10 -B sdlb -DCMAKE_TOOLCHAIN_FILE=/opt/x86_64.cmake -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/opt/sdl -DSDL_STATIC=ON -DSDL_SHARED=OFF -DSDL_TEST=OFF > sdl.log; \
  grep -E "SDL_(X11|WAYLAND|PIPEWIRE|PULSEAUDIO|ALSA|LIBUDEV|KMSDRM|HIDAPI|DBUS|WAYLAND_LIBDECOR)[A-Z_]* .*:" sdl.log || true; ninja -C sdlb install >> sdl.log; rm -r sdlb SDL2-2.32.10

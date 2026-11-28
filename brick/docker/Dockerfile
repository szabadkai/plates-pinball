# Native arm64 build box matching the Brick's userland (glibc 2.28, gcc 8), the same
# base the MinUI tg5040 toolchain uses on aarch64 hosts. GL is loaded at run time
# through SDL, so only SDL2 headers and the libSDL2 link stub are needed.
FROM --platform=linux/arm64 debian/eol:buster-slim
RUN apt-get update && apt-get install -y --no-install-recommends g++ make libsdl2-dev binutils && rm -rf /var/lib/apt/lists/*

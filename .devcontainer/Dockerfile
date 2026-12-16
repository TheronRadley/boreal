FROM ubuntu:24.04
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential gcc-multilib nasm grub-pc-bin grub-common xorriso mtools \
    qemu-system-x86 python3 git gdb gcovr clang clang-format cppcheck libclang-rt-dev ca-certificates \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /workspaces/boreal

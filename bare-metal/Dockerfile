# Cross toolchain, QEMU and Python for building, testing and running the
# kernel: docker build -t rtos-arm - < Dockerfile
FROM debian:trixie-slim
RUN apt-get update && apt-get install -y --no-install-recommends \
        gcc-arm-none-eabi libnewlib-arm-none-eabi qemu-system-arm \
        make gcc libc6-dev python3 \
    && rm -rf /var/lib/apt/lists/*

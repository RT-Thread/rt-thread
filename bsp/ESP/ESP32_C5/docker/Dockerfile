FROM ubuntu:22.04

ARG HTTP_PROXY
ARG HTTPS_PROXY
ENV http_proxy=${HTTP_PROXY}
ENV https_proxy=${HTTPS_PROXY}

RUN apt update && \
    apt install -y --no-install-recommends \
        sudo git wget python3 python3-pip scons xz-utils ca-certificates && \
    pip3 install esptool && \
    useradd -m dev && \
    echo "dev ALL=(ALL) NOPASSWD:ALL" >> /etc/sudoers

USER dev
WORKDIR /home/dev

RUN wget -q https://github.com/espressif/crosstool-NG/releases/download/esp-15.2.0_20251204/riscv32-esp-elf-15.2.0_20251204-x86_64-linux-gnu.tar.xz && \
    sudo tar -xf riscv32-esp-elf-15.2.0_20251204-x86_64-linux-gnu.tar.xz -C /opt && \
    rm riscv32-esp-elf-15.2.0_20251204-x86_64-linux-gnu.tar.xz

ENV PATH="/opt/riscv32-esp-elf/bin:${PATH}"

# This BSP is not upstream yet. Mount the RT-Thread tree containing
# bsp/ESP/ESP32_C5 at /home/dev/rt-thread before building.
WORKDIR /home/dev/rt-thread/bsp/ESP/ESP32_C5
CMD ["scons", "--exec-path=/opt/riscv32-esp-elf/bin"]

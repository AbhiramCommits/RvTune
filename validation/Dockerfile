# RISC-V GCC, the reference simulator Spike, Verilator and FuseSoC.
FROM ubuntu:24.04
RUN apt-get update && apt-get install -y --no-install-recommends \
      build-essential cmake git ca-certificates python3 python3-venv python3-pip \
      gcc-riscv64-unknown-elf picolibc-riscv64-unknown-elf \
      device-tree-compiler libboost-regex-dev libboost-system-dev \
      verilator libelf-dev srecord \
    && rm -rf /var/lib/apt/lists/*
ARG SPIKE=78cc59e5ef665e37cb397f14d32713a85f56bde3
RUN git clone -q https://github.com/riscv-software-src/riscv-isa-sim /tmp/spike \
    && cd /tmp/spike && git checkout -q $SPIKE && git submodule update -q --init && mkdir build && cd build \
    && ../configure --prefix=/opt/spike >/dev/null && make -j6 >/dev/null && make install >/dev/null \
    && rm -rf /tmp/spike
ENV PATH=/opt/spike/bin:$PATH
RUN python3 -m venv /opt/py && /opt/py/bin/pip install -q fusesoc==2.4.3 pyyaml mako packaging hjson
ENV PATH=/opt/py/bin:$PATH

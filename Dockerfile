FROM --platform=linux/amd64 ghcr.io/decompme/compilers/ps2/ee-gcc2.96:latest AS ee-gcc296
FROM --platform=linux/amd64 ghcr.io/decompme/compilers/ps2/ee-gcc2.9-991111:latest AS ee-gcc29

FROM --platform=linux/amd64 ubuntu:22.04

ENV DEBIAN_FRONTEND=noninteractive

RUN dpkg --add-architecture i386 && apt-get update && apt-get install -y --no-install-recommends \
    build-essential \
    ca-certificates \
    curl \
    git \
    libc6:i386 \
    libstdc++6:i386 \
    ninja-build \
    python3 \
    python3-pip \
    python3-venv \
    binutils-mipsel-linux-gnu \
    && rm -rf /var/lib/apt/lists/*

COPY --from=ee-gcc296 / /opt/ee-gcc2.96
COPY --from=ee-gcc29 / /opt/ee-gcc2.9-991111
ENV PATH="/opt/ee-gcc2.96/compilers/ps2/ee-gcc2.96/bin:${PATH}"

WORKDIR /workspace

COPY requirements.txt /tmp/requirements.txt
RUN pip3 install --no-cache-dir -r /tmp/requirements.txt \
    && pip3 install --no-cache-dir git+https://github.com/matt-kempster/m2c.git

CMD ["/bin/bash"]

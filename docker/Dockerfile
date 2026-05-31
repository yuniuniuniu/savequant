# Multi-stage build for the quant marketcenter demo.
#
# Stage 1 (builder) compiles the project with the system package-manager
# copies of spdlog/yaml-cpp/gtest/benchmark. Stage 2 (runtime) carries
# only the marketcenter binary and the shared libs it needs.

# ---------------------------------------------------------------------------
# Stage 1: build
# ---------------------------------------------------------------------------
FROM ubuntu:22.04 AS builder

ARG DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
        build-essential \
        cmake \
        ninja-build \
        git \
        libspdlog-dev \
        libyaml-cpp-dev \
        libgtest-dev \
        libgmock-dev \
        libbenchmark-dev \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /src
COPY . .

# Build the portable subset (mock marketcenter + tests + benches). CTP and
# the legacy modules stay off because they need vendored Linux SDKs that
# are not appropriate to ship in an image.
RUN cmake -S . -B build -G Ninja \
        -DCMAKE_BUILD_TYPE=Release \
        -DQUANT_BUILD_TESTS=ON \
        -DQUANT_BUILD_BENCH=ON \
        -DQUANT_BUILD_LEGACY=OFF \
        -DQUANT_FETCH_DEPS=OFF \
    && cmake --build build \
    && ctest --test-dir build --output-on-failure

# ---------------------------------------------------------------------------
# Stage 2: runtime
# ---------------------------------------------------------------------------
FROM ubuntu:22.04 AS runtime

ARG DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
        libspdlog1 \
        libyaml-cpp0.7 \
    && rm -rf /var/lib/apt/lists/* \
    && useradd --create-home --uid 10001 quant

COPY --from=builder /src/build/marketcenter/marketcenter /usr/local/bin/marketcenter

USER quant
WORKDIR /home/quant

# Default: run the mock gateway at 100k tps for 30s, logging to stdout via
# a tmpfs-friendly path. Override args with `docker run ... marketcenter ...`.
ENTRYPOINT ["marketcenter"]
CMD ["--gateway", "mock", "--rate", "100000", "--duration", "30", \
     "--log-path", "/tmp/marketcenter.log"]

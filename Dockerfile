# syntax=docker/dockerfile:1

FROM node:22-bookworm AS ui
WORKDIR /src/web-interface
COPY web-interface/package.json web-interface/package-lock.json ./
RUN npm ci
COPY web-interface/ ./
RUN npm run build

FROM ubuntu:24.04 AS build
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update \
    && apt-get install -y --no-install-recommends \
        build-essential \
        ca-certificates \
        cmake \
        ninja-build \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /src
COPY CMakeLists.txt CMakePresets.json ./
COPY api-gateway ./api-gateway
COPY common ./common
COPY communication ./communication
COPY control-center ./control-center
COPY embedded ./embedded
COPY ingest-node ./ingest-node
COPY processing-node ./processing-node
COPY realtime-lab ./realtime-lab
COPY runtime ./runtime
COPY storage-node ./storage-node
COPY tests ./tests
COPY third_party ./third_party
COPY tractor-simulator ./tractor-simulator
COPY virtual-hardware ./virtual-hardware
RUN cmake --preset dev && cmake --build --preset dev --target lab_runtime vtel_ingest_node vtel_processing_node vtel_storage_node

FROM ubuntu:24.04 AS runtime
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update \
    && apt-get install -y --no-install-recommends \
        ca-certificates \
        curl \
        libstdc++6 \
    && rm -rf /var/lib/apt/lists/* \
    && useradd --system --home /opt/vtel --shell /usr/sbin/nologin vtel \
    && mkdir -p /data /opt/vtel/bin /opt/vtel/ui \
    && chown -R vtel:vtel /data /opt/vtel
COPY --from=build /src/build/dev/lab_runtime /opt/vtel/bin/lab_runtime
COPY --from=build /src/build/dev/vtel_ingest_node /opt/vtel/bin/vtel_ingest_node
COPY --from=build /src/build/dev/vtel_processing_node /opt/vtel/bin/vtel_processing_node
COPY --from=build /src/build/dev/vtel_storage_node /opt/vtel/bin/vtel_storage_node
COPY --from=ui /src/web-interface/dist /opt/vtel/ui
RUN chown -R vtel:vtel /opt/vtel
USER vtel
WORKDIR /opt/vtel
EXPOSE 8080
HEALTHCHECK --interval=10s --timeout=10s --start-period=20s --retries=6 \
    CMD curl -fsS http://127.0.0.1:8080/health >/dev/null || exit 1
CMD ["--serve", "--bind", "0.0.0.0", "--port", "8080", "--db", "/data/vtel-run.sqlite", "--ui", "/opt/vtel/ui"]
ENTRYPOINT ["/opt/vtel/bin/lab_runtime"]

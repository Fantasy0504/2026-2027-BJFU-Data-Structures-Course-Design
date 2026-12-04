FROM debian:bookworm-slim AS build
RUN apt-get update \
    && apt-get install -y --no-install-recommends build-essential cmake libcurl4-openssl-dev \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /app
COPY gui/backend gui/backend
COPY stages stages
COPY huawei-ascend huawei-ascend
RUN cmake -S gui/backend -B /build -DCMAKE_BUILD_TYPE=Release \
    && cmake --build /build --parallel 2 \
    && mkdir /bin-bundle \
    && cp /build/stock_gui /build/gui_algorithm_launch /build/gui_stage_[0-9][0-9] /bin-bundle/

FROM debian:bookworm-slim AS runtime
RUN apt-get update \
    && apt-get install -y --no-install-recommends ca-certificates libcurl4 \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /app
COPY --from=build /bin-bundle/ /app/bin/
USER 10001:10001

FROM runtime AS full
COPY --chown=10001:10001 demo-data/ /app/demo-data/
ENTRYPOINT ["/app/bin/stock_gui", "--container-listener", "--data-dir", "/app/demo-data", "--work-dir", "/app/runtime", "--qa-env", "/run/secrets/stock-qa.env", "--qa-timeout-ms", "90000"]

FROM runtime AS demo
COPY --chown=10001:10001 demo-data/ /app/demo-data/
ENTRYPOINT ["/app/bin/stock_gui", "--public-demo", "--work-dir", "/tmp/stock-analytics"]

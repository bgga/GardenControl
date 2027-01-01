# GardenControl SIMULATOR image (test/demo profile only - never connected to hardware). Build from the repository root.
FROM debian:trixie-20261218-slim@sha256:faa19aad47c2bab02ff384beff2e98af8a452d6a089015a639b502e123d48979 AS build
RUN apt-get update && apt-get install -y --no-install-recommends g++ cmake ninja-build && rm -rf /var/lib/apt/lists/*
WORKDIR /src
COPY VERSION ./
COPY host ./host
COPY components/gc_core ./components/gc_core
COPY simulator ./simulator
COPY tests ./tests
COPY web ./web
COPY third_party ./third_party
RUN cmake -S host -B /build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build /build --target gc_simulator

FROM debian:trixie-20261218-slim@sha256:faa19aad47c2bab02ff384beff2e98af8a452d6a089015a639b502e123d48979
RUN useradd --system --uid 10002 --home-dir /data --shell /usr/sbin/nologin gcsim && mkdir -p /data && chown gcsim /data
COPY --from=build /build/simulator/gc_simulator /usr/local/bin/gc_simulator
COPY web /usr/share/gardencontrol/web
USER gcsim
VOLUME ["/data"]
ENTRYPOINT ["gc_simulator", "--data", "/data", "--web", "/usr/share/gardencontrol/web"]
CMD ["--bind", "0.0.0.0", "--allow-remote", "--port", "18080", "--device-id", "gc-simdocker1"]

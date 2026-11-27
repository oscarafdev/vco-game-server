FROM debian:bookworm-slim AS toolchain
RUN apt-get update && apt-get install -y --no-install-recommends g++ cmake ninja-build ccache libasio-dev nlohmann-json3-dev libssl-dev libsqlite3-dev ca-certificates python3 && rm -rf /var/lib/apt/lists/*
WORKDIR /src
FROM toolchain AS build
COPY CMakeLists.txt ./
COPY include include
COPY src src
COPY tests tests
COPY data data
COPY config config
RUN --mount=type=cache,target=/root/.cache/ccache cmake -S . -B /build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER_LAUNCHER=ccache && cmake --build /build -j 4 && ctest --test-dir /build --output-on-failure
FROM debian:bookworm-slim AS runtime
RUN apt-get update && apt-get install -y --no-install-recommends libssl3 libsqlite3-0 ca-certificates tzdata && rm -rf /var/lib/apt/lists/* && useradd --system --uid 10001 vco && mkdir /state /diagnostics && chown vco /state /diagnostics
ENV TZ=America/Argentina/Buenos_Aires
COPY --from=build /build/vco-service /usr/local/bin/vco-service
COPY --from=build /build/vco-account /usr/local/bin/vco-account
COPY --from=build /build/vco-content /usr/local/bin/vco-content
COPY data /app/data
COPY config /app/config
WORKDIR /app
USER vco
ENTRYPOINT ["vco-service"]

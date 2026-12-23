# syntax=docker/dockerfile:1

# ---------------------------------------------------------------------------
# Build stage: Debian Bookworm (g++ 12, CMake, Ninja, SQLite dev headers).
# Build context is the repository root because CMake embeds curated sources
# from backend/ and tests reference database/schema.sql and database/seed.sql.
# ---------------------------------------------------------------------------
FROM debian:bookworm-slim AS build

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update \
    && apt-get install -y --no-install-recommends \
        ca-certificates \
        cmake \
        g++ \
        libsqlite3-dev \
        ninja-build \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /src

COPY backend/CMakeLists.txt backend/
COPY backend/cmake/ backend/cmake/
COPY backend/include/ backend/include/
COPY backend/src/ backend/src/
COPY backend/tests/ backend/tests/
COPY backend/third_party/ backend/third_party/
COPY database/ database/

# Build the real CMake targets (stms_core, stms_server, stms_tests) and run the
# Catch2 suite during the image build so a broken image is never published.
RUN cmake -G Ninja -S backend -B build \
        -DCMAKE_BUILD_TYPE=Release \
        -DSTMS_BUILD_TESTS=ON \
        -DSQLITE3_ROOT=/usr \
    && cmake --build build --parallel \
    && ctest --test-dir build --output-on-failure

# ---------------------------------------------------------------------------
# Runtime stage: minimal Debian image, non-root user, SQLite runtime library,
# schema/seed assets and a writable data directory for /var/data/stms.db.
# ---------------------------------------------------------------------------
FROM debian:bookworm-slim AS runtime

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update \
    && apt-get install -y --no-install-recommends \
        ca-certificates \
        curl \
        libsqlite3-0 \
        libstdc++6 \
    && rm -rf /var/lib/apt/lists/* \
    && groupadd --system --gid 10001 stms \
    && useradd --system --uid 10001 --gid stms --home-dir /nonexistent --shell /usr/sbin/nologin stms \
    && mkdir -p /app/database /var/data \
    && chown -R stms:stms /app /var/data

WORKDIR /app

COPY --from=build --chown=stms:stms /src/build/stms_server /usr/local/bin/stms_server
COPY --from=build --chown=stms:stms /src/database/schema.sql /src/database/seed.sql /app/database/

# Bind to all interfaces inside the container. PORT is supplied by Render or
# the container operator; 10000 is the Render-compatible default.
ENV STMS_API_HOST=0.0.0.0 \
    PORT=10000 \
    STMS_DATABASE_PATH=/var/data/stms.db \
    STMS_SCHEMA_PATH=/app/database/schema.sql \
    STMS_SEED_PATH=/app/database/seed.sql \
    STMS_FRONTEND_ORIGIN=http://localhost:5173

USER stms

EXPOSE 10000

HEALTHCHECK --interval=30s --timeout=3s --start-period=5s --retries=3 \
    CMD curl -fsS "http://127.0.0.1:${PORT}/health" || exit 1

ENTRYPOINT ["stms_server"]

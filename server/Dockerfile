# GardenControl Server image: UI build (Node) -> runtime (Python, non-root). Build from the repository root:
#   docker compose build server        (see compose.yaml, docs/SERVER.md)
# Base images are pinned by tag and digest (multi-arch index).

FROM node:24.24.0-trixie-slim@sha256:dba4ec110a0d6a2f5c030319586a231e634325e344b80577e25f9cbf303aa6f7 AS ui
WORKDIR /ui
COPY server/frontend/package.json server/frontend/package-lock.json server/frontend/.npmrc ./
RUN npm ci --ignore-scripts --no-audit --no-fund
COPY server/frontend/index.html server/frontend/tsconfig.json server/frontend/vite.config.ts ./
COPY server/frontend/public ./public
COPY server/frontend/src ./src
RUN npm run build

FROM python:3.13.18-slim-trixie@sha256:168d3a5d10f2152f8e8d77b6843ac82c22a846cfefeef7afdf9aa630404e82a7
ENV PYTHONDONTWRITEBYTECODE=1 PYTHONUNBUFFERED=1 PIP_NO_CACHE_DIR=1 PIP_DISABLE_PIP_VERSION_CHECK=1
# Debian security updates released after the pinned base image was built (OpenSSL, glibc, ...); the CI image
# scan blocks fixable High/Critical vulnerabilities (docs/CI_CD.md).
RUN apt-get update \
 && DEBIAN_FRONTEND=noninteractive apt-get upgrade -y --no-install-recommends \
 && rm -rf /var/lib/apt/lists/*
WORKDIR /app
COPY server/backend/requirements.lock ./
RUN pip install --only-binary=:all: -r requirements.lock \
 && useradd --system --uid 10001 --home-dir /data --shell /usr/sbin/nologin gc \
 && mkdir -p /data && chown gc:gc /data && chmod 0700 /data
COPY server/backend/gcserver ./gcserver
COPY --from=ui /ui/dist ./static
# Server version (server/VERSION, ADR-038); the firmware version is the root VERSION.
COPY server/VERSION ./VERSION
ENV GC_DATA_DIR=/data GC_STATIC_DIR=/app/static GC_HTTP_HOST=0.0.0.0 GC_HTTP_PORT=8088
USER gc
VOLUME ["/data"]
EXPOSE 8088
HEALTHCHECK --interval=30s --timeout=5s --start-period=20s --retries=3 \
  CMD ["python", "-c", "import urllib.request,sys; sys.exit(0 if urllib.request.urlopen('http://127.0.0.1:8088/api/health', timeout=4).status == 200 else 1)"]
CMD ["sh", "-c", "GC_VERSION=$(cat /app/VERSION) exec python -m gcserver"]

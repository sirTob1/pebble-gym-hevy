FROM python:3.12-slim-bookworm

# Install system dependencies required by pebble-tool, Node.js tooling, and Pebble SDK
RUN apt-get update && apt-get install -y --no-install-recommends \
    git \
    curl \
    ca-certificates \
    xz-utils \
    bzip2 \
    nodejs \
    npm \
    libsdl2-2.0-0 \
    libglib2.0-0 \
    libpixman-1-0 \
    zlib1g \
    libsndio7.0 \
    libfdt1 \
    libpng16-16 \
    && rm -rf /var/lib/apt/lists/*

# Install uv package manager via pip (avoids GHCR registry auth issues)
RUN pip install --no-cache-dir uv

# Install modern pebble-tool (5.x) using Python 3.12
RUN uv tool install pebble-tool --python 3.12
ENV PATH="/root/.local/bin:$PATH"

# Disable interactive telemetry and install the latest Pebble SDK (>= 4.44)
RUN mkdir -p /root/.pebble-sdk && touch /root/.pebble-sdk/NO_TRACKING \
    && pebble sdk install latest \
    && pebble --version \
    && pebble sdk list

WORKDIR /app

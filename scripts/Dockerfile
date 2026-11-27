FROM debian:bookworm-slim
RUN apt-get update && apt-get install -y --no-install-recommends \
    g++ meson ninja-build pkg-config libgtk2.0-dev libcairo2-dev \
    libcurl4-openssl-dev libjson-glib-dev librsvg2-dev \
    xvfb xauth fonts-dejavu-core python3 curl ca-certificates dpkg-dev stockfish \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /work

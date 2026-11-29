FROM vitasdk/vitasdk:latest

# Install required VitaSDK packages and host tools for assets
RUN apt-get update && apt-get install -y --no-install-recommends \
    ca-certificates \
    curl \
    fonts-dejavu-core \
    pkg-config \
    && rm -rf /var/lib/apt/lists/*

# Ensure SDL2, SDL2_ttf, curl, mbedtls are available in VitaSDK
RUN vdpm sdl2 sdl2_ttf curl mbedtls freetype zlib || true

WORKDIR /project

# Entrypoint script builds the .vpk into /project/build/vita_browser.vpk
CMD ["bash", "-c", "mkdir -p assets build && \
    ([ -f assets/cacert.pem ] || curl -sL https://curl.se/ca/cacert.pem -o assets/cacert.pem) && \
    ([ -f assets/font.ttf ] || cp /usr/share/fonts/truetype/dejavu/DejaVuSans.ttf assets/font.ttf) && \
    cd build && cmake .. && make -j$(nproc)"]

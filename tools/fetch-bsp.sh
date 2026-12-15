#!/bin/sh
# Fetch the source of QNX's Raspberry Pi 4 I2C and SPI drivers, i2c-bcm2711
# and spi-bcm2711, from QNX's board support package on GitHub (Apache-2.0),
# at a pinned commit. Every file is checked against the SHA-256 below, so the
# drivers built by `make bsp` are exactly QNX's. Nothing here is stored in
# this repository.
#
#   tools/fetch-bsp.sh [destination]      (default: build/bsp)
#
# SPDX-FileCopyrightText: 2026 Mohit Rawat
# SPDX-License-Identifier: Apache-2.0
set -eu

REPO=qnx/bsp_raspberrypi-bcm2711-rpi4
COMMIT=0e193945ce81c39845ebaec915d6b538bc5a8461
DEST=${1:-build/bsp}

mkdir -p "$DEST/i2c" "$DEST/spi" "$DEST/include/aarch64"
while read -r sum path; do
    case "$path" in
        */bcm2711.h)          out="$DEST/include/aarch64/bcm2711.h" ;;
        src/hardware/spi/*)   out="$DEST/spi/$(basename "$path")" ;;
        *)                    out="$DEST/i2c/$(basename "$path")" ;;
    esac
    if [ -f "$out" ] && echo "$sum  $out" | sha256sum -c --quiet >/dev/null 2>&1; then
        continue
    fi
    curl -fsSL --retry 3 "https://raw.githubusercontent.com/$REPO/$COMMIT/$path" -o "$out.part"
    if ! echo "$sum  $out.part" | sha256sum -c --quiet >/dev/null 2>&1; then
        echo "fetch-bsp: $path does not match its pinned SHA-256" >&2
        rm -f "$out.part"
        exit 1
    fi
    mv "$out.part" "$out"
done <<EOF
d0bcc15ef733536a08165003bc9e22b875cee89dcd0a6b2e573b23ef5cf1e39d src/hardware/i2c/bcm2711/bus_speed.c
672bb03c60ef5b8d23fdf3168a21962cc813ae716bb5866598380bf0c181182e src/hardware/i2c/bcm2711/fini.c
369620e23831b1f1a32e34a46ca9b4d0723885cf720c16a7658ece7ef929d6e3 src/hardware/i2c/bcm2711/info.c
9243e3256b0cb285f033ad6697c9b942756c760e07552e279336ed667ee2876a src/hardware/i2c/bcm2711/init.c
51dd1816d080a3b56ba8f5f5fa5333d25410390c6912d4d93c3cf1279f0eb72d src/hardware/i2c/bcm2711/lib.c
d2f1523d14e88b83c159bffc5570f2bb40537941a227a7baabb553ab9125b006 src/hardware/i2c/bcm2711/options.c
9133c1ddbb74cc06e6d1472ad40608f5d287851072eca2d8ee1ab2029a800d37 src/hardware/i2c/bcm2711/proto.h
2d7e5b9b3c9915dabfbf281c0a35bd89577c40e1ecd20369f214a2024c422d84 src/hardware/i2c/bcm2711/recv.c
9d5119092ab557eab7b7cc3045f604e6778f5d9d40d8fff1bea210b3494fccaa src/hardware/i2c/bcm2711/send.c
7452e5f7057989e0345b1c0ef4473c1d9ec76ff5bacd471cf36ac26b8e6b6d6b src/hardware/i2c/bcm2711/slave_addr.c
6b2ea93de6f9a7a7d0d44e1b3bf8b1e4e65262878159bf985ef58230684ebb09 src/hardware/i2c/bcm2711/version.c
c63edd1b3586192d92c39bc3a12a0c522db70b427edc0450f5493a10e941ab6f src/hardware/i2c/bcm2711/wait.c
2294ec4edb053223f73c0ea2f86efa4ac99d2e0ee87bcc6c6c1ea9f5fc16f2be src/hardware/spi/bcm2711/bcm2711spi.h
0a9e1ce726653508becb4947e1396beebcee78de78fbcf291e27dff618673465 src/hardware/spi/bcm2711/config.c
bb43d04fe10f1b64a21f0767f6aa25a1c6a9b4dc95cb08e8b2f2ca331ae57dfc src/hardware/spi/bcm2711/devinfo.c
be7c9b8f2e3defc4ed415c8f10bab3dda2c754336c72cb80a614b4c50cfefd54 src/hardware/spi/bcm2711/dma.c
15a1f6e56aed59ee4fbe5bb323fb7654fac09e2487b80b9750be85e16bbcf7b3 src/hardware/spi/bcm2711/drvinfo.c
465c35b3cda9eab4852c2d21e5a251cf4ae3bccb52ef8663b4606f2a0c10be3a src/hardware/spi/bcm2711/fini.c
44e4c56fa9eb53a14ecc87ed09251b31f5b023bea5d9df13dfacecf565409184 src/hardware/spi/bcm2711/init.c
7458146da1e743419bfd20a26936528e9aeebf389fe372735c2abf7ad42ce7d1 src/hardware/spi/bcm2711/intr.c
0e4cdb775393ee6512c69a0328607579ef4f4dcf10539d48a348a043384dfe02 src/hardware/spi/bcm2711/setcfg.c
5a85fdb47ab268ea5bcc56853399862395279990510af576773ff0c9b96eb9d9 src/hardware/spi/bcm2711/wait.c
9433e38562a3a58d6378de50097dd44f5df88ba1f498901b691f3d210643a0e2 src/hardware/spi/bcm2711/xfer.c
719be9354bf73b40d6b5f97910c3275cdcd0e1532adc1f90437640766fa3d70b src/hardware/startup/boards/public/aarch64/bcm2711.h
EOF
echo "QNX's i2c-bcm2711 and spi-bcm2711 source ($REPO at ${COMMIT%"${COMMIT#???????}"}) is in $DEST."

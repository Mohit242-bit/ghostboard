#!/bin/bash
# Screenshots of the public GitHub pages used in the video's evidence card
# (cards.html?card=proof): our pull requests, the reply on QNX's pull
# request #1, the line issue #9 proposed and the same line as QNX merged it.
# Writes build/video/proof/*.png. Needs google-chrome and node 20 or later.
# SPDX-FileCopyrightText: 2026 Mohit Rawat
# SPDX-License-Identifier: Apache-2.0
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
OUT="$ROOT/build/video/proof"
R=https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples
snap() { node --no-warnings --experimental-websocket "$ROOT/tools/video/snap.mjs" "$@"; }
mkdir -p "$OUT"
snap "$OUT/prs.png" "$R/pulls?q=is%3Apr+author%3AMohit242-bit" "rpi_i2c, rpi_spi: recover" "div.js-navigation-container, div[aria-label='Issues'], ul, div.Box"
convert "$OUT/prs.png" -crop 1330x842+0+0 +repage "$OUT/prs_c.png"
snap "$OUT/reply.png" "$R/pull/1" "lmilne-qnx&&Lets leave this for a separate MR&&Thanks for the review"
snap "$OUT/proposed.png" "$R/issues/9" "duty_cycle = 0xFFFF * (throttle / 100.0)&&abs(throttle)" "pre, div.highlight, div.snippet-clipboard-content, div.markdown-body div"
snap "$OUT/merged.png" "$R/pull/10/files" "abs(throttle)" "tr" 70

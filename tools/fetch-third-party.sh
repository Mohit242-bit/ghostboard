#!/bin/sh
# Download QNX's official hardware samples at a pinned commit.
#
# GhostBoard does not redistribute them. They provide two things:
#   - <sys/rpi_gpio.h>, the GPIO message protocol header (QNX licence)
#   - the sample applications used as the conformance suite (Apache-2.0)
#
# SPDX-License-Identifier: Apache-2.0
set -e
cd "$(dirname "$0")/.."
URL=https://gitlab.com/qnx/projects/hardware-component-samples.git
PIN=6276447fac3bb2d251e2690ab627037b1990e509
mkdir -p third_party
if [ ! -d third_party/hcs/.git ]; then
    git clone -q "$URL" third_party/hcs
fi
git -C third_party/hcs fetch -q origin
git -C third_party/hcs checkout -q "$PIN"
echo "hardware-component-samples at $PIN"

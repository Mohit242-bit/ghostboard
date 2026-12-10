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
# QNX publishes the samples on GitHub (a superset of the older GitLab copy:
# it adds the eletromagnet-relay sample).
URL=https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples.git
PIN=fb1f9dfeeee15b5e1fbc0b986a141633ebe44775
mkdir -p third_party
if [ ! -d third_party/hcs/.git ]; then
    git clone -q "$URL" third_party/hcs
fi
git -C third_party/hcs remote set-url origin "$URL"
git -C third_party/hcs fetch -q origin
git -C third_party/hcs checkout -q "$PIN"
echo "Raspberry-Pi-Hardware-Component-Samples at $PIN"

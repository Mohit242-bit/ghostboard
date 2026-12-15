#!/bin/sh
# Download QNX's official hardware samples at a pinned commit.
#
# GhostBoard does not redistribute them. They provide two things:
#   - <sys/rpi_gpio.h>, the GPIO message protocol header (QNX licence)
#   - the sample applications used as the conformance suite (Apache-2.0)
#
# SPDX-FileCopyrightText: 2026 Mohit Rawat
# SPDX-License-Identifier: Apache-2.0
set -e
cd "$(dirname "$0")/.."
# QNX publishes the samples on GitHub (a superset of the older GitLab copy).
# The pin includes the PCA9685 and motor HAT samples merged on Dec 10, 2026.
URL=https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples.git
PIN=4d3db29046f3a732508f976bcb94970326838aba
mkdir -p third_party
if [ ! -d third_party/hcs/.git ]; then
    git clone -q "$URL" third_party/hcs
fi
git -C third_party/hcs remote set-url origin "$URL"
git -C third_party/hcs fetch -q origin
git -C third_party/hcs checkout -q "$PIN"
echo "Raspberry-Pi-Hardware-Component-Samples at $PIN"

# The motor HAT library as it stood on its development branch, before it was
# merged: tests/target/motor_throttle.c is also built against it, to show the
# reverse-throttle defect as first reported (finding M, fixed in the merge).
pin() { # pin <directory> <commit>
    [ -d "$1/.git" ] || { git init -q "$1" && git -C "$1" remote add origin "$URL"; }
    git -C "$1" fetch -q --depth 1 origin "$2"
    git -C "$1" checkout -q "$2"
    echo "$(basename "$1") at $2"
}
pin third_party/hcs-motorkit 3d537561d149d8a1d6c2bfb44244864f600c4f65

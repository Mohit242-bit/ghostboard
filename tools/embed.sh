#!/bin/sh
# Turn a file into a C array: embed.sh <file> <symbol>
# SPDX-FileCopyrightText: 2026 Mohit Rawat
# SPDX-License-Identifier: Apache-2.0
set -e
printf '/* Generated from %s. Do not edit. */\n' "$1"
printf 'const unsigned char %s[] = {\n' "$2"
xxd -i < "$1"
printf '};\nconst unsigned int %s_len = sizeof %s;\n' "$2" "$2"

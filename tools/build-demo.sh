#!/bin/sh
# Build the static replay demo in docs/demo/ (served by GitHub Pages).
# The page is the bench itself, in replay mode; recordings come from
# tools/record_session.py.
# SPDX-FileCopyrightText: 2026 Mohit Rawat
# SPDX-License-Identifier: Apache-2.0
set -e
cd "$(dirname "$0")/.."
sed 's#<script>#<script>window.GB_STATIC = true;</script>\n<script>#' web/index.html > docs/demo/index.html
touch docs/.nojekyll
cat > docs/index.html <<'HTML'
<!doctype html><meta charset="utf-8"><title>GhostBoard</title>
<meta http-equiv="refresh" content="0; url=demo/">
<a href="demo/">GhostBoard demo</a>
HTML
echo "docs/demo/index.html built"

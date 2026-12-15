#!/usr/bin/env python3
"""Render the codelab to HTML with claat.

    tools/render-codelab.py docs/codelab/ghostboard-no-hardware.md docs/codelab preview
    tools/render-codelab.py <codelabs>/markdown/ghostboard-no-hardware/ghostboard-no-hardware.md <codelabs>/docs qnx

The page is then set up like the pages QNX maintains in qnx/codelabs: the
Done button is hidden and the close button goes back to the codelabs home.
"qnx" also loads the codelab scripts from that repository's docs/js/ instead
of Google's CDN. "preview" keeps the CDN, for this repository's GitHub Pages.

SPDX-FileCopyrightText: 2026 Mohit Rawat
SPDX-License-Identifier: Apache-2.0
"""
import os, subprocess, sys, tempfile, shutil
if len(sys.argv) != 4 or sys.argv[3] not in ("qnx", "preview"):
    sys.exit(__doc__.split("\n\n")[1])
md, outdir, mode = sys.argv[1], sys.argv[2], sys.argv[3]
claat = shutil.which("claat") or os.path.expanduser("~/go/bin/claat")
home = {"qnx": "https://qnx.github.io/codelabs/",
        "preview": "https://mohit242-bit.github.io/ghostboard/"}[mode]
tmp = tempfile.mkdtemp()
subprocess.run([claat, "export", "-f", "html", "-o", tmp, md], check=True)
cid = os.listdir(tmp)[0]
p = os.path.join(tmp, cid, "index.html")
s = open(p).read()
cdn = "https://storage.googleapis.com/claat-public/"
if mode == "qnx":
    for f in ["codelab-elements.css", "native-shim.js", "custom-elements.min.js", "prettify.js", "codelab-elements.js"]:
        assert s.count(cdn + f) == 1, f
        s = s.replace(cdn + f, "../js/" + f)
    assert cdn not in s
a = """    .error {
      color: red;
    }
"""
assert s.count(a) == 1
s = s.replace(a, a + """
     
    google-codelab #done {
      display: none !important;
    }
""")
b = "</body>"
assert s.count(b) == 1
s = s.replace(b, """  <script>
    
    navigation.addEventListener("navigate", (event) => {
    const url = new URL(event.destination.url);

    if (url.pathname == "/") {
      window.location.href = "%s";
    }
  });
  </script>

</body>""" % home)
open(p, "w").write(s)
dst = os.path.join(outdir, cid) if mode == "qnx" else outdir
if mode == "qnx":
    shutil.rmtree(dst, ignore_errors=True)
    shutil.copytree(os.path.join(tmp, cid), dst)
else:
    for f in ["index.html", "codelab.json"]:
        shutil.copy(os.path.join(tmp, cid, f), os.path.join(dst, f))
    shutil.rmtree(os.path.join(dst, "img"), ignore_errors=True)
    shutil.copytree(os.path.join(tmp, cid, "img"), os.path.join(dst, "img"))
shutil.rmtree(tmp)
print("rendered", cid, "->", dst, "(%s)" % mode)

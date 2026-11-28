# Compresse webapp/index.html en gzip et le transforme en en-tête C
# (include/webapp_gz.h) avant chaque compilation.
import gzip
import os

try:
    Import("env")  # noqa: F821  (fourni par PlatformIO)
    project_dir = env["PROJECT_DIR"]  # noqa: F821
except NameError:  # exécution directe : python scripts/embed_webapp.py
    project_dir = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

src = os.path.normpath(os.path.join(project_dir, "..", "webapp", "index.html"))
dst = os.path.join(project_dir, "include", "webapp_gz.h")

with open(src, "rb") as f:
    raw = f.read()
data = gzip.compress(raw, compresslevel=9, mtime=0)

lines = []
for i in range(0, len(data), 20):
    lines.append("  " + ",".join("0x%02x" % b for b in data[i:i + 20]) + ",")

header = (
    "// Généré automatiquement par scripts/embed_webapp.py – ne pas modifier.\n"
    "#pragma once\n#include <Arduino.h>\n"
    "static const size_t WEBAPP_GZ_LEN = %d;\n"
    "static const uint8_t WEBAPP_GZ[] PROGMEM = {\n%s\n};\n" % (len(data), "\n".join(lines))
)

old = None
if os.path.exists(dst):
    with open(dst, "r", encoding="utf-8") as f:
        old = f.read()
if old != header:
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    with open(dst, "w", encoding="utf-8") as f:
        f.write(header)
print("WebApp: %d octets -> %d octets gzip" % (len(raw), len(data)))

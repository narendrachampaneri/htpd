#!/usr/bin/env bash
# Packs the program for a release: OUT/htpd-linux-<x64|arm64>.tar.gz, and its SHA-256. The name holds no version, so
# https://github.com/narendrachampaneri/htpd/releases/latest/download/htpd-linux-x64.tar.gz is always the newest one.
#
#   make && scripts/package.sh [OUT]          (default: dist)
#
# In the package: htpd with its search network, libpdfium.so, and all licenses. The same program gives the same package,
# byte for byte: so the SHA-256 is known before the release (docs/DEVELOPMENT.md).
set -euo pipefail
cd "$(dirname "$0")/.."

out="${1:-dist}"
build="${BUILD:-build}"
pdfium="${PDFIUM_ROOT:-third_party/pdfium}"
version="$("$build/htpd" --version | sed -n 's/^htpd \([0-9][^ ]*\).*/\1/p')"
case "$(uname -m)" in
    x86_64) arch=x64 ;;
    aarch64|arm64) arch=arm64 ;;
    *) arch="$(uname -m)" ;;
esac
name="htpd-linux-$arch"

# A package without the network would answer much worse, and nobody would notice.
if ! "$build/htpd" ask examples/single-file/sample.htpd "How hot may it get?" --no-cache 2>&1 >/dev/null | { ! grep -q .; }; then
    echo "package.sh: the program has no search network (model/htpd-search.bin)" >&2
    exit 1
fi

mkdir -p "$out"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
mkdir "$work/$name"
cp "$build/htpd" "$build/libpdfium.so" LICENSE NOTICE "$work/$name/"
strip "$work/$name/htpd"
cp -r "$pdfium/licenses" "$work/$name/licenses-pdfium"
[ ! -f "$pdfium/LICENSE" ] || cp "$pdfium/LICENSE" "$work/$name/licenses-pdfium/PDFium-LICENSE"
cat > "$work/$name/README.txt" <<TEXT
HTPD $version for Linux ($arch), also for Windows with WSL

  ./htpd ask manual.pdf "How hot may it get?"      the passages that answer, with their pages
  ./htpd convert manual.pdf --md                   the whole document as one small file for any AI
  ./htpd mcp                                       a server for AI programs (MCP)
  ./htpd --help

Keep libpdfium.so in the same folder as htpd.
Optional, to read scanned pages: sudo apt install tesseract-ocr

Documents and source: https://github.com/narendrachampaneri/htpd
TEXT
chmod -R u=rwX,go=rX "$work/$name"
tar -C "$work" --owner=0 --group=0 --numeric-owner --sort=name --mtime=2020-01-01T00:00Z -cf - "$name" | gzip -n -9 > "$out/$name.tar.gz"
(cd "$out" && sha256sum "$name.tar.gz" | tee "$name.tar.gz.sha256")

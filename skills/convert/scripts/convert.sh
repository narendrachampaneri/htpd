#!/usr/bin/env bash
# Runs the HTPD program for the plugin, and gets it once when it is missing.
#
#   convert.sh DATA_DIR ask file.pdf "question" ...     the lines of the PDF that answer, with their pages
#   convert.sh DATA_DIR file.pdf [converter options]    e.g. --md, --single, -o out.htpd
#   convert.sh DATA_DIR mcp                             the server that gives AI programs these tools
#
# A converted file goes next to the PDF (file.htpd, with --md file.md) unless -o says otherwise.
#
# The program is used from, in this order: $HTPD_CONVERTER, `htpd` on the PATH, DATA_DIR/htpd-<version>/htpd. When none
# is there, the release is downloaded once from GitHub into DATA_DIR and its SHA-256 is checked. Nothing else is
# downloaded, and the PDF never leaves this computer. `mcp` never downloads: until the program is there, the server
# in Python answers from .htpd files.
set -euo pipefail

# The packages of the release. docs/DEVELOPMENT.md tells what changes here with the next one.
VERSION="0.2.0"
case "$(uname -s)-$(uname -m)" in
    Linux-x86_64) PACKAGE="htpd-linux-x64"; SHA256="95d1ff6ce9ede0b39f1adfed0d4b8c261e2c9a0014014113b0ceddf77853d6de" ;;
    Linux-aarch64) PACKAGE="htpd-linux-arm64"; SHA256="4dcb248157d7a70a909324cbe0aecaf9403423ff454fd828859e474025ea1417" ;;
    *) PACKAGE="" ;;
esac

if [ $# -lt 2 ]; then
    echo "usage: convert.sh DATA_DIR [ask] file.pdf [\"question\" ...] [options]" >&2
    exit 2
fi
data="$1"; shift
# an unreplaced ${CLAUDE_PLUGIN_DATA} (or an empty value) falls back to a folder of the user
case "$data" in ""|*'${'*) data="${XDG_DATA_HOME:-$HOME/.local/share}/htpd" ;; esac
command="convert"
case "$1" in ask|mcp) command="$1"; shift ;; esac

find_converter() {
    if [ -n "${HTPD_CONVERTER:-}" ] && [ -x "$HTPD_CONVERTER" ]; then echo "$HTPD_CONVERTER"; return; fi
    if command -v htpd >/dev/null 2>&1; then command -v htpd; return; fi
    if [ -x "$data/htpd-$VERSION/htpd" ]; then echo "$data/htpd-$VERSION/htpd"; return; fi
}
conv="$(find_converter || true)"
knows() {     # an older program has no ask and no mcp: it answers with its general help
    [ -n "$conv" ] || return 1
    case "$("$conv" "$1" --help 2>/dev/null || true)" in *"htpd $1 "*) return 0 ;; esac
    return 1
}

if [ "$command" = mcp ]; then
    if knows mcp; then exec "$conv" mcp "$@"; fi
    exec python3 "$(dirname "$0")/../../htpd/scripts/htpd.py" mcp "$@"
fi

if [ -z "$conv" ]; then
    if [ -z "$PACKAGE" ]; then
        echo "htpd: the ready program is for Linux on x64 and Arm (and WSL); build it from source on this system:" >&2
        echo "      https://github.com/narendrachampaneri/htpd/blob/main/docs/CONVERTER.md#build" >&2
        exit 3
    fi
    mkdir -p "$data"
    tmp="$(mktemp -d "$data/.download.XXXXXX")"
    trap 'rm -rf "$tmp"' EXIT
    echo "htpd: downloading the program, version $VERSION, once into $data" >&2
    url="https://github.com/narendrachampaneri/htpd/releases/download/v${VERSION}/${PACKAGE}.tar.gz"
    if command -v curl >/dev/null 2>&1; then
        curl -fsSL "$url" -o "$tmp/htpd.tar.gz"
    else
        wget -q "$url" -O "$tmp/htpd.tar.gz"
    fi
    echo "$SHA256  $tmp/htpd.tar.gz" | sha256sum -c --quiet - || { echo "htpd: checksum does not match" >&2; exit 4; }
    tar xzf "$tmp/htpd.tar.gz" -C "$tmp"
    rm -rf "${data:?}/htpd-$VERSION"
    mv "$tmp/$PACKAGE" "$data/htpd-$VERSION"
    rm -rf "$tmp"
    trap - EXIT
    conv="$data/htpd-$VERSION/htpd"
fi

if [ "$command" = ask ]; then
    if knows ask; then exec "$conv" ask "$@"; fi
    echo "htpd: $conv is too old for 'ask': convert the PDF, then ask the .htpd file with the skill 'htpd'" >&2
    exit 3
fi

# Without -o the result goes next to the PDF (the program alone writes it into the current folder).
pdf="$1"
kind="htpd"
for a in "$@"; do
    case "$a" in
        -o|--output|--output=*) exec "$conv" convert "$@" ;;
        --md) kind="md" ;;
    esac
done
base="$(basename "$pdf")"
exec "$conv" convert "$@" -o "$(dirname "$pdf")/${base%.*}.$kind"

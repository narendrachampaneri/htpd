#!/usr/bin/env bash
# fetch the pinned eval PDFs in parallel, verify SHA-256
cd /home/user/htpd
one() { name=$1; sha=$2; url=$3
  f="eval/docs/$name.pdf"
  if [ ! -f "$f" ] || [ "$(sha256sum "$f" | cut -d' ' -f1)" != "$sha" ]; then
    curl --fail --location --retry 3 --silent --show-error --max-time 110 --output "$f.part" "$url" && mv "$f.part" "$f"
  fi
  got=$(sha256sum "$f" 2>/dev/null | cut -d' ' -f1)
  [ "$got" = "$sha" ] && echo "OK $name $(stat -c %s "$f")" || echo "MISMATCH $name got=$got"
}
export -f one
grep -v '^#' eval/docs.list | awk 'NF>=4{print $1, $3, $4}' | xargs -P 5 -L 1 bash -c 'one "$0" "$1" "$2"'

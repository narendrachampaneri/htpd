#!/usr/bin/env bash
# convert every <dir>/<id>/a.pdf with the project's converter (4 at a time); $1 = data dir, $2.. = extra options
dir=$1; shift; export EXTRA="$*"; export OUTNAME="${OUTNAME:-a.htpd}"
one() { d=$1; s=$(date +%s.%N)
  timeout 100 /home/user/htpd/build/htpd convert "$d/a.pdf" --single -o "$d/$OUTNAME" --force $EXTRA > "$d/$OUTNAME.log" 2>&1; rc=$?
  e=$(date +%s.%N); echo "$rc $(echo "$e - $s" | bc) $d"; }
export -f one
ls -d "$dir"/*/ | sed 's#/$##' | xargs -P 4 -I{} bash -c 'one "{}"'

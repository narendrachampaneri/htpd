#!/bin/bash
# time of one conversion with figures, as the bench does it: "seconds id"
p=$1; o=$(mktemp -d); t0=$(date +%s.%N)
/home/user/htpd/build/htpd convert "$p/a.pdf" --single -o "$o/x.htpd" --force -q >/dev/null 2>&1; c=$?
t1=$(date +%s.%N); echo "$(echo "$t1 $t0" | awk '{printf "%.2f",$1-$2}') $c $(basename "$(dirname "$p")")/$(basename "$p")"; rm -rf "$o"

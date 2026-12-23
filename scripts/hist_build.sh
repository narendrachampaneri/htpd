#!/usr/bin/env bash
# build the converter of one commit outside the repo and convert the five evaluation PDFs; $1 = commit, $2 = make jobs
S=/tmp/htpd-work; c=$1; d=$S/hist/$c; mkdir -p $d/b && cd /home/user/htpd && git archive $c src include cli Makefile | tar x -C $d && ln -sfn /home/user/htpd/third_party $d/third_party
cd $d && mkdir -p tests && make -j${2:-4} build/htpd > build.log 2>&1 || { echo "$c build failed"; tail -3 build.log; exit 1; }
for f in /home/user/htpd/eval/docs/*.pdf; do n=$(basename $f .pdf); ./build/htpd convert $f --single -o b/$n.htpd --force > b/$n.log 2>&1 & done; wait; echo "$c ok: $(ls b/*.htpd | wc -l) bundles"

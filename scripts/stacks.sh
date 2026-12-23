#!/bin/bash
S=/tmp/htpd-work; d=$1; $S/dbg/build/htpd convert $d/a.pdf --single -o $(mktemp -u $S/dbg/o.XXXXXX).htpd --force -q --ocr off --figures off 2>&1 | grep STACK | sed "s#^#$(basename $(dirname $d))/$(basename $d) #"

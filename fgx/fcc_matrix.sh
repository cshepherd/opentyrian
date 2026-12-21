#!/bin/sh
# Compile every file of a source tree with fcc; one line per file, first error.
# usage: fcc_matrix.sh FCC SRCDIR OUTDIR
F=$1; SRC=$2; OUT=$3; mkdir -p $OUT
here=$(cd "$(dirname "$0")" && pwd)
for f in $SRC/src/*.c; do
  b=$(basename $f .c)
  r=$($F -DNDEBUG -DTARGET_UNIX -include $here/include/SDL.h -I $here/include -I $(dirname $F)/include  $f -o $OUT/$b.s --data-segment $OUT/$b.data.s 2>&1 | grep -m1 -i "error\|die\|fatal\|Segmentation\|Abort")
  if [ -z "$r" ] && [ -s $OUT/$b.s ]; then echo "OK   $b"; else echo "FAIL $b | ${r#$SRC/}"; fi
done

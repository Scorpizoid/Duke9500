#!/bin/sh
# check.sh - syntax-check Duke9500's C files with a modern GCC in GNU89 mode, so the things
# GCC 2.9-psion-98r2 rejects show up before a VM build. Old-code warnings are off: only
# errors matter here. Nothing is linked or run.
#
#   sh tools/check.sh                 all .c files
#   sh tools/check.sh engine game     only these (names without .c)

TOOLS=$(cd "$(dirname "$0")" && pwd)
SRC="$TOOLS/../Duke9500"
GCC="$TOOLS/../../GBA9500/tools/dl/mingw64/bin/gcc.exe"

FLAGS="-std=gnu89 -fsyntax-only -fpermissive -Werror=declaration-after-statement
 -Werror=implicit-function-declaration
 -Darm -D__pe__ -D__SYMBIAN32__ -D__GCC32__ -D__EPOC32__ -D__MARM__ -D__MARM_ARMI__ -DDUKE9500_HOSTCHECK
 -I$SRC"

cd "$SRC" || exit 1
if [ $# -gt 0 ]; then
  FILES=""
  for f in "$@"; do FILES="$FILES $f.c"; done
else
  FILES=$(ls *.c)
fi

fail=0
for f in $FILES; do
  # old-code warnings would bury the two errors that matter; errors only
  out=$("$GCC" $FLAGS -c "$f" 2>&1 | grep -E 'error[: ]')
  if [ -n "$out" ]; then
    echo "$out"
    fail=1
  fi
done
python -I "$TOOLS/c89check.py" . $FILES | grep -v "^total"
[ $fail = 0 ] && echo "check: OK" || echo "check: ERRORS"

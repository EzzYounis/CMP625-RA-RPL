#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")"
if [ -z "${INET_ROOT:-}" ] || [ ! -d "$INET_ROOT/src/inet" ]; then
 for f in "$1"/inet-*/src/inet; do if [ -d "$f" ]; then export INET_ROOT="$(dirname "$(dirname "$f")")"; break; fi; done
fi
test -d "${INET_ROOT:?Missing INET_ROOT}/src/inet"
shift
echo "Using INET_ROOT=$INET_ROOT"
command -v opp_makemake
command -v opp_run
if [ -d "$INET_ROOT/.git" ]; then git -C "$INET_ROOT" rev-parse HEAD; fi
opp_makemake -f --make-so -o cmp625 -I"$INET_ROOT/src" -L"$INET_ROOT/src" -lINET
make MODE=release -j2
python3 study.py "$@"

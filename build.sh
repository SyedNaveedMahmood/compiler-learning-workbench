#!/usr/bin/env bash
set -euo pipefail

make
if [[ "${1:-}" == "--ui" ]]; then
    shift
    exec python3 web/server.py "$@"
elif [[ $# -eq 0 ]]; then
    make test
else
    source_file="$1"
    output="${2:-a.out}"
    ./compiler -o "$output" "$source_file"
fi

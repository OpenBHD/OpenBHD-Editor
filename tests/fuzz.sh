#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
clang++ -std=c++17 -O1 -g -fsanitize=fuzzer,address,undefined -fno-sanitize-recover=all \
    -fno-omit-frame-pointer fuzz/mission.cpp src/document.cpp -o "$tmp/mission"
"$tmp/mission" -runs="${RUNS:-20000}" -max_len=4096 -timeout=5 -rss_limit_mb=1536

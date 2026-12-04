#!/bin/sh
# Fetch and build RE2 2023-03-01 (the last release without an Abseil dependency) into third_party/re2.
set -e
cd "$(dirname "$0")/.."
mkdir -p third_party
[ -d third_party/re2 ] || git clone --depth 1 --branch 2023-03-01 https://github.com/google/re2.git third_party/re2
make -C third_party/re2 -j"$(nproc 2>/dev/null || echo 2)" obj/libre2.a

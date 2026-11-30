#!/bin/sh
# Compila o projeto (Debug, com ASan + UBSan) e roda todos os testes do CTest.
# Uso: scripts/test.sh [argumentos extras do ctest, ex.: -R test_api]
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
build=$root/build

cmake -S "$root" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build "$build"
ctest --test-dir "$build" --output-on-failure "$@"

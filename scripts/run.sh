#!/bin/sh
# Compila o projeto e, se não houver erros, sobe o astro_server.
# Uso: scripts/run.sh [Debug|Release] [argumentos extras do astro_server]
#   Debug (padrão) usa build/; Release usa build-release/.
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
type=${1:-Debug}
[ $# -gt 0 ] && shift
case $type in
    Debug) build=$root/build ;;
    Release) build=$root/build-release ;;
    *) echo "tipo de build inválido: $type (use Debug ou Release)" >&2; exit 2 ;;
esac

cmake -S "$root" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE="$type"
cmake --build "$build"

echo "build ok; subindo o astro_server (Ctrl+C para parar)"
exec "$build/astro_server" --root "$root" "$@"

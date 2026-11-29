#!/bin/sh
# Regenera as fixtures de cálculo em static/fixtures/ a partir do astro_cli.
# Uso: tools/gen_fixtures.sh [diretório do build]   (padrão: build)
# O bloco "time" é escrito à mão (conferido com test_time), com a versão da
# tzdata vendorizada; o "chart" sai do astro_cli.
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
case ${1:-build} in
    /*) build=$1 ;;
    *) build=$root/${1:-build} ;;
esac
cli="$build/astro_cli"
out="$root/static/fixtures"
tzv=$(head -n 1 "$root/third_party/tzcode/version")
[ -x "$cli" ] || { echo "astro_cli não encontrado em $cli (rode o build)" >&2; exit 1; }

# fixture <arquivo> <bloco time> <argumentos do astro_cli...>
fixture() {
    file=$1 time=$2
    shift 2
    chart=$("$cli" --ephe "$root/ephe" "$@")
    printf '{\n"time": %s,\n"chart": %s\n}\n' "$time" "$chart" > "$out/$file.tmp"
    mv "$out/$file.tmp" "$out/$file"
    echo "gerado: static/fixtures/$file"
}

fixture compute-sao-paulo-1990.json '{"tz_id": "America/Sao_Paulo", "tzdata_version": "'"$tzv"'",
 "outcome": "resolved", "result": {"utc": "1990-05-15T13:30:00Z", "jd_ut": 2448027.0625,
 "offset_sec": -10800, "is_dst": false, "source": "tzdata", "abbr": "-03",
 "label": "UTC−03:00"}, "options": [], "warnings": []}' \
    --utc 1990-05-15T13:30 --lat -23.5475 --lon -46.63611 --parts eros

fixture compute-tromso-1985.json '{"tz_id": "Europe/Oslo", "tzdata_version": "'"$tzv"'",
 "outcome": "resolved", "result": {"utc": "1985-01-10T11:00:00Z", "jd_ut": 2446075.958333333,
 "offset_sec": 3600, "is_dst": false, "source": "tzdata", "abbr": "CET",
 "label": "UTC+01:00"}, "options": [], "warnings": []}' \
    --utc 1985-01-10T11:00 --lat 69.6496 --lon 18.95508

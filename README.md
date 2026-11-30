# Algedi

Software web livre para gerar **mapas astrais tradicionais**: casas Placidus,
os 7 planetas clássicos, aspectos ptolomaicos, dignidades, faces, decanos,
partes, nodos e estrelas fixas. Os usuários podem guardar mapas e escrever
observações.

Back-end em C17 (binário único), front-end em HTML, CSS e JS puros, banco
SQLite e cálculos com a Swiss Ephemeris.

> Em desenvolvimento (fase 1, MVP local).

## Compilar

Requisitos: CMake ≥ 3.20, Ninja, GCC ou Clang, pkg-config e libsodium.
As demais dependências já vêm em `third_party/`.

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
```

Atalhos:

```bash
scripts/run.sh            # compila (Debug) e, sem erros, sobe o servidor
scripts/run.sh Release    # idem, em build-release/
scripts/test.sh           # compila (Debug) e roda os testes
scripts/test.sh -R api    # argumentos extras vão para o ctest
```

## Licença

[AGPL-3.0](LICENSE). Licenças das dependências em
[`THIRD_PARTY_LICENSES`](THIRD_PARTY_LICENSES). Dados de cidades:
[GeoNames](https://www.geonames.org/) (CC BY 4.0).

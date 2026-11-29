# 0006 — Resolução de fuso (hora civil → UTC)

- **Status:** aceita
- **Data:** 2026-11-29

## Contexto

O usuário digita a hora civil do relógio. O fuso vem da zona IANA da cidade
(GeoNames) e da tzdata vendorizada, compilada pelo zic em `zoneinfo/`.

## Decisão

- **Módulo `src/time/tz_resolve`**, que liga só com o tzcode (API
  `tz_tzalloc`/`tz_localtime_rz`, reentrante).
- **Zonas válidas:** a lista é gerada na configuração do CMake a partir das
  linhas `Zone` e `Link` da tzdata vendorizada (ordenada, busca binária). Só
  um `tz_id` da lista entra no caminho, que é sempre
  `paths.zoneinfo + "/" + tz_id`, absoluto. O `TZDIR` compilado nunca é usado.
- **Interpretações:** os offsets vistos a cada 12 h numa janela de ±48 h são
  candidatos; cada um vale se, em `local − offset`, a zona tem esse offset.
  Uma interpretação: resolvido. Duas: **ambiguidade** (opções em ordem
  cronológica). Nenhuma: **lacuna** (opções: offset de antes e de depois).
- **Nunca escolher sozinho:** em lacuna ou ambiguidade, sem `fold` (0 ou 1)
  a função devolve só as opções; com `fold`, a opção vira resultado e o
  desfecho continua registrado.
- **LMT:** se o instante calculado com a LMT da longitude da cidade de
  nascimento (240 s por grau, arredondada ao segundo) cai no trecho `LMT` da
  zona, vale essa LMT, e não a da cidade de referência da zona.
- **Correção manual:** modos `DST` e `STANDARD` escolhem, entre as opções da
  data, a que tem (ou não) verão; se não houver, usam o offset correspondente
  mais próximo em até um ano, ou recusam. `LMT` e `MANUAL` (±18 h) ignoram a
  tzdata.
- **Faixa:** anos 1800–2399, como o núcleo astrológico.
- A zona é carregada a cada chamada (sem cache); reavaliar se a rota pesar.

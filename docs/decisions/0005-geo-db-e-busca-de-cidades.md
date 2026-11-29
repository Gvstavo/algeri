# 0005 — geo.db: importação do GeoNames e busca de cidades

- **Status:** aceita
- **Data:** 2026-11-29

## Contexto

As cidades vêm do GeoNames (`cities1000`, CC BY 4.0), com a zona IANA de cada
uma. O `geo.db` é regenerável e fica fora do git; o `import_geonames` o gera a
partir dos arquivos brutos em `downloads/geonames/`.

## Decisão

- **Entrada em texto.** O `import_geonames` lê `cities1000.txt`,
  `admin1CodesASCII.txt` e `countryInfo.txt`. O zip é descompactado por fora
  (`unzip -p cities1000.zip | import_geonames --cities - ...`), para não
  vendorizar uma biblioteca de descompressão só para isso.
- **Saída atômica.** O banco é escrito em `<destino>.tmp` e renomeado no fim;
  uma importação interrompida nunca deixa um `geo.db` pela metade.
- **Esquema.** Tabelas `countries`, `admin1`, `cities` e `meta` (fonte,
  licença, data da importação, contagens). Índice FTS5 `cities_fts` de
  conteúdo externo sobre `name`, `asciiname` e `alternatenames`, com
  `tokenize='unicode61 remove_diacritics 2'` ("sao paulo" encontra
  "São Paulo").
- **Linhas inválidas** (colunas a menos, coordenadas fora da faixa, zona vazia,
  linha maior que 64 KiB) são descartadas e contadas, sem abortar a importação.
- **Nomes de países** em inglês (como no `countryInfo.txt`). Nomes em
  português ficam para quando o `alternateNamesV2` for importado.
- **Correções de zona.** O importador tem uma tabela pequena de correções
  conhecidas de zona IANA por `geonameid`, aplicadas na importação (os
  arquivos brutos não mudam). Hoje: o distrito "Fernando de Noronha"
  (6317136) vem como `America/Recife` (UTC−3) e é corrigido para
  `America/Noronha` (UTC−2). Toda correção nova entra nessa tabela, com
  comentário, e num teste.
- **Busca** (`src/db/repos/geo_repo`): o texto do usuário nunca vira sintaxe
  FTS. Ele é quebrado em até 8 termos (letras, dígitos e bytes UTF-8), cada um
  vira `"termo"*` (prefixo), unidos por AND. Ordenação: primeiro as cidades
  que casam no nome principal (`name`/`asciiname`), depois as que casam só em
  nomes alternativos; em cada grupo, por população decrescente. Conexão só
  leitura.
- **Custo da busca** (a rota é pública): termos com menos de 2 bytes são
  ignorados e repetidos são descartados; o índice FTS tem `prefix='2 3'` e é
  otimizado na importação; os joins só rodam para as linhas do `LIMIT`; cada
  consulta tem prazo de 200 ms (progress handler), acima do qual é
  interrompida. Pontuação Unicode comum (U+00A0–U+00BF, U+2000–U+203F) e
  emoji separam termos.
- **Esquema versionado:** `meta.schema_version` (hoje 2) é conferido ao abrir;
  um geo.db de outra versão é recusado na partida.
- **Zona IANA** só entra se for bem formada (`[A-Za-z0-9_+-/]`, sem `..`, até
  64 bytes); a validação contra a lista de zonas válidas fica com quem usa o
  `tz_id` (fatia 3b).

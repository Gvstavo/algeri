# 0011 — Rotas JSON da fase 6b

**Status:** aceita · 2026-11-29

## Contexto

A fase 6b liga ao servidor as rotas abertas de `docs/api.md`: `POST
/api/charts/compute`, `GET /api/geo/search`, `GET /api/time/resolve` e `GET
/api/meta`. A decisão 0001 restringe o CivetWeb a `src/http/`.

## Decisão

- **Camadas:** `src/http/` lê a requisição (corpo até 64 KiB, senão 413) e
  chama um `HttpApiHandler` opaco. `src/api/` recebe método, caminho, query,
  Content-Type e corpo já lidos e devolve status + JSON; não conhece o
  CivetWeb. O `main.c` liga os dois.
- **Serializador comum:** `chart_json` saiu do `astro_cli` para `src/json/`,
  usado pelo CLI e pelo servidor; as fixtures valem para a API (teste
  compara byte a byte o `chart`).
- **Erros:** mensagens fixas em pt-BR. O texto interno (`err` do núcleo, do
  tzcode ou do SQLite) vai só para o stderr.
- **Entrada estrita:** datas `AAAA-MM-DD`, horas `HH:MM[:SS]` com faixa;
  números da query só decimais (sem `nan`, `inf` ou hex); inteiros JSON
  precisam ser inteiros; chave repetida ou `%00` na query é 400. O `tz_id`
  passa por `tz_id_is_valid` antes de qualquer uso.
- **geo.db:** pool de conexões só leitura (uma por thread do servidor,
  `SQLITE_THREADSAFE=2`), abertas sob demanda. A partida falha se o geo.db
  não existe ou tem outro `schema_version`.
- **Fila do cálculo:** contador atômico de cálculos simultâneos; acima de 6
  (8 threads − 2), 503 `busy`, para geo, meta e estáticos não ficarem presos
  atrás do mutex das efemérides.
- **Corpo:** prazo total de 10 s para recebê-lo; corpo incompleto ou lento
  fecha a conexão. Em prod o nginx bufferiza o corpo
  (`proxy_request_buffering on`, `client_body_timeout` curto).
- O Content-Type JSON só é exigido de rotas que leem corpo, depois do
  roteamento (rota desconhecida é 404).

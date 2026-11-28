# 0001 — CivetWeb como servidor HTTP na fase 1

- **Status:** aceita
- **Data:** 2026-11-28

## Contexto

O back-end em C precisa de um servidor HTTP embutido. O CivetWeb (MIT) é um
único `.c` vendorizável, sem dependências externas quando compilado com
`NO_SSL` e `NO_CGI`, e atende o MVP local. A última release (1.16) é de 2023.

## Decisão

- Usar o **CivetWeb 1.16** na fase 1, compilado com `NO_SSL` e `NO_CGI`
  (Lua, Duktape, WebSocket, HTTP/2 e zlib desligados).
- **Reavaliar antes da fase 3** (deploy). Alternativa considerada:
  **libmicrohttpd**.
- **Nenhum tipo do CivetWeb sai de `src/http/`.** O resto do código (`api/`,
  `auth/`, `db/` etc.) só conhece tipos próprios do Algedi, para que a troca
  do servidor HTTP fique restrita a `src/http/`.

## Consequências

- Trocar o servidor HTTP no futuro exige reescrever só `src/http/`.
- Somente os alvos que compilam `src/http/` podem incluir `civetweb.h`.

# 0009 — Tabelas e páginas da SPA (fase 1)

- **Status:** aceita
- **Data:** 2026-11-29

## Decisão

- **Shell:** `static/index.html` carrega os CSS por `<link>` (sem cadeia de
  `@import`) e `js/app.js`. Roteador próprio com History API
  (`js/router.js`); rotas desta fatia: `/`, `/mapa`, `/sobre` e página de
  "não encontrada". As demais páginas chegam com as fases 7.
- **DOM seguro:** `js/dom.js` (`h()`) monta tudo com `createElement` e
  `textContent`; nenhuma página usa `innerHTML`.
- **API:** `js/api.js` segue `docs/api.md`. Sem servidor, `?fixtures=1`
  liga o modo fixtures (guardado no `sessionStorage`), que responde com
  `static/fixtures/` — inclusive a lacuna de 04/11/2018 em São Paulo.
- **Fuso antes do cálculo:** a página inicial chama `/api/time/resolve` ao
  escolher data, hora e cidade e mostra o offset; em lacuna ou ambiguidade,
  o usuário escolhe uma das opções (nunca o sistema).
- **Tabelas** (Web Components em light DOM, para herdar o CSS global):
  `<dignity-table>` (regentes da posição — domicílio, exaltação,
  triplicidade, termo, face e decano —, debilidades e pontuação; a célula
  em que o planeta é o próprio regente é destacada e marcada em texto),
  `<aspect-table>`, `<points-table>` (ângulos, nodos, partes, almutens e
  cúspides) e `<stars-table>`.
- **Tema:** alternância guardada no `localStorage` até existirem as
  configurações da conta.
- `/mapa` mostra o último cálculo, guardado no `sessionStorage`.

# 0007 — Tokens visuais, temas e glifos

- **Status:** aceita
- **Data:** 2026-11-29

## Decisão

- **CSS em camadas** (`static/css/main.css`): `fonts.css` (@font-face local,
  `font-display: swap`), `tokens.css` (tipografia, espaço, raios, opacidade
  dos setores 18%/25%), temas em `themes/` (`night` é o padrão em `:root`;
  `parchment` via `data-theme="parchment"`) e `base.css`. A impressão força
  as cores do pergaminho.
- **Cores dos elementos** por tema, todas com contraste WCAG AA (≥ 4,5:1)
  sobre o fundo e as superfícies do próprio tema: Fogo carmim/terracota,
  Terra sálvia/oliva, Ar ocre/âmbar, Água cobalto/índigo (mais claras no
  céu noturno, mais escuras no pergaminho).
- **Glifos:** sprite SVG próprio (`static/glyphs/glyphs.svg`), 24×24, só
  traço em `currentColor`, com `<title>` em pt-BR: 7 planetas, 12 signos,
  5 aspectos, nodos, Fortuna, Espírito, parte genérica (partes opcionais),
  estrela fixa e retrógrado. Nenhum caractere Unicode astrológico.
- **`static/js/glyphs.js`:** nomes em pt-BR dos ids da API, elemento de cada
  signo e `glyph(id, label)`, que monta o `<svg><use>` com
  `createElementNS`. Com `label` o glifo é `role="img"`; sem ele, decorativo.
  A cor nunca é a única informação: signos e planetas sempre têm glifo ou nome.
- `static/dev/tokens.html` é uma página de conferência visual só para dev.

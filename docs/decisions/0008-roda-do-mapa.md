# 0008 — Roda do mapa (`<astro-wheel>`)

- **Status:** aceita (visual aprovado pelo usuário em 2026-11-29)
- **Data:** 2026-11-29

## Decisão

- Ascendente às 9 h, zodíaco no sentido anti-horário; SVG 600×600 com
  folha de estilo construída (`adoptedStyleSheets`, compatível com CSP).
- Camadas, de fora para dentro: zodíaco (setores por elemento, opacidade do
  token `--element-sector-opacity`) → graus (traço a cada 1°, maior a cada
  5° e nos limites dos decanos, a cada 10°) → cúspides (ângulos em dourado,
  mais grossos) → planetas → nodos e partes (dourado, no mesmo anel) →
  estrelas fixas (só as que fazem conjunção com algum ponto) → aspectos.
- Os quatro eixos (ASC, DSC, MC, IC) vêm de `chart.angles`, não das cúspides (nas Casas Iguais a cúspide 10 não é o MC), e mostram nome, grau exato e signo, com anti-colisão dos rótulos.
- Graus formatados por `formatLon` (glyphs.js), que arredonda a longitude inteira ao minuto. O Chart é validado antes de desenhar (números finitos, limites de tamanho); se for inválido, aparece uma mensagem de erro em vez de uma roda parcial.
- Testes da geometria em `tests/web/` (node:test, sem dependências), registrados no CTest quando há Node.
- Planetas, nodos e partes mostram glifo e grau no signo (`24°27′`, com
  `R` se retrógrado). A anti-colisão espalha em leque os grupos a menos de
  7°, preservando a ordem; um traço liga a posição real ao glifo.
- Aspectos: linha azul (Água) para trígono e sextil, vermelha (Fogo) para
  quadratura e oposição; tracejada se separativo. Conjunção não tem linha
  (aparece na tabela). Todo elemento tem `<title>` em pt-BR; a cor nunca é
  a única informação (o tipo está no título e nas tabelas da fatia 5c).

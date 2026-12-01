# 0019 — Júbilos planetários e tabela de dignidades compacta

- **Status:** aceita (pedido do mantenedor em 2026-12-01)
- **Data:** 2026-12-01

## Contexto

O mantenedor pediu o júbilo de cada planeta junto das dignidades e uma tabela
de dignidades menor (ela transbordava a coluna ao lado da roda), com a
exaltação e a queda mais visíveis.

## Decisão

1. **Casas do júbilo:** Mercúrio na 1, Lua na 3, Vênus na 5, Marte na 6,
   Sol na 9, Júpiter na 11, Saturno na 12.
2. A casa de um planeta é dada pelas cúspides do mapa (Placidus, ou Casas
   Iguais no fallback polar): fica na casa *n* se a longitude está entre a
   cúspide *n* (inclusive) e a *n*+1.
3. O júbilo é uma condição **acidental**: é **só indicado**, não entra na
   pontuação de Lilly (decisão 0003) nem no almuten.
4. A API traz, em cada planeta, `house` (1..12) e `joy` (booleano).
5. A tabela de dignidades usa cabeçalhos abreviados (com o nome completo em
   `<abbr title>`) e troca a coluna "Debilidades" por **Estado**: marcas de
   texto para domicílio, exaltado e júbilo (com a casa) e para exílio, queda e
   peregrino. A cor reforça, mas o texto já informa.

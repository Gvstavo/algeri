# 0003 — Pontuação de Lilly, peregrino e almuten

- **Status:** aceita (respostas do mantenedor em 2026-11-28)
- **Data:** 2026-11-28

## Contexto

O `CLAUDE.md` fixa os pesos da pontuação de Lilly (domicílio +5, exaltação +4,
triplicidade +3, termo +2, face +1; exílio −5, queda −4, peregrino −5) e pede
o almuten de Ascendente, MC e Fortuna. Quatro pontos não estavam definidos.

## Decisão

1. **Peregrino** é o planeta **sem nenhuma dignidade essencial e sem
   debilidade**. Um planeta em exílio ou queda, mesmo sem dignidades, recebe só
   a debilidade (ex.: Vênus em Áries fora dos próprios termos e faces = −5,
   e não −10).
2. **Exaltação** vale para o **signo inteiro** (+4 em qualquer grau). O grau
   de exaltação é informativo. A queda (−4) também vale para o signo inteiro.
3. **Triplicidade:** só o regente **da seita do mapa** recebe +3 (Ptolomeu/Lilly:
   no fogo, Sol de dia e Júpiter de noite; na água, Marte nos dois casos).
   Vale para a pontuação e para o almuten.
4. **Almuten** de um grau: soma, para cada planeta, os pesos das dignidades que
   ele tem naquele grau (domicílio 5, exaltação 4, triplicidade da seita 3,
   termo 2, face 1). Vence a maior soma; **empates são mostrados todos**, sem
   escolher sozinho.

## Tabelas usadas

- **Domicílios e exaltações:** tabela clássica, com o grau de exaltação
  (Sol 19° Áries, Lua 3° Touro, Mercúrio 15° Virgem, Vênus 27° Peixes,
  Marte 28° Capricórnio, Júpiter 15° Câncer, Saturno 21° Libra).
- **Termos egípcios** (Ptolomeu, *Tetrabiblos* I.20; Lilly). Somas conferidas
  nos testes: Saturno 57, Júpiter 79, Marte 66, Vênus 82, Mercúrio 76.
- **Faces:** ordem caldeia a partir de Marte em 0° Áries.
- **Decanos:** regência por triplicidade (o decano *n* de um signo é regido
  pelo senhor de domicílio do signo *n*-ésimo da mesma triplicidade). São
  distintos das faces e não entram na pontuação.

O almuten da Fortuna entra na fatia 2c, junto com o cálculo das partes.

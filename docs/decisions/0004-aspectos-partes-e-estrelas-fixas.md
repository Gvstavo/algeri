# 0004 — Aspectos, partes e estrelas fixas

- **Status:** aceita (respostas do mantenedor em 2026-11-28)
- **Data:** 2026-11-28

## Contexto

O `CLAUDE.md` define os aspectos ptolomaicos com orbe por soma das moieties,
as partes (Fortuna e Espírito por padrão, cinco opcionais) e as estrelas fixas
(lista curada, orbe de 1°, até 1°30' para as de 1ª magnitude). Os detalhes
abaixo foram decididos para a fatia 2c.

## Decisão

### Aspectos
- Só entre os 7 planetas (as moieties só existem para eles).
- Orbe permitida = soma das moieties dos dois planetas. Padrão: Sol 7,5 ·
  Lua 6 · Mercúrio 3,5 · Vênus 3,5 · Marte 3,75 · Júpiter 4,5 · Saturno 4,5;
  configurável por mapa (`ChartInput.moieties`).
- Se mais de um aspecto couber na orbe, vale o de menor orbe.
- **Aplicativo/separativo** pela variação da orbe: aplicativo quando a
  distância ao aspecto exato está diminuindo (velocidades instantâneas dos
  dois planetas, o que cobre retrogradação).

### Partes (fórmulas diurnas; à noite, os dois termos subtraídos se invertem)
- Fortuna = ASC + Lua − Sol · Espírito = ASC + Sol − Lua (padrão).
- Opcionais, pelos lotes herméticos de **Paulo Alexandrino**:
  Eros = ASC + Vênus − Espírito · Necessidade = ASC + Fortuna − Mercúrio ·
  Coragem = ASC + Fortuna − Marte · Vitória = ASC + Júpiter − Espírito ·
  Nêmesis = ASC + Fortuna − Saturno.
- O almuten da Fortuna segue a decisão 0003.

### Estrelas fixas
- **Lista curada:** as 15 behenianas, as 4 reais (Aldebaran, Regulus, Antares,
  Fomalhaut), todas as estrelas até magnitude 1,5 e as de magnitude até 2,5 a
  no máximo 10° de latitude eclíptica. Entradas do `sefstars.txt` que não são
  estrelas (polos galácticos, pontos de referência) ficam de fora. Resultado:
  35 estrelas, em `src/astro/tables/fixed_stars.c`.
- **1ª magnitude** = magnitude ≤ 1,5: orbe de 1°30'. Demais: orbe de 1°.
- Conjunções por longitude eclíptica com os planetas, os **quatro ângulos**
  (ASC, MC, DSC, IC), os dois nodos e a Fortuna.
- O resultado comporta o máximo teórico de conjunções (estrelas × pontos),
  sem truncamento. As magnitudes são lidas do catálogo uma vez, no
  `astro_init`, que também falha se o `sefstars.txt` estiver ausente ou não
  contiver alguma estrela da lista.

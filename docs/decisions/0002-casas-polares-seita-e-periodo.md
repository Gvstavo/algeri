# 0002 — Fallback polar das casas, cálculo da seita e período coberto

- **Status:** aceita
- **Data:** 2026-11-28

## Contexto

O `CLAUDE.md` define Placidus com fallback para Casas Iguais "acima de ~66°
(onde Placidus falha)" e seita diurna "se o Sol está acima do horizonte".
A implementação do `astro_core` (fatia 2a) precisou fixar os detalhes.

## Decisão

- **Gatilho do fallback:** a própria falha do Placidus na Swiss Ephemeris
  (`swe_houses_ex2` devolve `ERR`), e não um limiar fixo de latitude. O limite
  real depende da obliquidade da eclíptica e da hora; a falha da biblioteca é
  o critério exato. As cúspides de Porfírio que a biblioteca devolve nesse caso
  são descartadas e recalculadas como Casas Iguais a partir do Ascendente, com
  o aviso `CHART_WARN_PLACIDUS_FALLBACK`.
- **Seita:** o Sol está acima do horizonte quando `(ASC − Sol) mod 360` está
  em `(0°, 180°)`, isto é, no arco eclíptico que vai do Descendente ao
  Ascendente passando pelo MC (horizonte geométrico; a latitude eclíptica do
  Sol é desprezível). Sol exatamente sobre o horizonte conta como **noturno**.
- **Período:** só os arquivos `sepl_18`/`semo_18` são aceitos. O intervalo
  aceito vai de 1800-01-02 0h UT a 2399-12-31 (o primeiro dia de 1800 fica de
  fora: o cálculo do nodo verdadeiro e das velocidades precisa de margem antes
  do instante, e falha nas primeiras horas). Datas fora disso são recusadas, e se a biblioteca cair para a
  efeméride de Moshier (arquivos ausentes) o cálculo falha em vez de seguir
  com precisão menor sem avisar.
- **Nodo Sul:** oposto ao Norte em longitude e latitude, com a mesma velocidade.
- **Estado da Swiss Ephemeris:** compilada com `TLSOFF`, para que o caminho
  das efemérides e os caches sejam globais ao processo (sem isso seriam por
  thread, e o caminho definido na partida não chegaria às threads do
  servidor). O `ephem_adapter` segura o mutex durante todo o `astro_compute`.
- **Inicialização:** `astro_init` exige caminho absoluto, recusa a variável de
  ambiente `SE_EPHE_PATH` (que teria prioridade sobre a configuração) e faz um
  cálculo de sondagem, para que uma pasta errada falhe na partida e não a
  cada requisição.

## Consequências

- Mapas polares sempre trazem o aviso no resultado.
- Nascimentos antes de 1800 exigiriam novos arquivos de efeméride (registro
  no `DEPENDENCIES.md`) e a mudança dos limites `ASTRO_JD_MIN`/`ASTRO_JD_MAX`.

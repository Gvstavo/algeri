# 0018 — Formato de data na interface

**Status:** aceita · fase 1, passo 8 (polimento)

## Decisão

- Datas exibidas ao usuário usam **DD/MM/AA** (pedido do usuário): data/hora de nascimento
  (`formatBirthLocal`) e instantes das notas (`formatTimestamp`, no fuso do navegador, sem `Intl`).
- Como o ano com dois dígitos confunde séculos (1890 e 1990 viram "90"), a data de nascimento sai num
  `<time datetime="AAAA-MM-DD">` com `title` em DD/MM/AAAA, na lista de mapas e no cabeçalho do mapa.
- **Entrada:** campos de texto com máscara, **DD/MM/AAAA** (ano com 4 dígitos, sem ambiguidade de século; faixa
  1800-01-02 a 2399-12-31) e **HH:MM** em 24 h. Os seletores nativos (`type="date"`/`"time"`) seguem o idioma
  do navegador e foram abandonados. Ao editar um mapa, a hora intocada mantém os segundos salvos.
- O banco e a API continuam em ISO 8601.

# 0017 — Exportação da roda (SVG, PNG, PDF)

**Status:** aceita · fase 1, passo 8b

## Decisão

- **No navegador, sem servidor e sem biblioteca:** a exportação parte do `<svg>` já desenhado pelo
  `<astro-wheel>`. O servidor não ganha rota nova.
- **SVG autossuficiente:** cópia do desenho com as regras de estilo do componente, as variáveis de cor do tema
  já resolvidas, um fundo e os `<symbol>` do sprite de glifos copiados para `<defs>` (`<use href="#id">`). Um
  SVG usado como imagem não carrega recursos externos, então nada fica de fora. Fontes: as do sistema (as web
  fonts não entram no arquivo).
- **PNG:** o SVG desenhado num `<canvas>` em 3× (1800 px), no tema atual.
- **PDF:** uma página A4 escrita à mão (`static/js/wheel/pdf.js`, ~60 linhas): a roda como JPEG (`DCTDecode`,
  os bytes do canvas vão direto) e duas linhas de texto em Helvetica/WinAnsi (título e dados do mapa). Usa as
  cores do pergaminho (o tema de impressão) em fundo branco. Caracteres fora do Latin-1 viram equivalente
  ASCII (U+2212 → "-") ou "?".
- **Tabelas:** continuam saindo pela impressão do navegador (`Imprimir` → salvar como PDF), que já usa o
  estilo de impressão da fase 8a.
- **Nome do arquivo:** `algedi-<nome-do-mapa>` em ASCII (sem acentos), ex.: `algedi-ana-lucia.pdf`.

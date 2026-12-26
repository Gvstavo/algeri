# Protótipos de front-end

Três direções visuais para a refatoração do front-end, com o mesmo conteúdo: navegação,
formulário de nascimento, roda do mapa de exemplo (São Paulo, 15/05/1990 10:30), tabelas de
dignidades e aspectos e rodapé com o código-fonte.

Abra direto no navegador (`file://`), sem servidor:

| Arquivo | Direção | O que testar |
|---|---|---|
| `1-planetario.html` | Planetário em tela cheia (inspiração Stellarium): céu procedural, horizonte, janelas HUD flutuantes e arrastáveis, barra de ferramentas inferior com as camadas da roda | passar o cursor ou usar Tab nos planetas (painel de informação + retícula); ligar e desligar casas/aspectos/estrelas/pontos; abrir Dignidades e Aspectos |
| `2-constelacoes.html` | Nebulosa e constelações (inspiração na árvore de habilidades do Skyrim, sem nada do jogo): planetas como estrelas ligadas pelos aspectos, interface cerimonial | passar sobre um planeta acende a constelação dele e atualiza o cartão |
| `3-atlas-celeste.html` | Lâmina de atlas do séc. XVII: papel, tinta sépia, rubrica vermelha, rosa dos ventos, hachura, cartucho | botão "lâmina noturna" (azul-prússia) ou `#noturno` na URL; visualização de impressão |

- `shared/sample-chart.js`: gerado a partir de `static/fixtures/compute-sao-paulo-1990.json` e do sprite `static/glyphs/glyphs.svg`.
- `shared/astro-kit.js`: nomes pt-BR, formatação, roda genérica (classes `w-*` estilizadas por cada tema) e tabelas.
- As fontes vêm de `../static/fonts/`; nenhuma CDN.

Critérios para comparar: leitura da roda, legibilidade das tabelas, celular (~390 px), tema
claro/impressão, contraste e quanto custa levar o tema para os componentes reais (`astro-wheel`,
tabelas, `birth-form`).

Estes arquivos ficam só locais (fora do git).

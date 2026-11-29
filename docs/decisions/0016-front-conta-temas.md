# 0016 — Front-end da conta, temas e impressão

**Status:** aceita · fase 1, passo 8a

## Decisão

- **Páginas:** `/entrar`, `/cadastro`, `/mapas` (busca e "carregar mais" pelo cursor), `/mapas/novo`,
  `/mapas/{id}` (mapa recalculado, notas do mapa, editar, imprimir, excluir), `/mapas/{id}/editar`, `/notas`
  (gerais ou todas) e `/conta` (preferências, senha, exportação, exclusão). A prévia `/mapa` ganha "salvar"
  com sessão. O roteador aceita parâmetros (`/mapas/:id`).
- **Sessão no front:** a SPA chama `/api/auth/me` antes da primeira página. O `csrf_token` fica só em memória
  (módulo `api.js`) e vai no `X-CSRF-Token` de toda requisição que não é GET; o cookie é HttpOnly.
- **Formulário de nascimento** único (`components/birth-form.js`) para calcular, criar e editar; os padrões
  (nodo, partes, moieties) vêm das preferências da conta.
- **Tema:** com sessão, o tema é o das preferências e o botão grava nelas; sem sessão, só no `localStorage`.
- **Notas:** markdown com marked e saneamento pelo DOMPurify (`RETURN_DOM_FRAGMENT`, sem `innerHTML`); links
  ganham `rel="noopener noreferrer nofollow"`.
- **`tz_offset_changed`:** o mapa mostra o aviso com os dois offsets e um botão que regrava o mapa (o `PUT`
  resolve de novo com a tzdata atual).
- **Impressão:** só cabeçalho, roda e tabelas (sem menus, formulários e ações), nas cores do pergaminho.
- **Acessibilidade:** `aria-current` no menu e nas abas (marcado também por sublinhado e peso, não só cor),
  mensagens em `aria-live`/`role="alert"`, botão de tema com `aria-pressed`.
- **Servidor:** `.mjs` servido como `text/javascript` (`extra_mime_types` do CivetWeb), por causa do
  `X-Content-Type-Options: nosniff` e do módulo do DOMPurify.
- **Navegação assíncrona:** o roteador passa um `AbortSignal` a cada página e o aborta ao trocar de página;
  respostas atrasadas (ex.: `GET /api/charts/{id}`, que recalcula o mapa) não escrevem na página nova. Rotas
  literais têm prioridade sobre as com parâmetros (`route-match.js`, testado).
- **Sair:** só limpa a sessão no front se o servidor confirmou (204) ou a sessão já não existia (401); em outro
  erro, avisa e mantém. Ao sair, o último mapa calculado (`sessionStorage`) é apagado.
- **Preferências não carregadas:** ficam desconhecidas (`null`); nada é gravado por cima delas (o botão de tema
  só muda o tema local) e `/conta` oferece "tentar de novo".

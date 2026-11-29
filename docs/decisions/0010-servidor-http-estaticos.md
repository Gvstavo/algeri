# 0010 — Servidor HTTP: configuração, estáticos e fallback da SPA

- **Status:** aceita
- **Data:** 2026-11-29

## Decisão

- **Configuração** (`src/app/config`, inih): toda chave é obrigatória e
  validada (faixas, `mode` dev|prod, `source_url` https ou `TODO`); chave
  desconhecida é erro, para pegar erro de digitação. Caminhos relativos são
  resolvidos a partir da raiz do projeto (`--root`, padrão: diretório
  atual) e não podem conter `..`.
- **Servidor** (`src/http/http_server`): o CivetWeb fica `PRIVATE` à
  biblioteca `http_server`; a API pública não expõe nenhum tipo dele.
  Um único handler em `/`:
  - `/api/*`: 404 JSON (`not_found`) até a fase 6b;
  - só GET e HEAD fora de `/api` (senão 405);
  - estáticos só com `serve_static = true` (em prod o nginx serve `static/`);
  - o caminho decodificado é recusado se tiver `\`, bytes de controle,
    segmento vazio, `.`/`..` ou oculto (`.git`); o arquivo é resolvido com
    `realpath` e precisa ficar dentro da raiz de `static/` (link simbólico
    para fora é recusado) e ser arquivo regular;
  - sem arquivo: caminho sem extensão devolve o `index.html` (rota da SPA);
    com extensão, 404.
- **Cabeçalhos:** `nosniff`, `Referrer-Policy: same-origin`,
  `X-Frame-Options: DENY` e uma CSP sem inline (`script-src 'self'`,
  `style-src 'self'`) já em dev; a CSP definitiva fica no nginx (fase 3).
- Os cabeçalhos de segurança vão em todas as respostas (opção
  `additional_header` do CivetWeb e respostas próprias). Erros gerados pelo
  CivetWeb têm o corpo trocado por um texto genérico (`http_error`): caminho
  e `strerror` nunca chegam ao cliente. O `.gz` paralelo que o CivetWeb
  oferece a quem aceita gzip passa pela mesma checagem de raiz.
- Em `mode = prod`, o host precisa ser de loopback: o servidor C fica atrás
  do nginx, que deve bufferizar as requisições e ter timeouts curtos (o
  CivetWeb usa uma thread por conexão).
- `astro_server` bloqueia SIGINT/SIGTERM antes de criar as threads e os
  espera com `sigwait`, encerrando limpo.

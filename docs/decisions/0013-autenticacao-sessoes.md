# 0013 — Autenticação e sessões

**Status:** aceita · 2026-11-29

## Decisão

- **Camadas:** `src/auth/` (libsodium, sem SQL nem HTTP): normalização do
  e-mail, validação de texto UTF-8, Argon2id, tokens, chave do limitador e
  política de espera. `src/db/repos/auth_repo` guarda usuários, sessões,
  tentativas e segredos. `src/api/api_auth.c` atende `/api/auth/*`.
- **Senhas:** `crypto_pwhash_str` (Argon2id) com `auth.argon2_opslimit` e
  `auth.argon2_memlimit_mb`; os parâmetros ficam no hash e o login refaz o
  hash quando mudam (`crypto_pwhash_str_needs_rehash`).
- **Sessões:** token de 32 bytes aleatórios no cookie (base64url); o banco
  guarda só o BLAKE2b de 32 bytes. Token e CSRF novos a cada login e
  cadastro (sem fixação). Validade fixa de `auth.session_days`;
  `last_seen_at` atualizado no máximo a cada 5 min; sessões vencidas são
  apagadas a cada login. Cookie `algedi_session` em dev e
  `__Host-algedi_session` em prod; sempre `HttpOnly`, `Secure` (os navegadores
  aceitam em `http://localhost`), `SameSite=Lax`, `Path=/`.
- **CSRF:** token aleatório por sessão, comparado em tempo constante.
  `api_require_session` exige o `X-CSRF-Token` em todo método de escrita
  das rotas com login. Login e cadastro, sem sessão, exigem a própria origem
  (`Origin` e `Sec-Fetch-Site`); sem `Origin` (cliente que não é navegador),
  passam.
- **Força bruta no login:** a chave do `login_attempts` é BLAKE2b com chave do
  servidor (`app_secrets`, gerada na primeira partida) de "login" + e-mail
  normalizado, exista a conta ou não. A tentativa é reservada numa transação
  `BEGIN IMMEDIATE` antes do Argon2 (requisições simultâneas não leem o mesmo
  contador) e já conta como falha; o login certo apaga a linha.
  `auth.login_max_failures` falhas livres; depois espera de 1 s, 2 s, 4 s...
  até 15 min (nunca bloqueio permanente). As falhas são esquecidas depois de
  `auth.login_window_minutes` de silêncio após o fim do último bloqueio.
  Bloqueado: 429 com `retry_after_sec`, sem rodar o Argon2. E-mail inexistente
  roda o Argon2 contra um hash fictício (mesmo tempo, mesma mensagem). Linhas
  sem falha há 24 h são expurgadas.
- **Argon2 simultâneos:** no máximo 6 (as threads − 2); acima, 503 `busy`, para
  as outras rotas seguirem respondendo.
- **Cadastro:** até 3 tentativas por e-mail por hora e 20 por minuto no
  servidor inteiro (429, com log quando o limite global enche). Usuário,
  preferências e sessão numa só transação.
- **Pré-requisito de deploy (fase 3):** o limite por IP no nginx, em
  `/api/auth/*` principalmente; sem ele, um só cliente pode esgotar o limite
  global de cadastros e criar contas-lixo.
- **Logout:** com sessão, exige o CSRF e apaga a sessão (se a exclusão
  falha, 500 sem apagar o cookie). O cookie só é apagado quando veio na
  requisição e da própria origem (um site alheio não força o logout).
  Responde 204, sem corpo nem `Content-Length`.

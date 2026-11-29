# 0015 — Conta, preferências e LGPD

**Status:** aceita · fase 1, passo 7d

## Decisão

- **Senha atual** (troca de senha e exclusão de conta) passa pelo mesmo limitador do login, com a mesma chave
  por e-mail: errar a senha atual conta como falha de login.
- **Troca de senha:** numa transação, grava o novo hash, apaga todas as sessões do usuário e abre uma nova
  para a requisição atual (cookie renovado; o cliente lê o novo `csrf_token` em `/api/auth/me`).
- **Corrida senha × login:** o Argon2 roda fora de transação. Login e troca de senha só criam a sessão (e
  refazem o hash) numa transação que confere de novo que o hash da conta ainda é o verificado; se mudou, o
  login dá 401 e a troca de senha (ou a exclusão) 409. Assim um login com a senha antiga em andamento não sobrevive à troca.
- **Preferências:** `theme` (`night` | `parchment`), `node_type` (`true` | `mean`), `default_parts` (subconjunto
  das partes opcionais) e `moieties` (as sete, cada uma em (0, 15]) ou `null` para o padrão. Conta sem linha em
  `user_settings` responde o padrão.
- **Exportação:** um JSON em anexo (`algedi-dados.json`), lido num snapshot (`db_begin_read`); mapas trazem
  só a entrada (`birth`, `saved_time`), não o mapa calculado. Sem corte: todas as linhas. As notas são
  serializadas uma a uma num único buffer e só uma exportação roda por vez no servidor, da montagem ao fim
  do envio (503 `busy`; o contador cai num gancho `release` da resposta, chamado pelo `http/`).
- **Exclusão:** exige a senha; apaga o usuário (sessões, preferências, mapas e notas em cascata) e a linha de
  login de `login_attempts` do e-mail, na mesma transação, e expira o cookie. A linha de cadastro fica, para o
  limite por e-mail valer também em ciclos de cadastro e exclusão.

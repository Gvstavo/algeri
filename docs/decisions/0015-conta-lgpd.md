# 0015 — Conta, preferências e LGPD

**Status:** aceita · fase 1, passo 7d

## Decisão

- **Senha atual** (troca de senha e exclusão de conta) passa pelo mesmo limitador do login, com a mesma chave
  por e-mail: errar a senha atual conta como falha de login.
- **Troca de senha:** numa transação, grava o novo hash, apaga todas as sessões do usuário e abre uma nova
  para a requisição atual (cookie renovado; o cliente lê o novo `csrf_token` em `/api/auth/me`).
- **Preferências:** `theme` (`night` | `parchment`), `node_type` (`true` | `mean`), `default_parts` (subconjunto
  das partes opcionais) e `moieties` (as sete, cada uma em (0, 15]) ou `null` para o padrão. Conta sem linha em
  `user_settings` responde o padrão.
- **Exportação:** um JSON em anexo (`algedi-dados.json`), lido numa transação para ficar consistente; mapas
  trazem só a entrada (`birth`, `saved_time`), não o mapa calculado.
- **Exclusão:** exige a senha; apaga o usuário (sessões, preferências, mapas e notas em cascata) e as linhas de
  `login_attempts` do e-mail (login e cadastro), na mesma transação, e expira o cookie.

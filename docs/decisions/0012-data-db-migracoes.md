# 0012 — data.db: esquema, migrações e pool

**Status:** aceita · 2026-11-29

## Decisão

- **Migrações** em `src/db/migrations/NNNN_descricao.sql`, embutidas no
  binário no build (`cmake/embed_migrations.cmake` gera arrays de bytes;
  numeração contínua conferida no build). `db_migrate` aplica as pendentes,
  cada uma numa transação `BEGIN IMMEDIATE`, e registra em `schema_version`.
  Banco numa versão mais nova que a do binário: a partida falha (sem
  downgrade). O `astro_server` migra na partida, antes de aceitar conexões.
- **Conexão:** WAL, `synchronous=NORMAL`, `foreign_keys=ON`,
  `busy_timeout=5000`, `SQLITE_DBCONFIG_DEFENSIVE` e `TRUSTED_SCHEMA=0`.
- **Esquema (0001):** tabelas `STRICT`, datas ISO 8601 UTC em texto, `CHECK`
  nos enums e faixas, JSON validado com `json_valid`. Tudo do usuário cai em
  cascata ao excluir a conta. As notas têm FK composta `(chart_id,
  user_id) → charts(id, user_id)`: uma nota nunca aponta para mapa de outro
  usuário, mesmo com bug no repositório.
- **Ids públicos:** 128 bits aleatórios (`randombytes_buf`) em base32
  Crockford, 26 caracteres. Sem carimbo de tempo (um ULID revelaria a data
  de criação). `db_public_id_is_valid` filtra antes de consultar.
- **Defesas no esquema** (segunda barreira, além da validação da API):
  e-mail normalizado, hash `$argon2id$`, `token_hash` de 32 bytes, limites
  de tamanho dos textos, coerência entre modo de fuso, offset manual e fonte
  do offset. Expiração das sessões em Unix (comparação numérica).
- **`login_attempts`** não guarda o e-mail em claro: a chave é um hash com
  chave do servidor (7b), com índice para expurgo das linhas antigas.
- **Permissões:** o `astro_server` usa `umask(077)`; o data.db e seus `-wal`
  e `-shm` nascem só para o dono.
- **Pool:** `DbPool` genérico (um slot por thread do servidor, conexões
  abertas sob demanda, fechadas pela função do repositório), usado pelo geo.db
  e, a partir da 7b, pelo data.db. Ao devolver, transação esquecida é desfeita
  e statements em execução são resetados. Esgotamento e falha de abertura são
  status distintos.

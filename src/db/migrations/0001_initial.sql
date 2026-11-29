-- 0001: esquema inicial do data.db (usuários, sessões, mapas, notas).
-- Datas em texto ISO 8601 UTC ("2026-11-29T12:00:00Z"). Tabelas STRICT.

CREATE TABLE users (
    id            INTEGER PRIMARY KEY,
    public_id     TEXT    NOT NULL UNIQUE,
    email         TEXT    NOT NULL UNIQUE   -- normalizado: sem espaços nas pontas, minúsculas
                  CHECK (email = lower(trim(email)) AND length(email) BETWEEN 3 AND 254),
    password_hash TEXT    NOT NULL          -- Argon2id (libsodium), com os parâmetros
                  CHECK (password_hash LIKE '$argon2id$%'),
    display_name  TEXT    NOT NULL CHECK (length(display_name) BETWEEN 1 AND 100),
    created_at    TEXT    NOT NULL,
    updated_at    TEXT    NOT NULL
) STRICT;

CREATE TABLE sessions (
    id           INTEGER PRIMARY KEY,
    user_id      INTEGER NOT NULL REFERENCES users (id) ON DELETE CASCADE,
    token_hash   BLOB    NOT NULL UNIQUE    -- só o hash do token do cookie
                 CHECK (length(token_hash) = 32),
    csrf_token   TEXT    NOT NULL,
    created_at   TEXT    NOT NULL,
    last_seen_at INTEGER NOT NULL,          -- Unix (comparação numérica)
    expires_at   INTEGER NOT NULL           -- Unix
) STRICT;
CREATE INDEX sessions_user ON sessions (user_id);
CREATE INDEX sessions_expires ON sessions (expires_at);

CREATE TABLE user_settings (
    user_id       INTEGER PRIMARY KEY REFERENCES users (id) ON DELETE CASCADE,
    theme         TEXT    NOT NULL DEFAULT 'night' CHECK (theme IN ('night', 'parchment')),
    node_type     TEXT    NOT NULL DEFAULT 'true' CHECK (node_type IN ('true', 'mean')),
    default_parts TEXT    NOT NULL DEFAULT '[]' CHECK (json_valid(default_parts)),
    moieties      TEXT    CHECK (moieties IS NULL OR json_valid(moieties))
) STRICT;

-- O mapa guarda só a entrada (é recalculado ao abrir) e o fuso resolvido.
CREATE TABLE charts (
    id                INTEGER PRIMARY KEY,
    public_id         TEXT    NOT NULL UNIQUE,
    user_id           INTEGER NOT NULL REFERENCES users (id) ON DELETE CASCADE,
    name              TEXT    NOT NULL CHECK (length(name) BETWEEN 1 AND 200),
    birth_local       TEXT    NOT NULL,     -- "1990-05-15T10:30:00", hora civil
    city_id           INTEGER,
    place_name        TEXT    NOT NULL DEFAULT '' CHECK (length(place_name) <= 200),
    latitude          REAL    NOT NULL CHECK (latitude BETWEEN -90 AND 90),
    longitude         REAL    NOT NULL CHECK (longitude BETWEEN -180 AND 180),
    tz_id             TEXT    NOT NULL,     -- '' só no modo manual sem zona
    time_mode         TEXT    NOT NULL CHECK (time_mode IN ('auto', 'dst', 'standard', 'lmt', 'manual')),
    fold_choice       INTEGER CHECK (fold_choice IS NULL OR fold_choice IN (0, 1)),
    manual_offset_sec INTEGER CHECK (manual_offset_sec IS NULL OR manual_offset_sec BETWEEN -64800 AND 64800),
    node_type         TEXT    NOT NULL CHECK (node_type IN ('true', 'mean')),
    parts             TEXT    NOT NULL DEFAULT '[]' CHECK (json_valid(parts)),
    moieties          TEXT    CHECK (moieties IS NULL OR json_valid(moieties)),
    utc_offset_sec    INTEGER NOT NULL,
    offset_source     TEXT    NOT NULL CHECK (offset_source IN ('tzdata', 'lmt', 'manual')),
    is_dst            INTEGER NOT NULL CHECK (is_dst IN (0, 1)),
    tzdata_version    TEXT    NOT NULL,
    created_at        TEXT    NOT NULL,
    updated_at        TEXT    NOT NULL,
    UNIQUE (id, user_id),                   -- alvo da FK composta das notas
    CHECK (tz_id <> '' OR time_mode = 'manual'),
    CHECK ((time_mode = 'manual') = (manual_offset_sec IS NOT NULL)),
    CHECK (time_mode NOT IN ('lmt', 'manual') OR offset_source = time_mode)
) STRICT;
CREATE INDEX charts_user_updated ON charts (user_id, updated_at DESC, id DESC);

-- chart_id NULL = nota geral. A FK composta garante que a nota e o mapa são
-- do mesmo usuário (com chart_id NULL ela não se aplica).
CREATE TABLE notes (
    id         INTEGER PRIMARY KEY,
    public_id  TEXT    NOT NULL UNIQUE,
    user_id    INTEGER NOT NULL REFERENCES users (id) ON DELETE CASCADE,
    chart_id   INTEGER,
    title      TEXT    NOT NULL DEFAULT '' CHECK (length(title) <= 200),
    body_md    TEXT    NOT NULL DEFAULT '' CHECK (octet_length(body_md) <= 32768),
    created_at TEXT    NOT NULL,
    updated_at TEXT    NOT NULL,
    FOREIGN KEY (chart_id, user_id) REFERENCES charts (id, user_id) ON DELETE CASCADE
) STRICT;
CREATE INDEX notes_user_chart_updated ON notes (user_id, chart_id, updated_at DESC, id DESC);
CREATE INDEX notes_user_updated ON notes (user_id, updated_at DESC, id DESC);

-- Limitador de força bruta por conta. A chave é um hash com chave do servidor
-- (tipo + e-mail normalizado, exista a conta ou não): o e-mail não fica em
-- claro. Linhas antigas são expurgadas, e as do e-mail somem na exclusão da
-- conta (7b/7d).
CREATE TABLE login_attempts (
    key             BLOB    PRIMARY KEY CHECK (length(key) = 32),
    failures        INTEGER NOT NULL DEFAULT 0,
    last_failure_at INTEGER NOT NULL,       -- Unix
    locked_until    INTEGER NOT NULL DEFAULT 0
) STRICT;
CREATE INDEX login_attempts_last ON login_attempts (last_failure_at);

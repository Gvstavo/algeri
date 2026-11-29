-- 0002: segredos do servidor gerados na primeira partida (ex.: a chave do
-- hash do login_attempts). Ficam no data.db para sobreviver a reinícios.
CREATE TABLE app_secrets (
    name  TEXT PRIMARY KEY,
    value BLOB NOT NULL CHECK (length(value) = 32)
) STRICT;

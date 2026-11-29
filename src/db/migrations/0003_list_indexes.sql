-- 0003: listagens paginadas por (updated_at, public_id), o cursor da API
-- (o id sequencial nunca sai do servidor).
DROP INDEX charts_user_updated;
CREATE INDEX charts_user_updated ON charts (user_id, updated_at DESC, public_id DESC);
DROP INDEX notes_user_chart_updated;
DROP INDEX notes_user_updated;
CREATE INDEX notes_user_chart_updated ON notes (user_id, chart_id, updated_at DESC, public_id DESC);
CREATE INDEX notes_user_updated ON notes (user_id, updated_at DESC, public_id DESC);

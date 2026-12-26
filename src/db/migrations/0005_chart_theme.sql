-- Preserva o comportamento anterior para contas existentes.
ALTER TABLE user_settings ADD COLUMN chart_theme TEXT NOT NULL DEFAULT 'sect' CHECK (chart_theme IN ('system', 'sect'));

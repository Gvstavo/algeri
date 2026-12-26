-- Preferências visuais por conta; contas existentes começam com as camadas ocultas.
ALTER TABLE user_settings ADD COLUMN show_antiscia INTEGER NOT NULL DEFAULT 0 CHECK (show_antiscia IN (0, 1));
ALTER TABLE user_settings ADD COLUMN show_contra_antiscia INTEGER NOT NULL DEFAULT 0 CHECK (show_contra_antiscia IN (0, 1));

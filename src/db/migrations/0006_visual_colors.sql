-- NULL mantém as cores originais, dependentes do tema.
ALTER TABLE user_settings ADD COLUMN visual_colors TEXT CHECK (visual_colors IS NULL OR json_valid(visual_colors));

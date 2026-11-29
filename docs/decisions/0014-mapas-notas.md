# 0014 — Mapas e notas salvos

**Status:** aceita · 2026-11-29

## Decisão

- **Isolamento:** todo acesso passa por `data_repo` com o `user_id` da sessão
  na cláusula `WHERE`; recurso de outro usuário, inexistente ou com id
  malformado é 404 (sem distinguir). A sessão e o CSRF são conferidos antes
  de olhar o id. A FK composta das notas (0012) é a segunda barreira.
- **Mapa salvo:** só a entrada e o fuso resolvido (`utc_offset_sec`,
  `offset_source`, `is_dst`, `fold_choice`, `tzdata_version`). Ao abrir, o
  mapa é recalculado com o offset **salvo**; a tzdata atual é consultada só
  para o aviso `tz_offset_changed` (quando a fonte é `tzdata` e o offset
  mudou). Salvar valida o fuso como o `/compute`, inclusive o 409.
- **Paginação:** cursor `"<updated_at>_<id público>"`, ordem `updated_at`
  decrescente com desempate pelo id público (migração 0003 troca os índices).
  O id sequencial nunca sai. A consulta pede um item a mais para saber se há
  próxima página.
- **Busca por nome:** `LIKE` com `%`, `_` e `\` escapados (literais).
- **Cotas:** 1000 mapas e 5000 notas por conta (429 `quota_exceeded`),
  conferidas antes de inserir.
- **Notas:** título até 200 caracteres; corpo até 32 KiB de UTF-8 válido
  (controles só `\t`, `\n`, `\r`); `chart_id` imutável depois de criada.

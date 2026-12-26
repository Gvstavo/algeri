# Contrato da API (fase 1)

JSON em UTF-8, sob `/api`. Chaves em `snake_case`, enums em minúsculas e em
inglês (`"sun"`, `"taurus"`, `"trine"`). O texto para o usuário (mensagens de
erro) vem em pt-BR. Longitudes e orbes são em graus decimais; datas e horas
seguem a ISO 8601.

Os exemplos completos ficam em `static/fixtures/`, que o front-end usa
enquanto o servidor não existe (ver "Fixtures", no fim).

## Convenções

- **Erros:** status HTTP + `{"error": {"code": "...", "message": "..."}}`.
  O `code` é estável; o `message` é em pt-BR e pode mudar. A resposta nunca
  traz diagnóstico interno (caminhos, SQL, mensagens da Swiss Ephemeris).

  | Status | Códigos |
  |---|---|
  | 400 | `invalid_json`, `invalid_field` (com `field` dentro de `error`: caminho relativo ao corpo ou nome do parâmetro, ex.: `"place.tz_id"`) |
  | 401 | `unauthenticated` |
  | 403 | `csrf_failed` |
  | 404 | `not_found` (inclusive recurso de outro usuário) |
  | 409 | `time_gap`, `time_ambiguous`, `email_taken` |
  | 413 | `body_too_large` |
  | 415 | `unsupported_media_type` (escrita sem `Content-Type: application/json`) |
  | 422 | `time_mode_unavailable` (modo `dst`/`standard` sem opção possível na data) |
  | 429 | `too_many_attempts`, `quota_exceeded` (com `"retry_after_sec"` quando houver) |
  | 500 | `internal` |
  | 503 | `timeout` (busca de cidades acima do prazo), `busy` (fila do cálculo cheia) |

  Mapeamento do `tz_resolve`: `TZ_ERR_INVALID_INPUT` → 400 `invalid_field`;
  `TZ_ERR_UNKNOWN_ZONE` → 400 `invalid_field` (`place.tz_id`);
  `TZ_ERR_NOT_AVAILABLE` → 422 `time_mode_unavailable`; `TZ_ERR_ZONEINFO` → 500
  `internal`.

- **Sessão:** cookie `algedi_session` (`__Host-algedi_session` em prod;
  `HttpOnly`, `Secure`, `SameSite=Lax`, `Path=/`). Token novo a cada
  login (sem fixação de sessão), validade de `auth.session_days`; o banco guarda
  só o hash.
- **CSRF:** toda requisição que altera dados (POST, PUT, PATCH, DELETE) com
  sessão envia o cabeçalho `X-CSRF-Token` com o valor recebido em
  `/api/auth/login` ou `/api/auth/me`; o token é vinculado à sessão. O `/api/charts/compute` é
  aberto e não exige o token.
- **Escrita só em JSON:** todo POST, PUT e DELETE com corpo exige
  `Content-Type: application/json` (senão 415), o que obriga um preflight CORS
  vindo de outra origem. O servidor **não envia cabeçalhos CORS**. Em
  `/api/auth/*`, um `Origin` ou `Sec-Fetch-Site: cross-site` de outra origem é
  recusado com 403 `csrf_failed` (protege login e cadastro, que não têm sessão).
- **Números:** decimais finitos (sem `nan`, `inf`, hexadecimal nem lixo no
  fim); `fold`, `limit`, `manual_offset_sec` e `city_id` são inteiros estritos.
  Na query string vale a mesma regra.
- **IDs:** recursos são expostos só pelo `id` público (ULID, 26 caracteres);
  o id sequencial do banco nunca sai.
- **Corpo:** no máximo 64 KiB.

## Objetos comuns

### `BirthInput` (a entrada de um mapa, como fica salva)

```json
{
  "date": "1990-05-15",
  "time": "10:30:00",
  "place": {
    "city_id": 3448439,
    "name": "São Paulo",
    "latitude": -23.5475,
    "longitude": -46.63611,
    "tz_id": "America/Sao_Paulo"
  },
  "time_zone": { "mode": "auto", "fold": null, "manual_offset_sec": null },
  "options": { "node_type": "true", "parts": ["eros"], "moieties": null }
}
```

- `date`/`time`: hora civil do relógio (a da certidão), sem fuso. Anos
  1800–2399; segundos opcionais (`"10:30"`).
- `place.city_id`: geonameid (opcional). `place.name`: até 200 caracteres. `latitude` (−90..90), `longitude`
  (−180..180, leste positivo) e `tz_id` são obrigatórios; o `tz_id` precisa
  estar na lista de zonas da tzdata.
- `time_zone.mode`: `auto` | `dst` | `standard` | `lmt` | `manual`.
  `fold`: `null`, `0` ou `1` (a opção escolhida em lacuna ou ambiguidade).
  `manual_offset_sec`: só no modo `manual` (±64800, leste positivo).
- `options.node_type`: `true` | `mean`. `parts`: opcionais além de Fortuna e
  Espírito, entre `eros`, `necessity`, `courage`, `victory`, `nemesis`.
  `moieties`: `null` (padrão) ou objeto com os 7 planetas, cada um em
  (0, 15].

### `TimeResolution`

```json
{
  "tz_id": "America/Sao_Paulo",
  "tzdata_version": "2026f",
  "outcome": "resolved",
  "result": {
    "utc": "1990-05-15T13:30:00Z",
    "jd_ut": 2448027.0625,
    "offset_sec": -10800,
    "is_dst": false,
    "source": "tzdata",
    "abbr": "-03",
    "label": "UTC−03:00"
  },
  "options": [],
  "warnings": []
}
```

- `outcome`: `resolved` | `gap` | `ambiguous`.
- `result`: `null` em lacuna ou ambiguidade sem `fold`.
- `options`: as duas interpretações em lacuna ou ambiguidade (mesmo formato
  de `result`, em ordem: offset de antes, offset de depois); vazio nos demais
  casos.
- `source`: `tzdata` | `lmt` | `manual`. `label`: offset legível para mostrar
  antes do cálculo, com "· horário de verão" quando `is_dst`. O sinal é U+2212
  (−). Offsets com segundos (LMT) mostram os segundos: `"LMT UTC−03:06:28"`;
  offset manual: `"UTC−02:30 (manual)"`.
- `warnings`: `["borrowed_offset"]` quando o modo `dst`/`standard` usou o
  offset de outra data (até um ano), por falta de opção na data pedida;
  senão `[]`.

### `Chart`

A saída do `astro_cli`, sem mudanças. Na fase 6 o serializador sai de
`cli/main.c` para `src/json/chart_json.{c,h}`, usado pelo `astro_cli` e pelo
servidor; assim as fixtures geradas pelo CLI continuam valendo para a API.
Campos: `input`, `house_system`
(`placidus` | `equal`), `sect` (`diurnal` | `nocturnal`), `warnings`
(`["placidus_fallback_equal"]`), `angles` (`asc`, `mc`, `asc_rulers`,
`mc_rulers`), `cusps` (12), `planets` (7: `id`, `longitude`, `latitude`,
`speed`, `retrograde`, `sign`, `degree_in_sign`, `rulers`, `dignity`,
`house`, `joy`),
`nodes` (`north`, `south`: `longitude`, `latitude`, `speed`, `retrograde`,
`sign`, `degree_in_sign`), `almuten` (`asc`, `mc`, `fortune`: `planets`
empatados e `score`), `aspects` (`first`, `second`, `type`, `orb`,
`applying`), `parts` (`id`, `longitude`, `sign`; `rulers` só em
`fortune`), `fixed_stars` (35: `name`, `longitude`, `latitude`,
`magnitude`, `behenian`, `royal`) e `star_conjunctions` (`star`, `point`,
`orb`). `point` é um dos 7 planetas ou `asc`, `mc`, `dsc`, `ic`,
`north_node`, `south_node`, `fortune` (DSC = ASC + 180°, IC = MC + 180°).

`chart.warnings` traz só avisos do cálculo; os avisos de fuso ficam em
`time.warnings` e, no mapa salvo, em `warnings` do nível de cima. A interface
mostra todos.

`rulers` traz `domicile`, `exaltation` (ou `null`), `triplicity`, `term`,
`face` e `decan`. `dignity` traz os booleanos `domicile`, `exaltation`,
`triplicity`, `term`, `face`, `detriment`, `fall`, `peregrine` e o `score`
de Lilly. `house` é a casa do planeta (1..12; 0 só se indeterminada) e `joy` indica se ela é a
casa do seu júbilo (só informativo, não pontua; decisão 0019).

## Mapas

### `POST /api/charts/compute` (aberto)

Corpo: um `BirthInput`. Resposta 200:

```json
{ "time": { "...": "TimeResolution" }, "chart": { "...": "Chart" } }
```

Em lacuna ou ambiguidade sem `fold`: **409** `time_gap` ou `time_ambiguous`,
com `"time": TimeResolution` dentro de `error`. O front-end mostra as duas
opções e reenvia com `fold`.

Os cálculos passam por um mutex global (Swiss Ephemeris). A espera pelo
cálculo é limitada: com mais de 6 cálculos simultâneos (as threads do
servidor menos 2, que ficam para geo, meta e estáticos), a resposta é 503
`busy`.
O limite por IP chega com o nginx (fase 3).

### `GET /api/charts` (login)

Query: `q` (busca no nome, opcional; `%` e `_` são literais), `limit` (1–100, padrão 50), `cursor`.
Resposta 200:

```json
{
  "charts": [
    { "id": "01JDZ7Q2W8T3M4N5P6R7S8T9V0", "name": "Ana", "birth_local": "1990-05-15T10:30:00",
      "place_name": "São Paulo", "updated_at": "2026-11-29T12:00:00Z" }
  ],
  "next_cursor": null
}
```

### `POST /api/charts` (login)

Corpo: `{"name": "Ana", "birth": BirthInput}` (`name` com 1–200
caracteres). Valida o fuso como o `/compute` (inclusive o 409). Resposta
201: `StoredChart`.

### `GET /api/charts/{id}` (login)

Resposta 200: `StoredChart`, com o mapa recalculado ao abrir:

```json
{
  "id": "01JDZ7Q2W8T3M4N5P6R7S8T9V0",
  "name": "Ana",
  "birth": { "...": "BirthInput" },
  "saved_time": {
    "utc_offset_sec": -10800, "offset_source": "tzdata", "is_dst": false,
    "tzdata_version": "2026f"
  },
  "time": { "...": "TimeResolution" },
  "chart": { "...": "Chart" },
  "warnings": [],
  "created_at": "2026-11-29T12:00:00Z",
  "updated_at": "2026-11-29T12:00:00Z"
}
```

O `fold_choice` salvo é o `birth.time_zone.fold`. `time` e `chart` usam o
offset **salvo**. `warnings` traz
`{"code": "tz_offset_changed", "recalculated_offset_sec": -7200}` quando
`offset_source = tzdata` e o offset recalculado com a tzdata atual difere do
salvo; o usuário decide se atualiza (com um `PUT`).

### `PUT /api/charts/{id}` · `DELETE /api/charts/{id}` (login)

`PUT`: mesmo corpo do `POST`; resposta 200 `StoredChart`. `DELETE`:
resposta 204 (as notas do mapa vão junto).

## Notas

`Note`:

```json
{ "id": "01JDZ8...", "chart_id": "01JDZ7...", "title": "Retorno solar",
  "body_md": "Texto em **markdown**.", "created_at": "...", "updated_at": "..." }
```

`chart_id` é `null` nas notas gerais. Ele é resolvido com o `user_id` da
sessão (mapa inexistente ou de outro usuário → 404) e é imutável depois da
criação; as listagens filtram sempre por `user_id`. `title`: até 200 caracteres;
`body_md`: até 32 KiB, renderizado no front-end com marked + DOMPurify.

- `GET /api/charts/{id}/notes` (query `limit`, `cursor`) → 200
  `{"notes": [Note], "next_cursor": null}`.
- `POST /api/charts/{id}/notes` → corpo `{"title", "body_md"}` → 201 `Note`.
- `GET /api/notes` (query `general=true` para só as gerais, `limit`,
  `cursor`) → 200 `{"notes": [Note], "next_cursor": null}`.
- `POST /api/notes` → corpo `{"title", "body_md", "chart_id": null}` → 201.
- `GET`/`PUT`/`DELETE /api/notes/{id}` → 200 `Note` / 200 `Note` / 204
  (o `PUT` recebe `{"title", "body_md"}`).

**Cotas por conta:** até 1000 mapas e 5000 notas; acima disso, 429
`quota_exceeded`.

## Cidades e fuso

### `GET /api/geo/search?q=sao%20pau&limit=10` (aberto)

`q`: até 100 bytes, termos de 2+ caracteres. `limit`: 1–50 (padrão 10).
Resposta 200:

```json
{
  "cities": [
    { "id": 3448439, "name": "São Paulo", "admin1": "São Paulo", "country_code": "BR",
      "country": "Brazil", "latitude": -23.5475, "longitude": -46.63611,
      "population": 12400232, "tz_id": "America/Sao_Paulo" }
  ]
}
```

`q` sem termo válido: 400 `invalid_field`. Busca acima do prazo: 503
`timeout`.

### `GET /api/time/resolve` (aberto)

Query: `date`, `time`, `tz_id`, `longitude`, e opcionalmente `mode`,
`fold`, `manual_offset_sec` (mesmas regras do `BirthInput`). Resposta 200:
`TimeResolution`, **inclusive** em lacuna ou ambiguidade (aqui não é erro:
é a pergunta a fazer ao usuário).

## Autenticação

- `POST /api/auth/register` → `{"email", "password", "display_name"}`
  (senha com 10–256 caracteres, e-mail até 254, `display_name` 1–100) → 201
  `Me` e cookie de sessão. E-mail já usado: 409 `email_taken`. O cadastro tem
  limitador próprio em C (3 tentativas por e-mail normalizado por hora e 20
  por minuto no servidor, 429 com `retry_after_sec`). A enumeração
  de e-mails pelo cadastro é um risco aceito até a verificação de e-mail
  (fase 2), quando o cadastro passa a responder 202 genérico.
- `POST /api/auth/login` → `{"email", "password"}` → 200 `Me` e cookie.
  Credenciais erradas: 401 `unauthenticated`, com a mesma mensagem e o mesmo
  tempo de resposta exista ou não o e-mail. Excesso de falhas: 429. O
  `login_attempts` usa como chave o e-mail normalizado (sem espaços nas
  pontas, minúsculas), exista a conta ou não; o 429 e o `retry_after_sec` se
  comportam igual nos dois casos.
- `POST /api/auth/logout` → 204 (apaga a sessão e o cookie). Com sessão, exige o
  `X-CSRF-Token`; sem sessão, só apaga o cookie.
- `GET /api/auth/me` → 200 `Me`, ou 401.

`Me`: `{"email", "display_name", "created_at", "csrf_token"}`.

## Conta

- `PUT /api/account/password` → `{"current_password", "new_password"}` →
  204 (encerra as outras sessões e renova a sessão atual e o `csrf_token`).
  A senha atual passa pelo mesmo limitador do login.
- `GET /api/account/settings` → 200 `Settings`;
  `PUT /api/account/settings` → `Settings` → 200 `Settings`.
  `Settings`: `{"theme": "night" | "parchment", "chart_theme": "system" | "sect", "node_type": "true" | "mean",
  "default_parts": [], "moieties": null, "show_antiscia": false,
  "show_contra_antiscia": false}`. Os campos de antíscia são booleanos; se
  omitidos no PUT, preservam o valor anterior. `chart_theme` escolhe se o mapa
  acompanha o tema do sistema ou a seita; se omitido no PUT, preserva o valor
  anterior. O padrão é `sect`. `visual_colors` é `null` para as cores originais
  ou um objeto com `mode` (`elements` ou `signs`) e paletas completas `planets`,
  `elements` e `signs`, com cores `#RRGGBB`. A omissão no PUT preserva a escolha.
- `GET /api/account/export` → 200, `Content-Disposition: attachment`, JSON
  com `account` (`email`, `display_name`, `created_at`, sem `csrf_token`),
  `settings`, `charts` (com `birth`) e `notes` (LGPD).
- `DELETE /api/account` → `{"password"}` → 204; apaga tudo em cascata. A
  senha passa pelo mesmo limitador do login.

## Meta

`GET /api/meta` (aberto) → 200:

```json
{ "version": "0.1.0", "tzdata_version": "2026f", "ephemeris": "Swiss Ephemeris 2.10.04",
  "source_url": "https://...", "geonames_import": "2026-11-29" }
```

`source_url` é o link do código-fonte para o rodapé (AGPL §13).

## Fixtures

Em `static/fixtures/`, uma resposta de exemplo para cada formato principal:

| Arquivo | Conteúdo |
|---|---|
| `compute-sao-paulo-1990.json` | `POST /api/charts/compute`: São Paulo, 15/05/1990 10:30 |
| `compute-tromso-1985.json` | `POST /api/charts/compute`: Tromsø (Casas Iguais, `placidus_fallback_equal`) |
| `time-gap-2018.json` | `409 time_gap`: São Paulo, 04/11/2018 00:30 |
| `geo-search-sao-pau.json` | `GET /api/geo/search?q=sao pau` |

O `chart` das fixtures de cálculo vem do `astro_cli` e é regenerado com
`tools/gen_fixtures.sh [build]` (diretório do build, padrão `build`). As demais
fixtures são escritas à mão, conferidas com os testes de `test_time` e
`test_geo`.

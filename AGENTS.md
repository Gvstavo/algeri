 # Algedi

Software web para gerar **mapas astrais tradicionais**: dados local, data e hora, calcula o mapa em Placidus com aspectos, dignidades, faces, decanos, partes, nodos e estrelas fixas. Usuários guardam mapas e escrevem observações.

- **Back-end:** C17, binário único.
- **Front-end:** HTML + CSS + JS puro (ES modules + Web Components), sem framework e sem build.
- **Banco:** SQLite.
- **Efemérides:** Swiss Ephemeris.
- **Licença:** AGPL-3.0. Software não comercial, código aberto. O rodapé do site deve linkar o código-fonte (AGPL §13).
- **Idioma:** interface, documentação e comentários em português (pt-BR); identificadores de código em inglês.

## Regras de trabalho

- Siga a fase e o passo pedidos. Não adiante etapas nem gere código além do solicitado.
- **Nunca modifique arquivos em `third_party/`.** Atualizações passam pelo `third_party/DEPENDENCIES.md` (versão, URL, SHA-256).
- Decisões novas ou alteradas vão para `docs/decisions/` (um arquivo por decisão).
- Na dúvida sobre uma regra astrológica, pergunte. Não invente convenções.

## Arquitetura

```
Front-end (static/)  ──JSON/REST──▶  Back-end C
                                     http/ → api/ → json/
                                        ├── auth/   (sessões, Argon2id)
                                        ├── geo/ + time/ (cidades, fuso)
                                        ├── db/     (repositórios SQLite)
                                        └── astro/  (núcleo puro) → Swiss Ephemeris
```

- **`astro_core` é puro:** sem I/O, sem HTTP, sem SQLite, sem auth. Recebe entrada (JD em UT, lat, lon, configurações) e devolve `ChartResult`. Depende só de swisseph e tzcode.
- **Swiss Ephemeris tem estado global:** todo acesso passa pelo `ephem_adapter`, sob mutex.
- Os controladores **não escrevem SQL**: todo acesso ao banco passa por `db/repos/`.
- **CivetWeb fica restrito a `src/http/`:** nenhum tipo ou header do CivetWeb sai dessa pasta (ver `docs/decisions/0001-civetweb-na-fase-1.md`).
- O mapa é **recalculado ao abrir**; o banco guarda só a entrada.

## Estrutura

```
src/{app,http,api,auth,astro/tables,time,geo,db/migrations,db/repos,json}
cli/                  astro_cli: calcula e imprime JSON (testar o núcleo)
tools/                fetch_deps, import_geonames
third_party/          swisseph, sqlite, cjson, civetweb, tzcode, tzdata, inih, unity
ephe/                 sepl_18.se1, semo_18.se1, sefstars.txt
zoneinfo/             gerada pelo zic no build (fora do git)
data/                 data.db (usuários, com backup) · geo.db (cidades, regenerável) — fora do git
downloads/            pacotes brutos (fora do git)
config/               dev.ini, prod.ini.example
static/               css, js/{pages,components,wheel,tables}, vendor, fonts, glyphs, fixtures
tests/{unit,reference,api}
docs/{architecture.md, api.md, decisions/}
```

## Build

- CMake + Ninja, C17, build fora da árvore (`build/`), `compile_commands.json` exportado.
- Alvos: uma biblioteca estática por dependência de terceiros (avisos silenciados), `astro_core`, `astro_cli`, `astro_server`, `import_geonames` e testes (CTest + Unity).
- Avisos rigorosos tratados como erro **só no nosso código**.
- **Debug:** ASan + UBSan. **Release:** -O2, fortify, PIE.
- SQLite: `SQLITE_THREADSAFE=2` (multi-thread, uma conexão por thread), FTS5, sem APIs obsoletas, `SQLITE_OMIT_LOAD_EXTENSION` (sem extensões carregáveis). CivetWeb: sem SSL, CGI, Lua e WebSocket.
- libsodium vem do sistema (pkg-config); todo o resto é vendorizado.

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build
```

## Regras astrológicas

| Item | Decisão |
|---|---|
| Zodíaco | Tropical |
| Corpos | Só os 7 clássicos: Sol, Lua, Mercúrio, Vênus, Marte, Júpiter, Saturno |
| Casas | Placidus. Acima de ~66° de latitude (onde Placidus falha): **Casas Iguais** a partir do Ascendente, com aviso em `warnings` |
| Nodos | Norte e Sul. **Verdadeiro** por padrão, médio como opção |
| Seita | Diurna se o Sol está acima do horizonte |
| Domicílio / Exaltação | Tabela clássica, com grau de exaltação |
| Triplicidade | Ptolomeu/Lilly: Fogo Sol (dia) / Júpiter (noite) · Terra Vênus / Lua · Ar Saturno / Mercúrio · Água Marte / Marte |
| Termos | **Egípcios** |
| Faces | Ordem caldeia (Áries: Marte, Sol, Vênus…) |
| Decanos | Regência por triplicidade (Áries: Marte, Sol, Júpiter). São distintos das faces; mostrar os dois |
| Pontuação (Lilly) | Domicílio +5, exaltação +4, triplicidade +3, termo +2, face +1; exílio −5, queda −4, peregrino −5. Almuten de Ascendente, MC e Fortuna |
| Aspectos | Só os ptolomaicos (conjunção, sextil, quadratura, trígono, oposição). Orbe = soma das moieties: Sol 7,5 · Lua 6 · Mercúrio 3,5 · Vênus 3,5 · Marte 3,75 · Júpiter 4,5 · Saturno 4,5 (configurável). Indicar aplicativo/separativo |
| Partes | **Fortuna e Espírito** por padrão (fórmula invertida à noite). Opcionais por mapa: Eros, Necessidade, Coragem, Vitória, Nêmesis |
| Estrelas fixas | Lista curada (behenianas, reais e outras de 1ª/2ª magnitude) a partir do `sefstars.txt`. Conjunções a planetas, ângulos, nodos e Fortuna. Orbe 1°, até 1°30' para 1ª magnitude |

## Tempo e fuso (crítico)

- O usuário digita a **hora civil do relógio** (a da certidão). O sistema resolve o fuso via tzdata da IANA, usando a zona da cidade vinda do GeoNames.
- O resultado da resolução aparece **antes** do cálculo (ex.: "UTC−02:00 · horário de verão").
- **Caminho da zona:** o código nunca depende do `TZDIR` compilado no tzcode. O caminho passado ao `tz_tzalloc()` é sempre absoluto, montado com `paths.zoneinfo` + `tz_id`.
- **Segurança do `tz_id`:** só é aceito se estiver na lista de zonas válidas (evita path traversal). Nunca montar caminho com `tz_id` não validado.
- **Lacuna** (início do horário de verão) e **ambiguidade** (fim): nunca escolher sozinho; perguntar ao usuário.
- **Antes da adoção da hora padrão** (no Brasil, 1914): LMT calculada pela **longitude da cidade de nascimento**, e não pela LMT da cidade de referência da zona.
- Correção manual: forçar com ou sem horário de verão, LMT, ou offset digitado.
- Salvar: `birth_local`, `tz_id`, `utc_offset_sec`, `offset_source` (tzdata | lmt | manual), `is_dst`, `fold_choice`, `tzdata_version`. Ao abrir o mapa, se `offset_source = tzdata` e o offset recalculado divergir, avisar.
- O Brasil não tem horário de verão desde 2019 (Decreto 9.772/2019). A tzdata é vendorizada: para atualizar, nova versão no `DEPENDENCIES.md` e recompilar.

## Usuários, segurança e dados

- **Multiusuário** com SQLite em WAL, `busy_timeout`, `foreign_keys=ON`, uma conexão por thread, queries **sempre parametrizadas**.
- **Senhas:** Argon2id via libsodium (parâmetros guardados no hash; refazer o hash no login quando os parâmetros mudarem).
- **Sessões:** token aleatório de 32 bytes em cookie `HttpOnly` + `Secure` + `SameSite=Lax`; o banco guarda só o hash do token. CSRF em toda requisição que altera dados.
- **Força bruta:** limite por conta em C (`login_attempts`, espera crescente, nunca bloqueio permanente). Mensagem genérica e tempo de resposta igual quando o e-mail não existe. O limite por IP fica no nginx (fase 3).
- **Autorização:** todo repositório recebe o `user_id`. Recurso de outro usuário → **404**. URLs usam `public_id` aleatório (UUID/ULID), nunca o id sequencial.
- **Tabelas:** `users`, `sessions`, `user_settings`, `charts`, `notes` (`chart_id` NULL = nota geral; `user_id` sempre preenchido), `login_attempts`, `schema_version`.
- **LGPD:** exportar dados (JSON) e excluir conta (em cascata).
- `/api/charts/compute` é aberto a visitantes; salvar exige login.

## API

`POST /api/charts/compute` · CRUD `/api/charts[/{id}]` · `/api/charts/{id}/notes` · CRUD `/api/notes[/{id}]` · `GET /api/geo/search?q=` · `GET /api/time/resolve` · `/api/auth/{register,login,logout,me}` · `/api/account/{password,settings,export}` · `DELETE /api/account` · `GET /api/meta`

O contrato JSON fica em `docs/api.md`.

## Front-end

- SPA com rotas via History API (o servidor devolve `index.html` para rotas desconhecidas fora de `/api`).
- Páginas: `/` (início/calcular), `/mapa` (prévia), `/entrar`, `/cadastro`, `/mapas`, `/mapas/novo`, `/mapas/{id}`, `/mapas/{id}/editar`, `/notas`, `/conta`, `/sobre`.
- Web Components (`<astro-wheel>`, `<dignity-table>`, `<city-search>`…). lit-html é opcional.
- **Nunca** inserir texto do usuário como HTML. Notas em markdown: marked + DOMPurify.
- **Cores dos elementos (obrigatórias):** Fogo vermelho (carmim/terracota) · Terra verde (sálvia/oliva) · Ar amarelo (ocre/âmbar) · Água azul (cobalto/índigo). Tons refinados, setores com 15–25% de opacidade.
- **Temas:** "céu noturno" (padrão: azul-meia-noite, ouro velho) e "pergaminho" (claro, também usado na impressão).
- **Tipografia:** Cormorant Garamond (títulos), IBM Plex Sans (dados, algarismos tabulares). Fontes hospedadas localmente; sem Google Fonts nem CDNs.
- **Glifos:** sprite SVG próprio. Não usar caracteres Unicode astrológicos (viram emoji em celulares).
- Camadas da roda: zodíaco → graus/decanos → cúspides → planetas (com anti-colisão) → nodos e partes → estrelas fixas → aspectos no centro.
- Acessibilidade: a cor nunca é a única informação; contraste WCAG AA; respeitar `prefers-reduced-motion`.

## O que não usar

Next.js ou qualquer servidor Node · Mongoose (GPLv2, incompatível com AGPLv3) · Google Fonts ou CDNs · geocodificação online por padrão · bcrypt.

## Fases

**Fase 1 — MVP local** (atual)
1. Estrutura, dependências e build vazio *(passos 0–13 da estruturação inicial)*
2. `astro_core` + `astro_cli` + testes de referência (conferidos contra astro.com)
3. tzdata + `geo.db` + resolução de fuso
4. `docs/api.md` + fixtures
5. Front-end: tokens visuais, glifos, roda, tabelas
6. Servidor HTTP: `/compute`, geo, estáticos, fallback da SPA
7. Contas, sessões, migrações, mapas, notas, preferências
8. Polimento visual, temas, exportação (SVG/PNG/PDF)

Em dev, o próprio servidor C serve `static/` e escuta em `localhost`. `config/dev.ini` controla o modo (`dev` | `prod`).

**Fase 2:** verificação de e-mail, recuperação de senha (SMTP), extras (antíscias, hora planetária, parans).

**Fase 3 — deploy:** nginx (estáticos, proxy para 127.0.0.1, cabeçalhos de segurança/CSP, limite por IP) + certbot, systemd sem privilégios, fail2ban, backups do SQLite, sanitizers + fuzzing + testes de autorização.

## Testes de referência obrigatórios

Mapas comuns conferidos contra astro.com, mais os casos-limite: latitude acima de 66°, lacuna e ambiguidade do horário de verão, nascimento antes de 1914 (LMT), dois estados com regras diferentes no mesmo ano, verão depois de 2019, Fernando de Noronha, nascimento no exterior.
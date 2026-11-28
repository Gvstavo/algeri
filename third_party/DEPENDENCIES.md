# Dependências vendorizadas

Registro de tudo o que vem de fora do projeto. Para atualizar uma dependência:
baixar a nova versão da fonte oficial, conferir o checksum/assinatura, copiar
só os arquivos listados, atualizar esta tabela e o `THIRD_PARTY_LICENSES`.
Os arquivos em `third_party/` nunca são editados à mão.

- **SHA-256** é sempre o do pacote baixado (a URL da coluna "URL"), não dos
  arquivos copiados.
- **Verificação oficial** diz se o pacote foi conferido contra um checksum ou
  assinatura publicado pelo próprio projeto.
- Pacotes `archive/refs/tags/...` do GitHub são gerados pelo GitHub a partir da
  tag; o hash registrado vale para o arquivo baixado em 2026-11-28.
- libsodium não é vendorizada: vem do sistema via `pkg-config`
  (versão encontrada no ambiente de desenvolvimento: **1.0.22**).

## C

| Nome | Versão/tag | URL | Licença | SHA-256 | Verificação oficial | Arquivos copiados |
|---|---|---|---|---|---|---|
| Swiss Ephemeris | `v2.10.04` | https://github.com/aloistr/swisseph/archive/refs/tags/v2.10.04.tar.gz | AGPL-3.0 (dupla: AGPL ou licença profissional) | `2523d238031036a71ffefa0460d26c84f8ff59876d8ff6268bc606a1934bcf28` | não disponível | `swedate.c swehouse.c swejpl.c swemmoon.c swemplan.c sweph.c swephlib.c swecl.c swehel.c` (lista `SWEOBJ` do Makefile) · `swehouse.h swejpl.h swemptab.h swenut2000a.h sweodef.h swephexp.h swedll.h sweph.h swephlib.h` (headers incluídos por esses `.c`) · `LICENSE` |
| SQLite (amalgamation) | `3.54.1` (3540100) | https://sqlite.org/2026/sqlite-amalgamation-3540100.zip | Domínio público | `0a9c8e34352dad46006aa82836d5383bff9dc6bc9ce5a60553c05aa30e6ad1f9` | **sim** — SHA3-256 `92281c86e2957f9b9305890f9ac04204caa7b677cc868dc326d942689df28e30` confere com sqlite.org/download.html | `sqlite3.c sqlite3.h` · `LICENSE.md` (nosso: transcrição do aviso do `sqlite3.h`) |
| cJSON | `v1.7.19` | https://github.com/DaveGamble/cJSON/archive/refs/tags/v1.7.19.tar.gz | MIT | `7fa616e3046edfa7a28a32d5f9eacfd23f92900fe1f8ccd988c1662f30454562` | não disponível | `cJSON.c cJSON.h LICENSE` |
| CivetWeb | `v1.16` | https://github.com/civetweb/civetweb/archive/refs/tags/v1.16.tar.gz | MIT | `f0e471c1bf4e7804a6cfb41ea9d13e7d623b2bcc7bc1e2a4dd54951a24d60285` | não disponível | `civetweb.c` · `civetweb.h` (de `include/`) · `md5.inl mod_mbedtls.inl wolfssl_extras.inl openssl_dl.inl sort.inl match.inl response.inl http2.inl mod_zlib.inl timer.inl mod_lua.inl mod_lua_shared.inl mod_duktape.inl sha1.inl handle_form.inl` · `LICENSE.md` (os `external_*.inl` não existem no pacote: são ganchos para código do usuário; `mod_lua_shared.inl` não foi copiado, pois Lua está desligado) |
| inih | `r63` | https://github.com/benhoyt/inih/archive/refs/tags/r63.tar.gz | BSD-3-Clause | `5d7967de62c5bfdc4f9f5ab06ce44c9e498bae021c7dac5792c0696e76aa9963` | não disponível | `ini.c ini.h LICENSE.txt` |
| Unity | `v2.7.0` | https://github.com/ThrowTheSwitch/Unity/archive/refs/tags/v2.7.0.tar.gz | MIT | `e84eb301ca7967831e68b1728f911e87fa2d345d8ddb64f897bc2f2ee24a321c` | não disponível | `unity.c unity.h unity_internals.h LICENSE.txt` |
| tzcode (IANA) | `2026f` | https://data.iana.org/time-zones/releases/tzcode2026f.tar.gz | Domínio público | `5a18da01393679ef2559214dc687563f7f3d05691f6f58b7fbc0166f3e796cd6` | **sim** — assinatura `.asc` válida (Paul Eggert, `7E37 92A9 D8AC F7D6 33BC 1588 ED97 E90E 62AA 7E34`; chave obtida em keys.openpgp.org) | `localtime.c zic.c private.h tzfile.h version LICENSE` (`tzdir.h` e `version.h` são gerados pelo CMake em `build/`) |
| tzdata (IANA) | `2026f` | https://data.iana.org/time-zones/releases/tzdata2026f.tar.gz | Domínio público | `01b4a91cec5167ed48c11e8ab78f2048cead78ce94b0cafcad0ae8c5a3044d3d` | **sim** — assinatura `.asc` válida (mesma chave) | `africa antarctica asia australasia europe northamerica southamerica etcetera backward LICENSE` |

Assinaturas IANA: `tzcode2026f.tar.gz.asc` (SHA-256 `6c61c37ad500fde0991365fec033596ec77de4ef472fd5eab5cd74a7f25e04a2`),
`tzdata2026f.tar.gz.asc` (SHA-256 `21d673c017910cf47e392e2e8e23a855ed22456da16a9a26ae714bd1e723255d`), mesmas URLs com sufixo `.asc`.

## Dados

| Nome | Versão/data | URL | Licença | SHA-256 | Verificação oficial | Destino |
|---|---|---|---|---|---|---|
| Swiss Ephemeris — planetas 1800–2400 | tag `v2.10.04` | https://raw.githubusercontent.com/aloistr/swisseph/v2.10.04/ephe/sepl_18.se1 | AGPL-3.0 (Swiss Ephemeris) | `9f057b316b1890a7f9340d0bf92db96edbab4939dbcc54762b62f6a70a059eb0` | não disponível | `ephe/sepl_18.se1` |
| Swiss Ephemeris — Lua 1800–2400 | tag `v2.10.04` | https://raw.githubusercontent.com/aloistr/swisseph/v2.10.04/ephe/semo_18.se1 | AGPL-3.0 (Swiss Ephemeris) | `1ca07bd67c24374d77226180c20a4f9996cba013697894810518e7eb582ca4f7` | não disponível | `ephe/semo_18.se1` |
| Swiss Ephemeris — estrelas fixas | tag `v2.10.04` | https://raw.githubusercontent.com/aloistr/swisseph/v2.10.04/ephe/sefstars.txt | AGPL-3.0 (Swiss Ephemeris) | `18b0dcafbe5b7240773daba2c038a325f5b3fc4163f61e0a7f4e92abd4f517c6` | não disponível | `ephe/sefstars.txt` |
| GeoNames — cidades ≥ 1000 hab. | baixado em 2026-11-28 | https://download.geonames.org/export/dump/cities1000.zip | CC BY 4.0 — exige crédito na página Sobre | `9dde45d339e8b84d40eb0558269820432ea1237cfe8fd0c50c9f57e86f8c5269` | não disponível (o GeoNames atualiza continuamente e não publica checksums) | `downloads/geonames/` (fora do git) |
| GeoNames — códigos admin1 | baixado em 2026-11-28 | https://download.geonames.org/export/dump/admin1CodesASCII.txt | CC BY 4.0 — exige crédito na página Sobre | `2e4867f5397acb056ea26377601b57af37cb4c81399770225018e9e439e91ad3` | não disponível | `downloads/geonames/` (fora do git) |
| GeoNames — países | baixado em 2026-11-28 | https://download.geonames.org/export/dump/countryInfo.txt | CC BY 4.0 — exige crédito na página Sobre | `79f8f59ea01cbb40438bf1856dd6c2ff201f03f8fc72d0530b2646aaf603ef04` | não disponível | `downloads/geonames/` (fora do git) |

Os SHA-256 das efemérides são dos próprios arquivos (iguais aos de dentro do pacote da tag, conferidos).
Os do GeoNames mudam a cada download.

## Front-end

| Nome | Versão/tag | URL | Licença | SHA-256 | Verificação oficial | Arquivos copiados |
|---|---|---|---|---|---|---|
| DOMPurify | `3.5.0` | https://github.com/cure53/DOMPurify/releases/download/3.5.0/3.5.0.tar.gz | Apache-2.0 OU MPL-2.0 | `01cc900af850c0a1912a81a38eb673615bf577c4abb7bfcafedeab0acc15f16b` | não — há assinatura Sigstore (`3.5.0.tar.gz.sigstore.json`), mas `cosign` não está instalado | `dist/purify.es.mjs` (ESM **não minificado**: a release não traz ESM minificado) · `LICENSE` · `LICENSE-MPL` → `static/vendor/dompurify/` |
| marked | `18.3.0` | https://registry.npmjs.org/marked/-/marked-18.3.0.tgz | MIT (+ licença do Markdown original, BSD-3-Clause) | `ac4b23ef5425d83f7aad00a81640d29e5b0fd81a6361a30fa96b4b8bb228ad24` | **sim** — sha512 `sha512-ed8zmPXlBb3UfGXN5iHMQyMhFpdqLgoV5umUXx/Q1R+FW3q8VpqpyoKUwlENL9appo2UMvNLURDVaT3AMOryGA==` confere com o campo `dist.integrity` de https://registry.npmjs.org/marked/18.3.0 | `package/lib/marked.esm.js` (ESM minificado) · `package/LICENSE` → `static/vendor/marked/` |
| Cormorant Garamond | `v4.002` | https://github.com/CatharsisFonts/Cormorant/releases/download/v4.002/Cormorant_Webfonts_v4.002.zip | SIL OFL 1.1 | `7e8793b8f46e2542bd2dceec0c92fe74132298c8e7faaa37647e21726ea0d380` | não disponível | `CormorantGaramond-{Regular,Italic,Medium,SemiBold}.woff2 OFL.txt` → `static/fonts/cormorant-garamond/` |
| IBM Plex Sans | `@ibm/plex-sans@1.3.6` | https://github.com/IBM/plex/releases/download/%40ibm/plex-sans%401.3.6/ibm-plex-sans.zip | SIL OFL 1.1 | `a52bd405930040a6bfdb5c8aff67f1b7205538999986e2186d8f8895ca6a5de1` | não disponível | `fonts/complete/woff2/IBMPlexSans-{Regular,Italic,Medium,SemiBold}.woff2` (conjunto completo, cobre Latin-1 e Latin Extended-A) · `LICENSE.txt` (OFL) → `static/fonts/ibm-plex-sans/` |

**marked:** a tag no GitHub não traz o build (`lib/` não é versionado) e a release não tem
anexos; o build oficial só é publicado no registro do npm, aceito como fonte oficial.
Baixado só o `.tgz` (sem `npm install`, sem scripts), sha512 conferido contra os
metadados do registro antes de extrair.

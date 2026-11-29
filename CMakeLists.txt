cmake_minimum_required(VERSION 3.20)

project(algedi
  VERSION 0.1.0
  DESCRIPTION "Mapas astrais tradicionais"
  LANGUAGES C)

# --- Padrões gerais ----------------------------------------------------------

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Debug CACHE STRING "Tipo de build" FORCE)
  set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS Debug Release)
endif()

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)            # -std=c17, sem extensões GNU
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

list(APPEND CMAKE_MODULE_PATH ${CMAKE_SOURCE_DIR}/cmake)
include(AlgediCompilerOptions)
option(BUILD_TESTING "Compilar os testes" ON)
if(BUILD_TESTING)
  enable_testing()
endif()

# zoneinfo/ gerada pelo zic na raiz do projeto (fora do git).
set(ALGEDI_ZONEINFO_DIR ${CMAKE_SOURCE_DIR}/zoneinfo)

# --- Dependências ------------------------------------------------------------

add_subdirectory(third_party)

find_package(PkgConfig)
if(NOT PKG_CONFIG_FOUND)
  message(FATAL_ERROR "pkg-config não encontrado. Instale o pkg-config para localizar a libsodium.")
endif()
pkg_check_modules(SODIUM IMPORTED_TARGET libsodium)
if(NOT SODIUM_FOUND)
  message(FATAL_ERROR "libsodium não encontrada via pkg-config. Instale a libsodium "
                      "(com os arquivos de desenvolvimento) pelo gerenciador de pacotes do sistema.")
endif()
message(STATUS "libsodium ${SODIUM_VERSION}")

# --- zoneinfo/ ---------------------------------------------------------------
# Roda o zic sobre a tzdata vendorizada. Refeito quando a tzdata ou o zic
# mudam. O ASan tem a detecção de vazamentos desligada aqui: o zic é uma
# ferramenta de build de terceiros e não libera memória ao sair.

set(ALGEDI_TZDATA_FILES
  africa antarctica asia australasia europe northamerica southamerica
  etcetera backward)
list(TRANSFORM ALGEDI_TZDATA_FILES PREPEND ${CMAKE_SOURCE_DIR}/third_party/tzdata/)

set(ALGEDI_ZONEINFO_STAMP ${CMAKE_BINARY_DIR}/zoneinfo.stamp)
add_custom_command(
  OUTPUT ${ALGEDI_ZONEINFO_STAMP}
  COMMAND ${CMAKE_COMMAND} -E make_directory ${ALGEDI_ZONEINFO_DIR}
  COMMAND ${CMAKE_COMMAND} -E env ASAN_OPTIONS=detect_leaks=0
          $<TARGET_FILE:tz_zic> -d ${ALGEDI_ZONEINFO_DIR} ${ALGEDI_TZDATA_FILES}
  COMMAND ${CMAKE_COMMAND} -E touch ${ALGEDI_ZONEINFO_STAMP}
  DEPENDS tz_zic ${ALGEDI_TZDATA_FILES}
  COMMENT "Gerando zoneinfo/ (tzdata ${ALGEDI_TZ_VERSION}) com o zic"
  VERBATIM)
add_custom_target(zoneinfo ALL DEPENDS ${ALGEDI_ZONEINFO_STAMP})

# --- Alvos do projeto --------------------------------------------------------

# astro_core é o núcleo puro: sem I/O, HTTP, SQLite ou autenticação.
# REGRA: ele só pode ligar com swisseph e tzcode. Nunca acrescente sqlite3,
# civetweb, libsodium (nem cjson/inih) aqui; isso pertence às camadas de fora.
add_library(astro_core STATIC
  src/astro/astro_core.c
  src/astro/ephem_adapter.c
  src/astro/dignities.c
  src/astro/aspects.c
  src/astro/parts.c
  src/astro/stars.c
  src/astro/tables/dignity_tables.c
  src/astro/tables/fixed_stars.c)
target_include_directories(astro_core PUBLIC src/astro)
target_link_libraries(astro_core PUBLIC swisseph tzcode)
algedi_project_target(astro_core)

# Serialização JSON do mapa (formato Chart de docs/api.md), comum ao CLI e
# ao servidor.
add_library(chart_json STATIC src/json/chart_json.c)
target_include_directories(chart_json PUBLIC src/json)
target_link_libraries(chart_json PUBLIC astro_core cjson)
algedi_project_target(chart_json)

add_executable(astro_cli cli/main.c)
target_link_libraries(astro_cli PRIVATE astro_core chart_json cjson)
target_compile_definitions(astro_cli PRIVATE
  ALGEDI_DEFAULT_EPHE_DIR="${CMAKE_SOURCE_DIR}/ephe")
algedi_project_target(astro_cli)

# Configuração (.ini) e servidor HTTP. O CivetWeb só é visível em src/http/
# (PRIVATE): nenhum tipo dele sai dessa pasta (decisão 0001).
add_library(app_config STATIC src/app/config.c)
target_include_directories(app_config PUBLIC src/app)
target_link_libraries(app_config PRIVATE inih)
algedi_project_target(app_config)

add_library(http_server STATIC src/http/http_server.c)
target_include_directories(http_server PUBLIC src/http)
target_link_libraries(http_server PRIVATE civetweb)
algedi_project_target(http_server)

# Rotas JSON (src/api/): não conhecem o CivetWeb.
# Autenticação: criptografia e regras (src/auth/) e repositório (src/db/repos/).
add_library(auth STATIC src/auth/auth.c)
target_include_directories(auth PUBLIC src/auth)
target_link_libraries(auth PUBLIC PkgConfig::SODIUM)
algedi_project_target(auth)

add_library(auth_repo STATIC src/db/repos/auth_repo.c)
target_include_directories(auth_repo PUBLIC src/db/repos)
target_link_libraries(auth_repo PUBLIC db PRIVATE PkgConfig::SODIUM)
algedi_project_target(auth_repo)

add_library(data_repo STATIC src/db/repos/data_repo.c)
target_include_directories(data_repo PUBLIC src/db/repos)
target_link_libraries(data_repo PUBLIC db)
algedi_project_target(data_repo)

add_library(api STATIC src/api/api.c src/api/api_auth.c src/api/api_charts.c)
target_include_directories(api PUBLIC src/api)
target_link_libraries(api PUBLIC chart_json time_tz geo_repo db auth auth_repo data_repo astro_core cjson)
algedi_project_target(api)

add_executable(astro_server src/main.c)
target_link_libraries(astro_server PRIVATE
  app_config http_server api db PkgConfig::SODIUM)
algedi_project_target(astro_server)

# Importação do GeoNames (biblioteca, para ser testada) e o executável.
add_library(geonames_import STATIC tools/import_geonames/geonames_import.c)
target_include_directories(geonames_import PUBLIC tools/import_geonames)
# geo_repo: GEO_SCHEMA_VERSION e a validação de zona são compartilhados.
target_link_libraries(geonames_import PUBLIC sqlite3 geo_repo)
algedi_project_target(geonames_import)

add_executable(import_geonames tools/import_geonames/main.c)
target_link_libraries(import_geonames PRIVATE geonames_import)
algedi_project_target(import_geonames)

# Repositórios: todo SQL do servidor mora em src/db/repos/.
# data.db: conexões, migrações embutidas e pool (decisão 0012).
file(GLOB ALGEDI_MIGRATIONS CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/src/db/migrations/*.sql")
set(ALGEDI_MIGRATIONS_INC "${CMAKE_CURRENT_BINARY_DIR}/generated/db_migrations.inc")
add_custom_command(
  OUTPUT "${ALGEDI_MIGRATIONS_INC}"
  COMMAND ${CMAKE_COMMAND} -DOUT=${ALGEDI_MIGRATIONS_INC}
          -DSRC_DIR=${CMAKE_SOURCE_DIR}/src/db/migrations
          -P ${CMAKE_SOURCE_DIR}/cmake/embed_migrations.cmake
  DEPENDS ${ALGEDI_MIGRATIONS} ${CMAKE_SOURCE_DIR}/cmake/embed_migrations.cmake
  COMMENT "Embutindo as migrações SQL")
add_library(db STATIC src/db/db.c "${ALGEDI_MIGRATIONS_INC}")
target_include_directories(db PUBLIC src/db PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(db PUBLIC sqlite3 PRIVATE PkgConfig::SODIUM)
algedi_project_target(db)

add_library(geo_repo STATIC src/db/repos/geo_repo.c)
target_include_directories(geo_repo PUBLIC src/db/repos)
target_link_libraries(geo_repo PUBLIC sqlite3)
algedi_project_target(geo_repo)

# Resolução de fuso (src/time/). A lista de zonas válidas é gerada na
# configuração a partir das linhas Zone e Link da tzdata vendorizada.
set(ALGEDI_TZ_NAMES)
foreach(f IN LISTS ALGEDI_TZDATA_FILES)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${f})
  file(STRINGS ${f} lines REGEX "^(Zone|Link)[ \t]")
  foreach(l IN LISTS lines)
    string(REGEX REPLACE "[ \t]+" ";" fields "${l}")
    list(GET fields 0 kind)
    if(kind STREQUAL "Zone")
      list(GET fields 1 name)
    else()
      list(GET fields 2 name)
    endif()
    list(APPEND ALGEDI_TZ_NAMES "${name}")
  endforeach()
endforeach()
list(REMOVE_DUPLICATES ALGEDI_TZ_NAMES)
foreach(name IN LISTS ALGEDI_TZ_NAMES)
  string(LENGTH "${name}" len)
  if(len GREATER 64) # TZ_ID_MAX em src/time/tz_resolve.h
    message(FATAL_ERROR "Zona da tzdata maior que TZ_ID_MAX: ${name}")
  endif()
endforeach()
list(SORT ALGEDI_TZ_NAMES COMPARE STRING)
list(TRANSFORM ALGEDI_TZ_NAMES PREPEND "    \"")
list(TRANSFORM ALGEDI_TZ_NAMES APPEND "\",")
list(JOIN ALGEDI_TZ_NAMES "\n" ALGEDI_TZ_NAMES_C)
file(CONFIGURE OUTPUT ${CMAKE_BINARY_DIR}/generated/time/tz_zone_names.inc
  CONTENT "/* Gerado pelo CMake a partir da tzdata. Ordem: strcmp. */\n@ALGEDI_TZ_NAMES_C@\n" @ONLY)

add_library(time_tz STATIC src/time/tz_resolve.c)
target_include_directories(time_tz PUBLIC src/time)
target_include_directories(time_tz PRIVATE ${CMAKE_BINARY_DIR}/generated/time)
target_compile_definitions(time_tz PRIVATE ALGEDI_TZ_VERSION="${ALGEDI_TZ_VERSION}")
target_link_libraries(time_tz PUBLIC tzcode m)
algedi_project_target(time_tz)

# --- Testes ------------------------------------------------------------------

if(BUILD_TESTING)
  add_executable(test_smoke tests/unit/test_smoke.c)
  target_link_libraries(test_smoke PRIVATE astro_core unity)
  algedi_project_target(test_smoke)
  add_test(NAME test_smoke COMMAND test_smoke)

  add_executable(test_astro_core tests/unit/test_astro_core.c)
  target_link_libraries(test_astro_core PRIVATE astro_core unity)
  target_compile_definitions(test_astro_core PRIVATE
    ALGEDI_TEST_EPHE_DIR="${CMAKE_SOURCE_DIR}/ephe")
  algedi_project_target(test_astro_core)
  add_test(NAME test_astro_core COMMAND test_astro_core)

  add_executable(test_dignities tests/unit/test_dignities.c)
  target_link_libraries(test_dignities PRIVATE astro_core unity)
  algedi_project_target(test_dignities)
  add_test(NAME test_dignities COMMAND test_dignities)

  add_executable(test_aspects_parts_stars tests/unit/test_aspects_parts_stars.c)
  target_link_libraries(test_aspects_parts_stars PRIVATE astro_core unity)
  target_compile_definitions(test_aspects_parts_stars PRIVATE
    ALGEDI_TEST_EPHE_DIR="${CMAKE_SOURCE_DIR}/ephe")
  algedi_project_target(test_aspects_parts_stars)
  add_test(NAME test_aspects_parts_stars COMMAND test_aspects_parts_stars)

  add_executable(test_geo tests/unit/test_geo.c)
  target_link_libraries(test_geo PRIVATE geonames_import geo_repo unity)
  target_compile_definitions(test_geo PRIVATE
    ALGEDI_TEST_FIXTURES="${CMAKE_SOURCE_DIR}/tests/fixtures"
    ALGEDI_TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}")
  algedi_project_target(test_geo)
  add_test(NAME test_geo COMMAND test_geo)

  add_executable(test_time tests/unit/test_time.c)
  target_link_libraries(test_time PRIVATE time_tz unity)
  target_compile_definitions(test_time PRIVATE ALGEDI_TEST_ZONEINFO="${ALGEDI_ZONEINFO_DIR}")
  add_dependencies(test_time zoneinfo)
  algedi_project_target(test_time)
  add_test(NAME test_time COMMAND test_time)

  add_executable(test_server tests/unit/test_server.c)
  target_link_libraries(test_server PRIVATE app_config http_server unity)
  target_compile_definitions(test_server PRIVATE
    ALGEDI_TEST_ROOT="${CMAKE_SOURCE_DIR}"
    ALGEDI_TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}")
  algedi_project_target(test_server)
  add_test(NAME test_server COMMAND test_server)

  add_executable(test_db tests/unit/test_db.c)
  target_link_libraries(test_db PRIVATE db unity PkgConfig::SODIUM)
  target_compile_definitions(test_db PRIVATE ALGEDI_TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}")
  algedi_project_target(test_db)
  add_test(NAME test_db COMMAND test_db)

  add_executable(test_auth tests/unit/test_auth.c)
  target_link_libraries(test_auth PRIVATE auth unity)
  algedi_project_target(test_auth)
  add_test(NAME test_auth COMMAND test_auth)

  add_executable(test_api tests/unit/test_api.c)
  target_link_libraries(test_api PRIVATE api geonames_import unity PkgConfig::SODIUM)
  target_compile_definitions(test_api PRIVATE
    ALGEDI_TEST_ROOT="${CMAKE_SOURCE_DIR}"
    ALGEDI_TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}")
  add_dependencies(test_api zoneinfo)
  algedi_project_target(test_api)
  add_test(NAME test_api COMMAND test_api)

  # Testes do front-end (node:test, sem dependências); só se houver Node.
  find_program(ALGEDI_NODE node)
  if(ALGEDI_NODE)
    add_test(NAME test_web COMMAND ${ALGEDI_NODE} --test ${CMAKE_SOURCE_DIR}/tests/web/geometry.test.mjs ${CMAKE_SOURCE_DIR}/tests/web/format.test.mjs
                           ${CMAKE_SOURCE_DIR}/tests/web/router.test.mjs
                           ${CMAKE_SOURCE_DIR}/tests/web/export.test.mjs)
  else()
    message(STATUS "Node não encontrado: testes de tests/web/ desligados")
  endif()
endif()

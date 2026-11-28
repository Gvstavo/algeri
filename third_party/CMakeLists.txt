# Alvos das dependências vendorizadas.
#
# Este arquivo é do Algedi (não de terceiros): ele só descreve como compilar
# o código de terceiros, que nunca é modificado. Cada biblioteca vira uma
# biblioteca estática com avisos silenciados e headers exportados como SYSTEM.

find_package(Threads REQUIRED)
find_library(ALGEDI_MATH_LIBRARY m)
if(NOT ALGEDI_MATH_LIBRARY)
  set(ALGEDI_MATH_LIBRARY "")
endif()

set(TP ${CMAKE_CURRENT_SOURCE_DIR})

# --- Swiss Ephemeris ---------------------------------------------------------
# Fontes: lista SWEOBJ do Makefile oficial.

add_library(swisseph STATIC
  ${TP}/swisseph/swedate.c
  ${TP}/swisseph/swehouse.c
  ${TP}/swisseph/swejpl.c
  ${TP}/swisseph/swemmoon.c
  ${TP}/swisseph/swemplan.c
  ${TP}/swisseph/sweph.c
  ${TP}/swisseph/swephlib.c
  ${TP}/swisseph/swecl.c
  ${TP}/swisseph/swehel.c
)
target_include_directories(swisseph SYSTEM PUBLIC ${TP}/swisseph)
# O próprio sweph.c recomenda _GNU_SOURCE (usa dladdr()).
# Sem -ldl: o único símbolo dl* usado é dladdr(), que está na libc desde a
# glibc 2.34 (também está na libc da musl).
# TLSOFF: sem ele o estado da biblioteca (caminho das efemérides, arquivos,
# caches) seria por thread (__thread), e o caminho definido na partida não
# chegaria às threads do servidor. Com TLSOFF o estado é global e o
# ephem_adapter o protege com um mutex.
target_compile_definitions(swisseph PRIVATE _GNU_SOURCE TLSOFF)
target_link_libraries(swisseph PUBLIC ${ALGEDI_MATH_LIBRARY})
algedi_third_party_target(swisseph)

# --- SQLite ------------------------------------------------------------------

add_library(sqlite3 STATIC ${TP}/sqlite/sqlite3.c)
target_include_directories(sqlite3 SYSTEM PUBLIC ${TP}/sqlite)
target_compile_definitions(sqlite3 PRIVATE
  SQLITE_THREADSAFE=2          # multi-thread: uma conexão por thread
  SQLITE_ENABLE_FTS5
  SQLITE_OMIT_DEPRECATED
  SQLITE_DQS=0                 # aspas duplas só para identificadores
  SQLITE_DEFAULT_FOREIGN_KEYS=1
  SQLITE_OMIT_LOAD_EXTENSION   # sem extensões carregáveis (e sem libdl)
)
target_link_libraries(sqlite3 PUBLIC Threads::Threads ${ALGEDI_MATH_LIBRARY})
algedi_third_party_target(sqlite3)

# --- cJSON -------------------------------------------------------------------

add_library(cjson STATIC ${TP}/cjson/cJSON.c)
target_include_directories(cjson SYSTEM PUBLIC ${TP}/cjson)
target_link_libraries(cjson PUBLIC ${ALGEDI_MATH_LIBRARY})
algedi_third_party_target(cjson)

# --- CivetWeb ----------------------------------------------------------------
# Lua (USE_LUA), Duktape (USE_DUKTAPE), WebSocket (USE_WEBSOCKET), HTTP/2
# (USE_HTTP2) e zlib (USE_ZLIB) são opt-in no civetweb.c 1.16: ficam
# desligados simplesmente por não serem definidos.

add_library(civetweb STATIC ${TP}/civetweb/civetweb.c)
target_include_directories(civetweb SYSTEM PUBLIC ${TP}/civetweb)
target_compile_definitions(civetweb PRIVATE NO_SSL NO_CGI)
# Sem -ldl: com NO_SSL o civetweb.c não usa nenhum símbolo dl*.
target_link_libraries(civetweb PUBLIC Threads::Threads)
algedi_third_party_target(civetweb)

# --- inih --------------------------------------------------------------------

add_library(inih STATIC ${TP}/inih/ini.c)
target_include_directories(inih SYSTEM PUBLIC ${TP}/inih)
algedi_third_party_target(inih)

# --- Unity (só testes) -------------------------------------------------------

if(BUILD_TESTING)
  add_library(unity STATIC ${TP}/unity/unity.c)
  target_include_directories(unity SYSTEM PUBLIC ${TP}/unity)
  # Asserções com double (desligadas por padrão na Unity).
  target_compile_definitions(unity PUBLIC UNITY_INCLUDE_DOUBLE)
  algedi_third_party_target(unity)
endif()

# --- tzcode ------------------------------------------------------------------
# Headers que o Makefile do tzcode gera (tzdir.h, version.h) são gerados aqui,
# dentro da pasta de build, nunca em third_party/.

file(STRINGS ${TP}/tzcode/version ALGEDI_TZ_VERSION LIMIT_COUNT 1)
set(ALGEDI_TZ_VERSION ${ALGEDI_TZ_VERSION} PARENT_SCOPE)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${TP}/tzcode/version)

set(TZ_GEN_DIR ${CMAKE_BINARY_DIR}/generated/tzcode)

# Equivalente à regra "tzdir.h" do Makefile. O localtime.c exige TZDIR para
# compilar, mas o código do Algedi NUNCA depende dele: o caminho passado ao
# tz_tzalloc() é sempre absoluto, montado com paths.zoneinfo + tz_id (e o
# tz_id só é aceito se estiver na lista de zonas válidas).
file(CONFIGURE OUTPUT ${TZ_GEN_DIR}/tzdir.h CONTENT [=[
#ifndef TZDEFAULT
# define TZDEFAULT "/etc/localtime" /* default zone */
#endif
#ifndef TZDIR
# define TZDIR "@ALGEDI_ZONEINFO_DIR@" /* TZif directory */
#endif
]=] @ONLY)

# Equivalente à regra "version.h" do Makefile (PACKAGE e BUGEMAIL de lá).
file(CONFIGURE OUTPUT ${TZ_GEN_DIR}/version.h CONTENT [=[
static char const PKGVERSION[]="(tzcode) ";
static char const TZVERSION[]="@ALGEDI_TZ_VERSION@";
static char const REPORT_BUGS_TO[]="tz@iana.org";
]=] @ONLY)

# Biblioteca: localtime.c com tzalloc/localtime_rz/mktime_z (NETBSD_INSPIRED,
# padrão 1 no private.h).
#
# Colisão com a glibc: RESERVE_STD_EXT_IDS=1 é o mecanismo oficial do
# private.h ("if your platform reserves standard identifiers with external
# linkage"). Ele liga a renomeação de time_tz: todos os símbolos externos
# recebem o prefixo tz_ (tz_localtime, tz_mktime, tz_tzset, tz_tzalloc,
# tz_localtime_rz, tz_mktime_z, tz_tzfree...), sem tocar na libc.
add_library(tzcode STATIC ${TP}/tzcode/localtime.c)
target_include_directories(tzcode SYSTEM PUBLIC ${TP}/tzcode)
target_include_directories(tzcode PRIVATE ${TZ_GEN_DIR})
target_compile_definitions(tzcode PRIVATE
  RESERVE_STD_EXT_IDS=1        # renomeia os símbolos para tz_*
  THREAD_SAFE=1                # o servidor é multithread
)
target_link_libraries(tzcode PUBLIC Threads::Threads)
algedi_third_party_target(tzcode)

# zic: programa à parte, usado só no build. Como o Makefile oficial
# (TZCOBJS = zic.o), não é ligado ao localtime.c nem precisa da renomeação.
add_executable(tz_zic ${TP}/tzcode/zic.c)
target_include_directories(tz_zic PRIVATE ${TP}/tzcode ${TZ_GEN_DIR})
algedi_third_party_target(tz_zic)

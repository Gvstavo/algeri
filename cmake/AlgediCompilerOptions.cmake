# Opções de compilação globais e dos alvos do projeto.
#
# - Sanitizers (ASan + UBSan) valem para todos os alvos, inclusive os de
#   terceiros: o ASan precisa ver todo o código ligado ao executável.
# - Endurecimento de Release (fortify, proteção de pilha, RELRO) também é
#   global.
# - Avisos rigorosos como erro só entram nos alvos do projeto, via
#   algedi_project_target().

include(CheckPIESupported)

# --- Sanitizers --------------------------------------------------------------

if(CMAKE_BUILD_TYPE STREQUAL "Debug")
  set(_algedi_sanitizers_default ON)
else()
  set(_algedi_sanitizers_default OFF)
endif()
option(ALGEDI_SANITIZERS "Compilar com AddressSanitizer e UndefinedBehaviorSanitizer"
       ${_algedi_sanitizers_default})

if(ALGEDI_SANITIZERS)
  # float-cast-overflow não faz parte de -fsanitize=undefined no GCC.
  set(_algedi_san_list address,undefined,float-cast-overflow)
  add_compile_options(-fsanitize=${_algedi_san_list} -fno-omit-frame-pointer)
  add_link_options(-fsanitize=${_algedi_san_list})
endif()

# --- PIE ---------------------------------------------------------------------

check_pie_supported(OUTPUT_VARIABLE _algedi_pie_msg LANGUAGES C)
if(NOT CMAKE_C_LINK_PIE_SUPPORTED)
  message(WARNING "O ligador não suporta PIE: ${_algedi_pie_msg}")
endif()
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# --- Release -----------------------------------------------------------------

# -O2 em vez do -O3 padrão do CMake.
set(CMAKE_C_FLAGS_RELEASE "-O2 -DNDEBUG" CACHE STRING
    "Flags do compilador C no build Release" FORCE)

add_compile_options(
  "$<$<CONFIG:Release>:-U_FORTIFY_SOURCE;-D_FORTIFY_SOURCE=3>"
  "$<$<CONFIG:Release>:-fstack-protector-strong>"
)
add_link_options(
  "$<$<CONFIG:Release>:LINKER:-z,relro,-z,now>"
)

# --- Avisos do projeto -------------------------------------------------------

set(ALGEDI_WARNING_FLAGS
  -Wall
  -Wextra
  -Wpedantic
  -Werror
  -Wshadow
  -Wformat=2
  -Wundef
  -Wcast-align
  -Wwrite-strings
  -Wstrict-prototypes
  -Wmissing-prototypes
  -Wold-style-definition
  -Wvla
)

# Aplica as regras do projeto a um alvo nosso: avisos rigorosos como erro e a
# versão do Algedi disponível como ALGEDI_VERSION.
function(algedi_project_target target)
  target_compile_options(${target} PRIVATE ${ALGEDI_WARNING_FLAGS})
  target_compile_definitions(${target} PRIVATE ALGEDI_VERSION="${PROJECT_VERSION}")
endfunction()

# Silencia os avisos de um alvo de terceiros. Os headers desses alvos são
# exportados como SYSTEM, para não gerarem avisos no nosso código.
function(algedi_third_party_target target)
  target_compile_options(${target} PRIVATE -w)
endfunction()

/* astro_server: esqueleto. Por enquanto só imprime a versão. */
#include <stdio.h>

#include <sodium.h>

#include "astro_core.h"
#include "cJSON.h"
#include "civetweb.h"
#include "sqlite3.h"

int main(void)
{
    printf("astro_server %s (astro_core %s, SQLite %s, cJSON %s, CivetWeb %s, libsodium %s)\n",
           ALGEDI_VERSION, astro_core_version(), sqlite3_libversion(),
           cJSON_Version(), mg_version(), sodium_version_string());
    return 0;
}

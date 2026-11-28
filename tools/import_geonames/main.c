/* import_geonames: esqueleto. Por enquanto só imprime a versão. */
#include <stdio.h>

#include "sqlite3.h"

int main(void)
{
    printf("import_geonames %s (SQLite %s)\n", ALGEDI_VERSION, sqlite3_libversion());
    return 0;
}

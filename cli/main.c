/* astro_cli: esqueleto. Por enquanto só imprime a versão. */
#include <stdio.h>

#include "astro_core.h"
#include "cJSON.h"

int main(void)
{
    printf("astro_cli %s (astro_core %s, cJSON %s)\n",
           ALGEDI_VERSION, astro_core_version(), cJSON_Version());
    return 0;
}

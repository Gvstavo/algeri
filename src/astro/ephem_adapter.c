#include "ephem_adapter.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <threads.h>

#include "swephexp.h"

/* Efeméride exigida: arquivos da Swiss Ephemeris, com velocidade. */
#define EPHEM_FLAGS (SEFLG_SWIEPH | SEFLG_SPEED)

/* J2000.0, usado na sondagem dos arquivos. */
#define PROBE_JD 2451545.0

_Static_assert(EPHEM_PATH_MAX == AS_MAXCH - 1 - 13,
               "EPHEM_PATH_MAX deve acompanhar o limite de swe_set_ephe_path");

/* Código SE_* de cada EphemBody. */
static const int body_codes[EPHEM_BODY_COUNT] = {
    SE_SUN, SE_MOON, SE_MERCURY, SE_VENUS, SE_MARS, SE_JUPITER, SE_SATURN,
    SE_TRUE_NODE, SE_MEAN_NODE,
};

static once_flag mutex_once = ONCE_FLAG_INIT;
static mtx_t ephem_mutex;
static bool mutex_ok;
static bool initialized; /* protegido por ephem_mutex */

static void create_mutex(void)
{
    mutex_ok = (mtx_init(&ephem_mutex, mtx_plain) == thrd_success);
}

/* Garante o mutex criado; call_once também sincroniza a leitura de mutex_ok. */
static bool ensure_mutex(void)
{
    call_once(&mutex_once, create_mutex);
    return mutex_ok;
}

void ephem_set_error(char *err, size_t err_len, const char *message)
{
    if (err && err_len > 0) {
        snprintf(err, err_len, "%s", message);
    }
}

double ephem_julday(int year, int month, int day, double hour_ut)
{
    return swe_julday(year, month, day, hour_ut, SE_GREG_CAL);
}

/* Cálculo bruto; o chamador já detém o mutex. */
static bool calc_locked(double jd_ut, int body, double xx[6], char *err, size_t err_len)
{
    char serr[AS_MAXCH] = "";
    int32 ret = swe_calc_ut(jd_ut, body, EPHEM_FLAGS, xx, serr);

    if (ret < 0) {
        if (err && err_len > 0) {
            snprintf(err, err_len, "Swiss Ephemeris: %.200s", serr);
        }
        return false;
    }
    /* Sem os arquivos .se1 a biblioteca cai para Moshier sem falhar. */
    if (!(ret & SEFLG_SWIEPH)) {
        ephem_set_error(err, err_len,
                        "arquivos de efeméride não encontrados ou fora do período coberto");
        return false;
    }
    return true;
}

/* Motivo pelo qual o caminho é recusado, ou NULL se ele é aceitável. */
static const char *path_problem(const char *ephe_path)
{
    if (ephe_path == NULL || ephe_path[0] != '/') {
        return "a pasta das efemérides deve ser um caminho absoluto";
    }
    if (strlen(ephe_path) > EPHEM_PATH_MAX) {
        return "caminho da pasta das efemérides longo demais";
    }
    if (strpbrk(ephe_path, ":;") != NULL) {
        return "a pasta das efemérides deve ser uma só (sem ':' nem ';')";
    }
    const char *env = getenv("SE_EPHE_PATH");
    if (env != NULL && env[0] != '\0') {
        return "a variável de ambiente SE_EPHE_PATH está definida e anularia a configuração";
    }
    return NULL;
}

bool ephem_init(const char *ephe_path, char *err, size_t err_len)
{
    if (!ensure_mutex()) {
        ephem_set_error(err, err_len, "não foi possível criar o mutex das efemérides");
        return false;
    }

    const char *problem = path_problem(ephe_path);
    double xx[6];

    mtx_lock(&ephem_mutex);
    if (problem != NULL) {
        ephem_set_error(err, err_len, problem);
        initialized = false;
    } else {
        /* swe_close() libera também o catálogo de estrelas fixas, que o
           swe_set_ephe_path() manteria da inicialização anterior. */
        swe_close();
        swe_set_ephe_path(ephe_path);
        initialized = calc_locked(PROBE_JD, SE_SUN, xx, err, err_len) &&
                      calc_locked(PROBE_JD, SE_MOON, xx, err, err_len);
    }
    if (!initialized) {
        swe_close();
    }
    bool ok = initialized;
    mtx_unlock(&ephem_mutex);
    return ok;
}

void ephem_shutdown(void)
{
    if (!ensure_mutex()) {
        return;
    }
    mtx_lock(&ephem_mutex);
    swe_close();
    initialized = false;
    mtx_unlock(&ephem_mutex);
}

bool ephem_acquire(void)
{
    if (!ensure_mutex()) {
        return false;
    }
    mtx_lock(&ephem_mutex);
    if (!initialized) {
        mtx_unlock(&ephem_mutex);
        return false;
    }
    return true;
}

void ephem_release(void)
{
    mtx_unlock(&ephem_mutex);
}

bool ephem_calc_body(double jd_ut, EphemBody body, double xx[6], char *err, size_t err_len)
{
    if ((unsigned)body >= EPHEM_BODY_COUNT) {
        ephem_set_error(err, err_len, "corpo inválido");
        return false;
    }
    return calc_locked(jd_ut, body_codes[body], xx, err, err_len);
}

/* Monta ",<designação>" (busca pela designação de Bayer). A biblioteca
   escreve o nome completo de volta, por isso o buffer é grande. */
static bool star_query(const char *nomenclature, char star[SE_MAX_STNAME * 2 + 1], char *err,
                       size_t err_len)
{
    if (nomenclature == NULL || strlen(nomenclature) + 2 > SE_MAX_STNAME) {
        ephem_set_error(err, err_len, "designação de estrela inválida");
        return false;
    }
    snprintf(star, SE_MAX_STNAME * 2 + 1, ",%s", nomenclature);
    return true;
}

bool ephem_fixed_star(double jd_ut, const char *nomenclature, double xx[6], char *err,
                      size_t err_len)
{
    char star[SE_MAX_STNAME * 2 + 1];
    char serr[AS_MAXCH] = "";

    if (!star_query(nomenclature, star, err, err_len)) {
        return false;
    }
    if (swe_fixstar2_ut(star, jd_ut, SEFLG_SWIEPH, xx, serr) < 0) {
        if (err && err_len > 0) {
            snprintf(err, err_len, "estrela %.40s: %.180s", nomenclature, serr);
        }
        return false;
    }
    return true;
}

bool ephem_fixed_star_magnitude(const char *nomenclature, double *magnitude, char *err,
                                size_t err_len)
{
    char star[SE_MAX_STNAME * 2 + 1];
    char serr[AS_MAXCH] = "";

    if (!star_query(nomenclature, star, err, err_len)) {
        return false;
    }
    if (swe_fixstar2_mag(star, magnitude, serr) < 0) {
        if (err && err_len > 0) {
            snprintf(err, err_len, "magnitude de %.40s: %.180s", nomenclature, serr);
        }
        return false;
    }
    return true;
}

bool ephem_houses(double jd_ut, double lat, double lon, char hsys,
                  double cusps[13], double ascmc[10], char *err, size_t err_len)
{
    char serr[AS_MAXCH] = "";
    int ret = swe_houses_ex2(jd_ut, 0, lat, lon, hsys, cusps, ascmc, NULL, NULL, serr);

    if (ret != OK) {
        if (err && err_len > 0) {
            snprintf(err, err_len, "casas '%c' indisponíveis: %.200s", hsys, serr);
        }
        return false;
    }
    return true;
}

static char version_buf[AS_MAXCH];
static once_flag version_once = ONCE_FLAG_INIT;

static void fill_version(void)
{
    swe_version(version_buf); /* só copia a constante: não toca o estado global */
}

const char *ephem_version(void)
{
    call_once(&version_once, fill_version);
    return version_buf;
}

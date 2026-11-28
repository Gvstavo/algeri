/*
 * astro_core: núcleo puro de cálculo do mapa.
 *
 * Sem HTTP, SQLite ou autenticação. Recebe o instante em UT (dia juliano),
 * a posição geográfica e as opções, e devolve um ChartResult. O acesso à
 * Swiss Ephemeris (estado global) passa pelo ephem_adapter, sob mutex.
 */
#ifndef ALGEDI_ASTRO_CORE_H
#define ALGEDI_ASTRO_CORE_H

#include <stdbool.h>
#include <stddef.h>

/* Tamanho recomendado para o buffer de mensagem de erro. */
#define ASTRO_ERR_LEN 256

/*
 * Intervalo aceito, em UT: 1800-01-02 0h (inclusive) a 2400-01-01 0h
 * (exclusive). Os arquivos sepl_18/semo_18 começam em 1800-01-01, mas o
 * cálculo (nodo verdadeiro, velocidades) precisa de margem antes do instante.
 */
#define ASTRO_JD_MIN 2378497.5
#define ASTRO_JD_MAX 2597641.5

typedef enum {
    ASTRO_OK = 0,
    ASTRO_ERR_NOT_INITIALIZED,
    ASTRO_ERR_INVALID_INPUT,
    ASTRO_ERR_EPHEMERIS,
} AstroStatus;

/* Os 7 corpos clássicos, na mesma ordem dos códigos SE_* da Swiss Ephemeris. */
typedef enum {
    PLANET_NONE = -1,
    PLANET_SUN,
    PLANET_MOON,
    PLANET_MERCURY,
    PLANET_VENUS,
    PLANET_MARS,
    PLANET_JUPITER,
    PLANET_SATURN,
    PLANET_COUNT
} Planet;

/* Verdadeiro se p é um dos 7 planetas (índice válido em arrays [PLANET_COUNT]). */
static inline bool planet_is_valid(Planet p)
{
    return p >= 0 && p < PLANET_COUNT;
}

typedef enum {
    NODE_TRUE, /* padrão */
    NODE_MEAN,
} NodeType;

typedef enum {
    HOUSES_PLACIDUS,
    HOUSES_EQUAL, /* Casas Iguais a partir do Ascendente (fallback polar) */
} HouseSystem;

/* Avisos devolvidos em ChartResult.warnings (máscara de bits). */
enum {
    /* Placidus não existe nesta latitude; foram usadas Casas Iguais. */
    CHART_WARN_PLACIDUS_FALLBACK = 1u << 0,
};

typedef struct {
    double jd_ut;     /* dia juliano em UT */
    double latitude;  /* graus, norte positivo, [-90, 90] */
    double longitude; /* graus, leste positivo, [-180, 180] */
    NodeType node_type;
} ChartInput;

typedef struct {
    double longitude; /* longitude eclíptica tropical, [0, 360) */
    double latitude;  /* latitude eclíptica */
    double speed;     /* graus por dia, em longitude */
    bool retrograde;  /* speed < 0 */
} BodyPosition;

/* Senhores de cada dignidade no grau de um ponto (PLANET_NONE se não há). */
typedef struct {
    Planet domicile;
    Planet exaltation;
    Planet triplicity; /* regente da seita do mapa */
    Planet term;       /* termos egípcios */
    Planet face;       /* ordem caldeia */
    Planet decan;      /* regência por triplicidade (não pontua) */
} PointRulers;

/* Dignidade essencial de um planeta e pontuação de Lilly (decisão 0003). */
typedef struct {
    bool domicile;
    bool exaltation;
    bool triplicity;
    bool term;
    bool face;
    bool detriment;
    bool fall;
    bool peregrine; /* sem dignidade e sem debilidade */
    int score;
} EssentialDignity;

/* Almuten de um grau: planeta(s) com a maior soma de dignidades; empates juntos. */
typedef struct {
    Planet planets[PLANET_COUNT];
    int count;
    int score;
} Almuten;

typedef struct {
    BodyPosition planets[PLANET_COUNT];
    BodyPosition north_node;
    BodyPosition south_node; /* oposto ao norte */
    double cusps[12];        /* cusps[0] = casa 1 ... cusps[11] = casa 12 */
    double asc;
    double mc;
    HouseSystem house_system;
    bool diurnal;            /* seita: Sol acima do horizonte */
    unsigned warnings;       /* CHART_WARN_* */

    PointRulers planet_rulers[PLANET_COUNT];
    EssentialDignity dignities[PLANET_COUNT];
    PointRulers asc_rulers;
    PointRulers mc_rulers;
    Almuten almuten_asc;
    Almuten almuten_mc;
} ChartResult;

/* Versão do núcleo, como texto (ex.: "0.1.0"). Nunca devolve NULL. */
const char *astro_core_version(void);

/*
 * Inicializa o acesso às efemérides. ephe_path é o caminho absoluto da pasta
 * com sepl_18.se1, semo_18.se1 e sefstars.txt. Confere que os arquivos podem
 * ser lidos; recusa o caminho se a variável de ambiente SE_EPHE_PATH estiver
 * definida (ela teria prioridade). Chamar uma vez na partida.
 *
 * Mensagens em err são de diagnóstico (podem conter caminhos do servidor):
 * vão para o log, nunca para a resposta ao cliente.
 */
AstroStatus astro_init(const char *ephe_path, char *err, size_t err_len);

/* Libera os recursos da Swiss Ephemeris. Chamar no encerramento. */
void astro_shutdown(void);

/*
 * Calcula o mapa. Em caso de erro, devolve o status e escreve uma mensagem de
 * diagnóstico em err (se não for NULL), com até err_len bytes; *out fica
 * indefinido. Pode ser chamada de várias threads: o cálculo inteiro roda sob
 * o mutex das efemérides.
 */
AstroStatus astro_compute(const ChartInput *in, ChartResult *out, char *err, size_t err_len);

/*
 * Signo (0 = Áries ... 11 = Peixes) de uma longitude eclíptica qualquer.
 * Devolve -1 para valor não finito.
 */
int astro_sign_of(double longitude);

/* Normaliza um ângulo para [0, 360). */
double astro_normalize(double degrees);

/*
 * Dia juliano de uma data e hora em UT, no calendário gregoriano.
 * Não valida a data (use valores de calendário reais).
 */
double astro_julian_day(int year, int month, int day, double hour_ut);

#endif /* ALGEDI_ASTRO_CORE_H */

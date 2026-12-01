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

/* Partes (lotes). Fortuna e Espírito sempre; as demais são opcionais. */
typedef enum {
    PART_FORTUNE,
    PART_SPIRIT,
    PART_EROS,
    PART_NECESSITY,
    PART_COURAGE,
    PART_VICTORY,
    PART_NEMESIS,
    PART_COUNT
} Part;

#define PART_BIT(p) (1u << (p))
#define PARTS_DEFAULT (PART_BIT(PART_FORTUNE) | PART_BIT(PART_SPIRIT))
#define PARTS_OPTIONAL                                                                 \
    (PART_BIT(PART_EROS) | PART_BIT(PART_NECESSITY) | PART_BIT(PART_COURAGE) |        \
     PART_BIT(PART_VICTORY) | PART_BIT(PART_NEMESIS))

/* Moieties padrão (graus), na ordem do enum Planet. */
#define ASTRO_DEFAULT_MOIETIES {7.5, 6.0, 3.5, 3.5, 3.75, 4.5, 4.5}
/* Maior moiety aceita em ChartInput.moieties. */
#define ASTRO_MAX_MOIETY 15.0

typedef struct {
    double jd_ut;     /* dia juliano em UT */
    double latitude;  /* graus, norte positivo, [-90, 90] */
    double longitude; /* graus, leste positivo, [-180, 180] */
    NodeType node_type;
    unsigned optional_parts;  /* PART_BIT() das partes opcionais desejadas */
    bool custom_moieties;     /* false: usa ASTRO_DEFAULT_MOIETIES */
    double moieties[PLANET_COUNT]; /* se custom_moieties: valores em (0, ASTRO_MAX_MOIETY] */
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

typedef enum {
    ASPECT_CONJUNCTION, /* 0° */
    ASPECT_SEXTILE,     /* 60° */
    ASPECT_SQUARE,      /* 90° */
    ASPECT_TRINE,       /* 120° */
    ASPECT_OPPOSITION,  /* 180° */
    ASPECT_TYPE_COUNT
} AspectType;

typedef struct {
    Planet first;  /* first < second, na ordem do enum Planet */
    Planet second;
    AspectType type;
    double orb;    /* distância ao aspecto exato, em graus (>= 0) */
    bool applying; /* aplicativo (orbe diminuindo) ou separativo */
} Aspect;

/* Pontos que podem estar em conjunção com estrelas fixas. Os valores abaixo
   de PLANET_COUNT são os do enum Planet. */
typedef enum {
    CHART_POINT_ASC = PLANET_COUNT,
    CHART_POINT_MC,
    CHART_POINT_DSC,
    CHART_POINT_IC,
    CHART_POINT_NORTH_NODE,
    CHART_POINT_SOUTH_NODE,
    CHART_POINT_FORTUNE,
    CHART_POINT_COUNT
} ChartPoint;

/* Número de estrelas da lista curada (decisão 0004). */
#define ASTRO_STAR_COUNT 35
/* Máximo teórico: toda estrela sobre todo ponto. */
#define ASTRO_MAX_STAR_CONJUNCTIONS (ASTRO_STAR_COUNT * CHART_POINT_COUNT)
#define ASTRO_MAX_ASPECTS (PLANET_COUNT * (PLANET_COUNT - 1) / 2)

typedef struct {
    double longitude;
    double latitude;
    double magnitude;
} StarPosition;

typedef struct {
    int star;   /* índice na lista curada, 0..ASTRO_STAR_COUNT-1 */
    int point;  /* Planet (0..6) ou ChartPoint */
    double orb; /* graus */
} StarConjunction;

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
    int houses[PLANET_COUNT]; /* casa (1..12) de cada planeta, pelas cúspides */
    bool joys[PLANET_COUNT];  /* planeta na casa do seu júbilo (acidental, não pontua) */
    PointRulers asc_rulers;
    PointRulers mc_rulers;
    Almuten almuten_asc;
    Almuten almuten_mc;

    Aspect aspects[ASTRO_MAX_ASPECTS];
    int aspect_count;

    double parts[PART_COUNT];  /* longitude de cada parte calculada */
    unsigned parts_present;    /* PART_BIT() das partes em parts[] */
    PointRulers fortune_rulers;
    Almuten almuten_fortune;

    StarPosition stars[ASTRO_STAR_COUNT];
    StarConjunction star_conjunctions[ASTRO_MAX_STAR_CONJUNCTIONS];
    int star_conjunction_count;
} ChartResult;

/* Versão do núcleo, como texto (ex.: "0.1.0"). Nunca devolve NULL. */
const char *astro_core_version(void);

/* Versão da Swiss Ephemeris (ex.: "2.10.04"). */
const char *astro_ephemeris_version(void);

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

/* Metadados da lista curada de estrelas fixas (índice 0..ASTRO_STAR_COUNT-1).
   Devolvem NULL/false para índice inválido. */
const char *astro_star_name(int star);
bool astro_star_is_behenian(int star);
bool astro_star_is_royal(int star);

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

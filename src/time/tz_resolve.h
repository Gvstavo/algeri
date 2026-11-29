/*
 * tz_resolve: converte a hora civil do relógio (a da certidão) em UTC, usando
 * a tzdata da IANA compilada em zoneinfo/. Decisão 0006.
 *
 * Regras (CLAUDE.md, "Tempo e fuso"):
 * - o tz_id só é aceito se estiver na lista de zonas válidas, gerada da
 *   tzdata no build; o caminho passado ao tzcode é sempre absoluto;
 * - lacuna (início do horário de verão) e ambiguidade (fim) nunca são
 *   resolvidas sozinhas: sem fold escolhido, a função devolve as opções;
 * - antes da adoção da hora padrão (trecho "LMT" da zona), o offset é a LMT
 *   da longitude da cidade de nascimento.
 *
 * Reentrante: pode ser chamado de várias threads ao mesmo tempo.
 */
#ifndef ALGEDI_TZ_RESOLVE_H
#define ALGEDI_TZ_RESOLVE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define TZ_DIR_MAX 512
#define TZ_ID_MAX 64
#define TZ_ABBR_MAX 16
#define TZ_YEAR_MIN 1800
#define TZ_YEAR_MAX 2399
/* Maior offset manual aceito, em segundos (±18 h). */
#define TZ_MANUAL_OFFSET_MAX (18 * 3600)

typedef enum {
    TZ_OK = 0,
    TZ_ERR_INVALID_INPUT,  /* data, hora, longitude, modo ou fold inválidos */
    TZ_ERR_UNKNOWN_ZONE,   /* tz_id fora da lista de zonas válidas */
    TZ_ERR_ZONEINFO,       /* arquivo da zona ausente ou ilegível */
    TZ_ERR_NOT_AVAILABLE,  /* modo forçado sem opção possível nessa data */
} TzStatus;

typedef enum {
    TZ_MODE_AUTO = 0,   /* tzdata (ou LMT antes da hora padrão) */
    TZ_MODE_DST,        /* forçar horário de verão */
    TZ_MODE_STANDARD,   /* forçar hora padrão (sem verão) */
    TZ_MODE_LMT,        /* forçar LMT pela longitude */
    TZ_MODE_MANUAL,     /* offset digitado */
} TzMode;

typedef enum {
    TZ_SOURCE_TZDATA = 0,
    TZ_SOURCE_LMT,
    TZ_SOURCE_MANUAL,
} TzOffsetSource;

typedef enum {
    TZ_RESOLVED = 0,  /* um único instante: ver result */
    TZ_GAP,           /* hora inexistente (relógio adiantado): ver options */
    TZ_AMBIGUOUS,     /* hora repetida (relógio atrasado): ver options */
} TzOutcome;

typedef struct {
    int year, month, day;     /* data civil local */
    int hour, minute, second; /* hora civil local */
    const char *tz_id;        /* zona IANA (ignorada no modo MANUAL) */
    double longitude;         /* graus, leste positivo (para a LMT) */
    TzMode mode;
    int fold;                 /* -1: não escolhido; 0 ou 1: índice da opção */
    int manual_offset_sec;    /* só no modo MANUAL; leste positivo */
} TzInput;

typedef struct {
    int64_t utc_unix;        /* instante em segundos Unix (UTC) */
    int offset_sec;          /* local − UTC */
    bool is_dst;
    TzOffsetSource source;
    char abbr[TZ_ABBR_MAX];  /* abreviação da tzdata ("-03", "BRST"...); "LMT" ou "" */
} TzOption;

typedef struct {
    TzOutcome outcome;
    bool has_result;      /* result válido (sempre em TZ_RESOLVED; em lacuna
                             ou ambiguidade, só com fold escolhido) */
    TzOption result;
    int option_count;     /* 1 se resolvido pela tzdata; 2 em lacuna ou ambiguidade;
                             0 em LMT, MANUAL ou modo forçado fora da data */
    TzOption options[2];  /* em ordem: offset de antes, offset de depois */
} TzResolution;

typedef struct {
    char zoneinfo_dir[TZ_DIR_MAX]; /* absoluto, sem '/' final */
} TzContext;

/* Configura o diretório zoneinfo (absoluto). err recebe o motivo da falha
   (diagnóstico interno: pode conter caminhos, não mostrar ao cliente). */
TzStatus tz_context_init(TzContext *ctx, const char *zoneinfo_dir, char *err, size_t err_len);

/* Verdadeiro se tz_id está na lista de zonas válidas da tzdata vendorizada. */
bool tz_id_is_valid(const char *tz_id);

/* Versão da tzdata vendorizada (ex.: "2025b"). */
const char *tz_data_version(void);

/*
 * Resolve a hora civil. Com outcome TZ_GAP ou TZ_AMBIGUOUS e fold == -1, o
 * chamador deve perguntar ao usuário e chamar de novo com fold 0 ou 1; com
 * fold escolhido, options[fold] é copiada para result (o outcome continua
 * indicando a lacuna ou a ambiguidade, para registro).
 *
 * Modos forçados: DST e STANDARD escolhem, entre as opções da data, a que
 * tem (ou não) horário de verão; se a zona não tem essa opção na data, usam o
 * offset correspondente mais próximo em até um ano (TZ_ERR_NOT_AVAILABLE se
 * não houver). LMT e MANUAL ignoram a tzdata.
 */
TzStatus tz_resolve(const TzContext *ctx, const TzInput *in, TzResolution *out);

/* Hora civil de in (data e hora, sem fuso) em segundos desde 1970-01-01
   00:00, como se fosse UTC; o instante é isso menos o offset. */
int64_t tz_local_seconds(const TzInput *in);

/* Dia juliano (UT) de um instante Unix. */
double tz_unix_to_jd(int64_t utc_unix);

#endif /* ALGEDI_TZ_RESOLVE_H */

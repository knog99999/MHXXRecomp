// Solo Hub HP from the player's unmodified MHXX 1.5.1 quest files. A local solo_balance.tsv,
// when present and valid, supplies final Hub factors instead (including any difficulty adjustment).
#include "solo_balance.h"
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <math.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#include "../arcmerge.h"
#include "../config.h"
#include "../rt.h"

#define MAX_RULES 8192
#define MAX_QUESTS 4096
#define HP_ROWS 141
#define DEFAULT_RATIO .732  // Estimate when the rank is unknown or has no comparable single hunts

// Sorted by quest and species. (quest,0) is that quest's fallback and (0,0) the global fallback.
typedef struct { uint32_t quest, species; double scale; } Rule;
static Rule rules[MAX_RULES];
static size_t rule_count;
static bool custom;

static int compare_rule(const void *a, const void *b) {
    const Rule *l = a, *r = b;
    if (l->quest != r->quest) return l->quest < r->quest ? -1 : 1;
    return (int)l->species - (int)r->species;
}

static bool parse_rule(char *line, Rule *out) {
    char *end;
    errno = 0;
    if (!isdigit((unsigned char)*line)) return false;
    unsigned long q = strtoul(line, &end, 10);
    if (errno || q > UINT32_MAX || !isspace((unsigned char)*end)) return false;
    char *p = end + strspn(end, " \t");
    if (!isdigit((unsigned char)*p)) return false;
    unsigned long species = strtoul(p, &end, 10);
    if (errno || species >= 0x1000 || !isspace((unsigned char)*end)) return false;
    float scale = strtof(end, &end);
    if (!(scale >= HP_SCALE_MIN && scale <= 1.f) || end[strspn(end, " \t\r\n")]) return false;
    *out = (Rule){(uint32_t)q, (uint32_t)species, scale};
    return true;
}

static size_t load_custom(FILE *f) {
    char line[160];
    size_t n = 0, number = 0;
    while (fgets(line, sizeof line, f)) {
        ++number;
        char *p = line + strspn(line, " \t\r\n");
        if (!*p || *p == '#') continue;
        Rule r;
        if ((!strchr(line, '\n') && !feof(f)) || n == MAX_RULES || !parse_rule(p, &r) ||
            (n ? !r.quest || compare_rule(&rules[n - 1], &r) >= 0 : r.quest || r.species)) {
            LOG("[hpscale] invalid solo_balance.tsv line %zu, ignoring the whole table\n", number);
            return 0;
        }
        rules[n++] = r;
    }
    return ferror(f) ? 0 : n;
}

typedef struct {
    uint32_t id;
    uint16_t species[5];
    uint8_t rank;
    double hp;     // Nonzero only for ordinary single-target hunts and captures
    double ratio;  // Village median / Hub HP when a direct comparison exists
} Quest;

static uint16_t u16(const uint8_t *p) { return p[0] | p[1] << 8; }

// Packed questData records differ from the game's aligned, in-memory quest structure.
static bool read_quest(Quest *q, const char *path, uint32_t id, const double *hp) {
    uint8_t data[249];
    char member[64];
    snprintf(member, sizeof member, "quest\\questData\\questData_%07u", id);
    if (!arc_read_fixed(path, member, 0x1bbfd18e, data, sizeof data)) return false;
    uint32_t stored_id;
    memcpy(&stored_id, data + 12, 4);
    if (stored_id != id) return false;
    *q = (Quest){.id = id, .rank = data[46]};
    for (int i = 0; i < 5; ++i) q->species[i] = u16(data + 100 + i * 13);
    // Only the regular Village/Hub lists can be references. Exclude multi-target and Hyper quests.
    bool regular = (id >= 100 && id < 1100) || (id >= 10100 && id < 11500);
    if (regular && (q->rank == 1 || q->rank == 2 || q->rank == 4) &&
        (data[31] == 1 || data[31] == 2) && data[34] == 1 && q->species[0] &&
        u16(data + 32) == q->species[0] && !q->species[1] && !data[103] && data[105] < HP_ROWS && data[105])
        q->hp = hp[data[105]];
    return true;
}

static size_t read_quests(Quest *quests) {
    char path[1400], dir[1300];
    uint8_t table[16 + HP_ROWS * 32];
    if (snprintf(dir, sizeof dir, "%s/romfs/nativeNX/arc", g_game_dir) >= (int)sizeof dir) return 0;
    snprintf(path, sizeof path, "%s/resident.arc", dir);
    if (!arc_read_fixed(path, "enemy\\resident\\em_nando_tbl", 0x630ed7bb, table, sizeof table) ||
        memcmp(table, "NAN", 4) || u16(table + 8) != HP_ROWS) return 0;
    double hp[HP_ROWS];
    for (int i = 0; i < HP_ROWS; ++i) {
        float value;
        memcpy(&value, table + 16 + i * 32, 4);
        hp[i] = isfinite(value) && value > 0 ? round(value * 1000.) / 1000. : 0;
    }

    snprintf(path, sizeof path, "%s/quest", dir);
    DIR *d = opendir(path);
    if (!d) return 0;
    size_t n = 0;
    struct dirent *entry;
    while ((entry = readdir(d))) {
        const char *name = entry->d_name;
        if (*name != 'q' || strspn(name + 1, "0123456789") != 7 || strcmp(name + 8, ".arc")) continue;
        unsigned id = (unsigned)strtoul(name + 1, NULL, 10);
        snprintf(path, sizeof path, "%s/quest/%.12s", dir, name);
        if (n == MAX_QUESTS) { n = 0; break; }
        if (read_quest(&quests[n], path, id, hp)) ++n;
    }
    closedir(d);
    return n;
}

static int compare_double(const void *a, const void *b) {
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

static double median(double *values, size_t n) {
    if (!n) return 0;
    qsort(values, n, sizeof *values, compare_double);
    return (values[(n - 1) / 2] + values[n / 2]) / 2;
}

// Use the closest comparison available: the same single hunt, the species at that rank,
// the whole rank, then the global estimate. Multiply the quest's own HP so multi-target
// reductions and Hyper bonuses are preserved. Only the first pass contributes samples.
static size_t build_rules(Quest *quests, size_t count, double *values) {
    size_t matched = 0;
    for (size_t i = 0; i < count; ++i) {
        Quest *hub = &quests[i];
        if (!hub->hp || hub->id < 10000) continue;
        size_t n = 0;
        for (size_t j = 0; j < count; ++j) {
            const Quest *v = &quests[j];
            if (v->id < 10000 && v->hp && v->rank == hub->rank && v->species[0] == hub->species[0])
                values[n++] = v->hp;
        }
        double ratio = median(values, n) / hub->hp;
        if (ratio >= .05 && ratio <= 1) {
            hub->ratio = ratio;
            ++matched;
        }
    }
    if (!matched) return 0;
    double by_rank[256] = {0};
    size_t used = 0;
    rules[used++] = (Rule){0, 0, DEFAULT_RATIO};
    for (size_t i = 0; i < count; ++i) {
        const Quest *q = &quests[i];
        uint32_t group = q->id % 1000000 / 10000;
        if (!group || group == 10) continue;  // Village and Village Prowler
        if (!by_rank[q->rank]) {
            size_t n = 0;
            for (size_t j = 0; j < count; ++j)
                if (quests[j].rank == q->rank && quests[j].ratio) values[n++] = quests[j].ratio;
            by_rank[q->rank] = n ? median(values, n) : DEFAULT_RATIO;
        }
        bool added = false;
        for (int k = 0; k < 5; ++k) {
            unsigned species = q->species[k];
            if (!species || species >= 0x1000) continue;
            int first = 0;
            while (first < k && q->species[first] != species) ++first;
            if (first != k) continue;
            if (used + (added ? 1 : 2) > MAX_RULES) return 0;
            if (!added) rules[used++] = (Rule){q->id, 0, by_rank[q->rank]};
            added = true;
            double ratio = k == 0 ? q->ratio : 0;
            if (!ratio) {
                size_t n = 0;
                for (size_t j = 0; j < count; ++j) {
                    const Quest *ref = &quests[j];
                    if (ref->ratio && ref->rank == q->rank && ref->species[0] == species)
                        values[n++] = ref->ratio;
                }
                ratio = n ? median(values, n) : by_rank[q->rank];
            }
            rules[used++] = (Rule){q->id, species, ratio};
        }
    }
    qsort(rules, used, sizeof *rules, compare_rule);
    LOG("[hpscale] %zu solo rules from %zu quests, %zu matched single hunts\n", used, count, matched);
    return used;
}

static void load_rules(void) {
    FILE *f = fopen("solo_balance.tsv", "r");
    if (f) {
        rule_count = load_custom(f);
        fclose(f);
        if (rule_count) {
            custom = true;
            LOG("[hpscale] %zu solo rules loaded from solo_balance.tsv\n", rule_count);
            return;
        }
    }
    Quest *quests = calloc(MAX_QUESTS, sizeof *quests);
    double *values = malloc(MAX_QUESTS * sizeof *values);
    if (quests && values) rule_count = build_rules(quests, read_quests(quests), values);
    free(values);
    free(quests);
    if (!rule_count) LOG("[hpscale] no comparable quests, using the global solo estimate\n");
}

void solo_balance_init(void) {
    static pthread_once_t once = PTHREAD_ONCE_INIT;
    pthread_once(&once, load_rules);
}

float solo_hub_factor(uint32_t quest, uint32_t species, float village_hp) {
    solo_balance_init();  // Also covers enabling Solo Balance from F1 after startup
    Rule key = {quest, species, 0};
    const Rule *r = bsearch(&key, rules, rule_count, sizeof *rules, compare_rule);
    if (!r && species) {
        key.species = 0;
        r = bsearch(&key, rules, rule_count, sizeof *rules, compare_rule);
    }
    double scale = r ? r->scale : rule_count ? rules[0].scale : DEFAULT_RATIO;
    if (custom) return (float)scale;
    // Match the six decimal places of the legacy table, including the target adjustment.
    return (float)(round(scale * village_hp * 1e6) / 1e6);
}

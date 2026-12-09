#include "vanity.h"

#include <stdlib.h>
#include <string.h>

#include "urcrypt.h"

#include "mnemonym_english.h"
#include "vanity_rhyme_data.h"

/* Wordlist and derived tables */

static const char *const *_wordlist = NULL;
static bool _english = false;
static uint32_t _aq[VANITY_WORDLIST_LENGTH];

/* Alphanumeric Qabbala: digits are face value, a=10 .. z=35, and the
** value of a string is the sum of its character values.
*/
static uint32_t
_aq_value(const char *str)
{
  uint32_t sum = 0;
  for (const char *c = str; *c != '\0'; c++) {
    if (*c >= '0' && *c <= '9') {
      sum += (uint32_t)(*c - '0');
    } else if (*c >= 'a' && *c <= 'z') {
      sum += (uint32_t)(*c - 'a') + 10u;
    } else if (*c >= 'A' && *c <= 'Z') {
      sum += (uint32_t)(*c - 'A') + 10u;
    }
  }
  return sum;
}

void
vanity_init(const char *const *wordlist)
{
  _wordlist = wordlist;
  _english = true;
  for (size_t i = 0; i < VANITY_WORDLIST_LENGTH; i++) {
    _aq[i] = _aq_value(wordlist[i]);
    if (0 != strcmp(wordlist[i], mnemonym_english_wordlist[i])) {
      _english = false;
    }
  }
}

bool
vanity_wordlist_is_english(void)
{
  return _english;
}

int
vanity_lookup_word(const char *word)
{
  if (NULL == _wordlist) {
    return -1;
  }
  for (size_t i = 0; i < VANITY_WORDLIST_LENGTH; i++) {
    if (0 == strcmp(_wordlist[i], word)) {
      return (int)i;
    }
  }
  return -1;
}

const char *
vanity_word_text(uint16_t index)
{
  return _wordlist[index];
}

uint32_t
vanity_word_aq(uint16_t index)
{
  return _aq[index];
}

uint16_t
vanity_word_rhyme_class(uint16_t index)
{
  return vanity_rhyme_class_table[index];
}

/* Candidate nym
**
** A comet is 128 bits; its nym appends a 4-bit SHA-256 checksum and
** splits the 132 bits into twelve 11-bit wordlist indices, most
** significant first.  Words 0..10 are pure entropy and cheap to
** extract; word 11 contains the checksum, so it is resolved lazily to
** avoid hashing for filters that never look at the last word.
*/

struct vanity_nym {
  const uint8_t *comet;         /* atom order: LSB first */
  uint16_t idx[VANITY_MAX_WORDS];
  size_t len;                   /* printed word count */
  bool have_last;
};

/* Bit b (0..127) of the big-endian entropy, i.e. of the comet with its
** bytes reversed.
*/
static unsigned
_entropy_bit(const uint8_t *comet, size_t b)
{
  return (comet[15u - (b >> 3)] >> (7u - (b & 7u))) & 1u;
}

static void
_nym_load(vanity_nym *nym, const uint8_t comet[16])
{
  nym->comet = comet;
  nym->have_last = false;
  for (size_t i = 0; i < 11; i++) {
    unsigned index = 0;
    for (size_t j = 0; j < 11; j++) {
      index = (index << 1) | _entropy_bit(comet, i * 11 + j);
    }
    nym->idx[i] = (uint16_t)index;
  }
  size_t first = 0;
  while (first < 11 && 0 == nym->idx[first]) {
    first++;
  }
  nym->len = VANITY_MAX_WORDS - first;
}

static void
_nym_resolve_last(vanity_nym *nym)
{
  uint8_t entropy[16];
  uint8_t digest[32];

  if (nym->have_last) {
    return;
  }
  for (size_t i = 0; i < 16; i++) {
    entropy[i] = nym->comet[15 - i];
  }
  urcrypt_shay(entropy, 16, digest);

  unsigned index = 0;
  for (size_t j = 0; j < 7; j++) {
    index = (index << 1) | _entropy_bit(nym->comet, 121 + j);
  }
  index = (index << 4) | (digest[0] >> 4);
  nym->idx[11] = (uint16_t)index;
  nym->have_last = true;

  /* All-zero leading words can only extend through word 11 if it too is
  ** zero; only then does the printed length drop below one.
  */
  if ( (1 == nym->len) && (0 == nym->idx[11]) ) {
    nym->len = 0;
  }
}

size_t
vanity_nym_length(vanity_nym *nym)
{
  if (1 == nym->len) {
    _nym_resolve_last(nym);
  }
  return nym->len;
}

int
vanity_nym_word(vanity_nym *nym, int pos)
{
  size_t at;

  if (0 == pos) {
    return -1;
  }
  if (pos > 0) {
    size_t len = vanity_nym_length(nym);
    if ((size_t)pos > len) {
      return -1;
    }
    at = (VANITY_MAX_WORDS - len) + (size_t)(pos - 1);
  } else {
    if (pos < -(int)VANITY_MAX_WORDS) {
      return -1;
    }
    size_t back = (size_t)(-pos);       /* -1 => word 11 */
    if (back > vanity_nym_length(nym)) {
      return -1;
    }
    at = VANITY_MAX_WORDS - back;
  }
  if (11 == at) {
    _nym_resolve_last(nym);
  }
  return nym->idx[at];
}

/* Predicate registry */

#define VANITY_MAX_PREDICATES 64u

static const vanity_predicate *_registry[VANITY_MAX_PREDICATES];
static size_t _registry_len = 0;

void
vanity_register(const vanity_predicate *pred)
{
  if (_registry_len == VANITY_MAX_PREDICATES) {
    fprintf(stderr, "vanity: too many predicates registered\n");
    exit(EXIT_FAILURE);
  }
  /* Keep the registry sorted by name so help output is stable
  ** regardless of constructor order.
  */
  size_t at = _registry_len;
  while (at > 0 && strcmp(_registry[at - 1]->name, pred->name) > 0) {
    _registry[at] = _registry[at - 1];
    at--;
  }
  _registry[at] = pred;
  _registry_len++;
}

void
vanity_print_predicates(FILE *out)
{
  for (size_t i = 0; i < _registry_len; i++) {
    fprintf(out, "  %s\n", _registry[i]->usage);
  }
}

/* Filters */

typedef struct {
  const vanity_predicate *pred;
  void *conf;
} vanity_clause;

struct vanity_filter {
  vanity_clause clauses[VANITY_MAX_PREDICATES];
  size_t len;
};

vanity_filter *
vanity_filter_new(void)
{
  vanity_filter *fil = calloc(1, sizeof(*fil));
  if (NULL == fil) {
    fprintf(stderr, "vanity: out of memory\n");
    exit(EXIT_FAILURE);
  }
  return fil;
}

size_t
vanity_filter_count(const vanity_filter *fil)
{
  return fil->len;
}

bool
vanity_filter_add(vanity_filter *fil, const char *spec, char *err,
                  size_t err_len)
{
  if (fil->len == VANITY_MAX_PREDICATES) {
    snprintf(err, err_len, "too many predicates");
    return false;
  }

  const char *colon = strchr(spec, ':');
  size_t name_len = (NULL == colon) ? strlen(spec) : (size_t)(colon - spec);
  const char *args = (NULL == colon) ? "" : colon + 1;

  for (size_t i = 0; i < _registry_len; i++) {
    const vanity_predicate *pred = _registry[i];
    if (strlen(pred->name) == name_len &&
        0 == strncmp(pred->name, spec, name_len)) {
      void *conf = pred->parse(args, err, err_len);
      if (NULL == conf) {
        return false;
      }
      fil->clauses[fil->len].pred = pred;
      fil->clauses[fil->len].conf = conf;
      fil->len++;
      return true;
    }
  }
  snprintf(err, err_len, "unknown predicate '%.*s'", (int)name_len, spec);
  return false;
}

bool
vanity_filter_check(vanity_filter *fil, const uint8_t comet[16])
{
  vanity_nym nym;
  _nym_load(&nym, comet);
  for (size_t i = 0; i < fil->len; i++) {
    if (!fil->clauses[i].pred->check(fil->clauses[i].conf, &nym)) {
      return false;
    }
  }
  return true;
}

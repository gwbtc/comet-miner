/* word:N=WORD -- the word at printed position N is WORD.
**
** N is 1-based from the front of the nym, or negative to count from
** the back (-1 = last word).  This file doubles as the template for
** new predicates: define a config struct, a parse() that builds one
** from the SPEC text, a check() that tests a candidate nym, and
** register the predicate from a constructor.  Nothing else in the
** miner needs to change.
*/

#include "vanity.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
  int pos;
  uint16_t idx;
} word_conf;

static void *
_word_parse(const char *args, char *err, size_t err_len)
{
  char *end;
  long pos = strtol(args, &end, 10);

  if (end == args || '=' != *end || 0 == pos ||
      pos > (long)VANITY_MAX_WORDS || pos < -(long)VANITY_MAX_WORDS) {
    snprintf(err, err_len,
             "expected word:N=WORD with N in -12..12, N != 0");
    return NULL;
  }
  int idx = vanity_lookup_word(end + 1);
  if (idx < 0) {
    snprintf(err, err_len, "'%s' is not in the mnemonym wordlist", end + 1);
    return NULL;
  }
  word_conf *conf = malloc(sizeof(*conf));
  if (NULL == conf) {
    snprintf(err, err_len, "out of memory");
    return NULL;
  }
  conf->pos = (int)pos;
  conf->idx = (uint16_t)idx;
  return conf;
}

static bool
_word_check(const void *conf, vanity_nym *nym)
{
  const word_conf *c = conf;
  return vanity_nym_word(nym, c->pos) == (int)c->idx;
}

static const vanity_predicate _word_pred = {
  .name = "word",
  .usage = "word:N=WORD      word at position N (1-based; negative counts "
           "from the end) is WORD",
  .parse = _word_parse,
  .check = _word_check,
};

__attribute__((constructor)) static void
_word_register(void)
{
  vanity_register(&_word_pred);
}

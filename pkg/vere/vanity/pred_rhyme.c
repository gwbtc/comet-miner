/* rhyme:N,M[,...] -- the words at the given printed positions rhyme.
**
** Two words rhyme when they share a rhyme class in the table generated
** from the CMU pronouncing dictionary (tools/generate_rhyme_table.py):
** identical phonemes from the last stressed vowel onward.  The same
** word appearing at both positions satisfies the predicate.  The table
** only covers the English wordlist, so with any other list the
** predicate refuses to parse.
*/

#include "vanity.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
  size_t len;
  int pos[VANITY_MAX_WORDS];
} rhyme_conf;

static void *
_rhyme_parse(const char *args, char *err, size_t err_len)
{
  if (!vanity_wordlist_is_english()) {
    snprintf(err, err_len,
             "rhyme classes exist only for the English wordlist");
    return NULL;
  }
  rhyme_conf *conf = calloc(1, sizeof(*conf));
  if (NULL == conf) {
    snprintf(err, err_len, "out of memory");
    return NULL;
  }
  const char *cur = args;
  while (true) {
    char *end;
    long pos = strtol(cur, &end, 10);
    if (end == cur || 0 == pos ||
        pos > (long)VANITY_MAX_WORDS || pos < -(long)VANITY_MAX_WORDS) {
      snprintf(err, err_len,
               "expected rhyme:N,M[,...] with positions in -12..12, != 0");
      free(conf);
      return NULL;
    }
    if (conf->len == VANITY_MAX_WORDS) {
      snprintf(err, err_len, "too many positions (max 12)");
      free(conf);
      return NULL;
    }
    for (size_t i = 0; i < conf->len; i++) {
      if (conf->pos[i] == (int)pos) {
        snprintf(err, err_len, "position %ld repeated", pos);
        free(conf);
        return NULL;
      }
    }
    conf->pos[conf->len++] = (int)pos;
    if ('\0' == *end) {
      break;
    }
    if (',' != *end) {
      snprintf(err, err_len, "expected ',' between positions");
      free(conf);
      return NULL;
    }
    cur = end + 1;
  }
  if (conf->len < 2) {
    snprintf(err, err_len, "rhyme needs at least two positions");
    free(conf);
    return NULL;
  }
  return conf;
}

static bool
_rhyme_check(const void *conf, vanity_nym *nym)
{
  const rhyme_conf *c = conf;
  int first = vanity_nym_word(nym, c->pos[0]);
  if (first < 0) {
    return false;
  }
  uint16_t class = vanity_word_rhyme_class((uint16_t)first);
  for (size_t i = 1; i < c->len; i++) {
    int word = vanity_nym_word(nym, c->pos[i]);
    if (word < 0 || vanity_word_rhyme_class((uint16_t)word) != class) {
      return false;
    }
  }
  return true;
}

static const vanity_predicate _rhyme_pred = {
  .name = "rhyme",
  .usage = "rhyme:N,M[,...]  words at the given positions rhyme with each "
           "other",
  .parse = _rhyme_parse,
  .check = _rhyme_check,
};

__attribute__((constructor)) static void
_rhyme_register(void)
{
  vanity_register(&_rhyme_pred);
}

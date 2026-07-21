/* aq:VALUE[:N,M,...] -- the Alphanumeric Qabbala value of the selected
** words sums to VALUE.
**
** AQ maps characters to base-36 digit values (0-9 face value, a=10 ..
** z=35) and reads adjacency as addition, so a word's value is the sum
** of its letters and a nym's value is the sum of its words.  With no
** positions given, every printed word is summed; otherwise only the
** words at the listed positions (1-based; negative counts from the
** end) are, and each listed position must exist in the candidate nym.
*/

#include "vanity.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
  uint32_t target;
  size_t len;                   /* 0 => whole nym */
  int pos[VANITY_MAX_WORDS];
} aq_conf;

static void *
_aq_parse(const char *args, char *err, size_t err_len)
{
  char *end;
  unsigned long target = strtoul(args, &end, 10);

  if (end == args || ('\0' != *end && ':' != *end)) {
    snprintf(err, err_len, "expected aq:VALUE[:N,M,...]");
    return NULL;
  }
  aq_conf *conf = calloc(1, sizeof(*conf));
  if (NULL == conf) {
    snprintf(err, err_len, "out of memory");
    return NULL;
  }
  conf->target = (uint32_t)target;
  if (':' == *end) {
    const char *cur = end + 1;
    while (true) {
      long pos = strtol(cur, &end, 10);
      if (end == cur || 0 == pos ||
          pos > (long)VANITY_MAX_WORDS || pos < -(long)VANITY_MAX_WORDS) {
        snprintf(err, err_len,
                 "expected aq:VALUE:N,M,... with positions in -12..12, != 0");
        free(conf);
        return NULL;
      }
      if (conf->len == VANITY_MAX_WORDS) {
        snprintf(err, err_len, "too many positions (max 12)");
        free(conf);
        return NULL;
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
  }
  return conf;
}

static bool
_aq_check(const void *conf, vanity_nym *nym)
{
  const aq_conf *c = conf;
  uint32_t sum = 0;

  if (0 == c->len) {
    size_t words = vanity_nym_length(nym);
    for (size_t i = 1; i <= words; i++) {
      sum += vanity_word_aq((uint16_t)vanity_nym_word(nym, (int)i));
      if (sum > c->target) {
        return false;
      }
    }
  } else {
    for (size_t i = 0; i < c->len; i++) {
      int word = vanity_nym_word(nym, c->pos[i]);
      if (word < 0) {
        return false;
      }
      sum += vanity_word_aq((uint16_t)word);
      if (sum > c->target) {
        return false;
      }
    }
  }
  return sum == c->target;
}

static const vanity_predicate _aq_pred = {
  .name = "aq",
  .usage = "aq:VALUE[:N,M,...]  AQ (base-36 gematria) sum of the whole nym, "
           "or of the words at the given positions, equals VALUE",
  .parse = _aq_parse,
  .check = _aq_check,
};

__attribute__((constructor)) static void
_aq_register(void)
{
  vanity_register(&_aq_pred);
}

#ifndef VANITY_H
#define VANITY_H

/* Vanity-nym predicate filters for the comet miner.
**
** A "vanity predicate" is a named check against a candidate comet's
** mnemonym (e.g. "the last word is abyss").  Predicates are registered
** at startup and selected on the command line as SPEC strings of the
** form "name:args".
**
** To add a new predicate, drop a new .c file in this directory that
** defines a vanity_predicate and registers it from a constructor; see
** pred_word.c for a template and README.md for details.  Every .c file
** in this directory is compiled into the miner automatically.
*/

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#define VANITY_WORDLIST_LENGTH 2048u
#define VANITY_MAX_WORDS 12u

/* A candidate nym, decoded lazily from a comet.  Opaque to predicates;
** query it through the accessors below.
*/
typedef struct vanity_nym vanity_nym;

/* Number of words in the nym as printed (leading zero-index words are
** not printed, so this is 12 minus the number of leading zero words).
*/
size_t vanity_nym_length(vanity_nym *nym);

/* Wordlist index (0..2047) of the word at a printed position.  pos is
** 1-based from the front (1 = first printed word) or negative from the
** back (-1 = last word).  Returns -1 if pos is 0 or out of range; a
** predicate receiving -1 for a position it needs should fail.
*/
int vanity_nym_word(vanity_nym *nym, int pos);

/* Wordlist-derived lookups.  Valid after vanity_init(). */
int vanity_lookup_word(const char *word);       /* index, or -1 if unknown */
const char *vanity_word_text(uint16_t index);
uint32_t vanity_word_aq(uint16_t index);        /* Alphanumeric Qabbala sum */
uint16_t vanity_word_rhyme_class(uint16_t index);

/* One predicate type.  parse() receives the text after "name:" in the
** SPEC (or "" if the SPEC is just "name") and returns a malloc'd config
** passed back to every check() call, or NULL after writing a message to
** err.  check() returns true if the candidate nym satisfies the
** predicate; it must not modify the nym and should be fast: it runs
** inside the mining loop.
*/
typedef struct {
  const char *name;   /* SPEC keyword, e.g. "word" */
  const char *usage;  /* one-line SPEC syntax and description */
  void *(*parse)(const char *args, char *err, size_t err_len);
  bool (*check)(const void *conf, vanity_nym *nym);
} vanity_predicate;

/* Register a predicate type.  Call from an
** __attribute__((constructor)) function so that merely compiling the
** file into the miner makes the predicate available.
*/
void vanity_register(const vanity_predicate *pred);

/* An ordered set of configured predicates; a comet matches the filter
** iff it satisfies all of them.
*/
typedef struct vanity_filter vanity_filter;

/* Provide the 2048-entry mnemonym wordlist and precompute per-word
** attributes.  Must be called before parsing or checking filters.  The
** wordlist must outlive every filter.
*/
void vanity_init(const char *const *wordlist);

/* True iff the wordlist given to vanity_init() is the English list,
** word for word.  Data generated offline from the English list (rhyme
** classes) is only meaningful then; predicates built on such data
** should refuse to parse otherwise.
*/
bool vanity_wordlist_is_english(void);

vanity_filter *vanity_filter_new(void);
bool vanity_filter_add(vanity_filter *fil, const char *spec, char *err,
                       size_t err_len);
size_t vanity_filter_count(const vanity_filter *fil);

/* Check a candidate comet (16 bytes in Urbit atom order, least
** significant byte first, as produced by the mining loop) against every
** predicate in the filter.
*/
bool vanity_filter_check(vanity_filter *fil, const uint8_t comet[16]);

/* Print the usage line of every registered predicate. */
void vanity_print_predicates(FILE *out);

#endif

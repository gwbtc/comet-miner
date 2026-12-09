# Vanity predicates

A vanity predicate is a named check against a candidate comet's mnemonym,
selected on the miner command line as `-V name:args` (repeatable; every
predicate must pass). Built in: `word`, `rhyme`, `aq`.

## Adding a predicate

Drop one new `.c` file in this directory. That's it — every `.c` file
here is compiled into the miner automatically, and predicates register
themselves at startup, so no other file (not even the build script)
changes. Use [pred_word.c](pred_word.c) as the template:

```c
#include "vanity.h"

typedef struct { ... } my_conf;

/* Parse the text after "myname:" in the SPEC. Return a malloc'd
** config, or NULL after writing a message into err. Runs once, at
** startup: this is the place for anything slow (lookups, validation,
** precomputation).
*/
static void *_my_parse(const char *args, char *err, size_t err_len);

/* Test one candidate. Runs inside the mining loop, so keep it to
** integer compares and table lookups; the wordlist-derived tables
** below exist so nothing here ever has to touch strings.
*/
static bool _my_check(const void *conf, vanity_nym *nym);

static const vanity_predicate _my_pred = {
  .name = "myname",
  .usage = "myname:ARGS   one-line description (shown in --help)",
  .parse = _my_parse,
  .check = _my_check,
};

__attribute__((constructor)) static void _my_register(void) {
  vanity_register(&_my_pred);
}
```

### What check() can query

- `vanity_nym_word(nym, pos)` — wordlist index at printed position
  `pos` (1-based; negative counts from the end), or -1 if out of range.
- `vanity_nym_length(nym)` — printed word count (1–12).
- `vanity_word_text(idx)` / `vanity_word_aq(idx)` /
  `vanity_word_rhyme_class(idx)` — per-word attributes.
- `vanity_lookup_word(str)` — wordlist index of a word (parse-time).
- `vanity_wordlist_is_english()` — whether the active list is the
  built-in English one (parse-time).

The wordlist is whatever the miner was given: the built-in English
list, or a custom one from `--wordlist`. Look words up through these
accessors and never assume English.

The last word of a nym contains the 4-bit checksum, so querying it costs
one SHA-256; it is computed lazily and cached per candidate. Everything
else is bit-twiddling. For scale: each mining attempt already costs an
ed25519 scalar-mult plus several hashes, so a table lookup per candidate
is invisible.

### Precomputed word attributes

Attributes that only depend on the wordlist should be precomputed, not
derived per candidate:

- **Computable from the word text alone** (like AQ): add a table filled
  in `vanity_init()` in [vanity.c](vanity.c) and an accessor in
  [vanity.h](vanity.h).
- **Needing external data** (like rhymes): generate a header of 2048
  values offline and commit it. Rhyme classes come from
  [tools/generate_rhyme_table.py](../../../tools/generate_rhyme_table.py)
  (CMU pronouncing dictionary, spelling fallback), which writes
  `vanity_rhyme_data.h` and `ui/rhyme-classes.json`. Follow that pattern
  for new relations (syllable counts, anagram classes, ...). Such a
  table only fits the English list, so the predicate's `parse()` must
  fail when `vanity_wordlist_is_english()` is false, as `rhyme` does.

## Positions, stars, and feasibility

Positions refer to the nym **as printed**: leading zero-index words are
dropped, so nyms vary from 1 to 12 words, and positive positions shift
with length while negative ones don't. The last printed word is always
the 12th 11-bit group.

A comet's parent star is its low 16 bits, which sit in the last two
words: under any one star the last word has exactly 16 possible values
(the 4 free bits are the checksum) and the second-to-last exactly 4.
Mining `word:-1=X` under a star that doesn't admit `X` will never
terminate — the UI (`ui/serve.py`) shows the admissible words for a
star, and the same math is in `ui/index.html` if you need it elsewhere.

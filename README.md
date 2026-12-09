# Comet Miner

This repository contains Groundwire's standalone comet miner. It can mine Urbit comets (using either Urbit's crypto suite B or C) while filtering by parent star, comet prefix, or mnemonym length. Suite C results can also be printed as
[mnemonyms](https://github.com/gwbtc/mnemonyms).

## Build

The build requires Zig 0.15.2:

```sh
zig build -Doptimize=ReleaseFast -Dprogram=comet_miner
```

The native binary is written beneath `zig-out` in a target-specific directory.
For example, an Apple Silicon macOS build produces:

```text
zig-out/aarch64-macos-none/comet_miner
```
## Usage

Exactly one crypto suite must be selected:

```text
comet_miner (-b | -c) [options] [star ...]
```

Each positional `star` is a six-letter Urbit star name without the leading
`~`, such as `sampel`. Multiple stars may be supplied. Use `--any-star`
instead when the result may fall under any star; this cannot be combined with
positional stars.

### Options

| Option | Meaning |
| --- | --- |
| `-h`, `--help` | Print command-line help and exit. |
| `-b`, `--suite-b` | Mine a crypto suite B comet. Exactly one suite is required. |
| `-c`, `--suite-c` | Mine a crypto suite C comet. Exactly one suite is required. |
| `-t ATOM`, `--tweak ATOM` | Apply the given Hoon atom as the suite C tweak. This is incompatible with suite B. |
| `-l N`, `--life N` | Set the life included in the generated feed. The default is `1`. |
| `-r N`, `--rift N` | Set the rift included in the generated feed. The default is `0`. |
| `-a`, `--any-star` | Mine under any parent star. Do not supply positional stars with this option. |
| `-m`, `--mnemonym` | For suite C, print the comet's mnemonym in addition to its `@p`. |
| `-n N`, `--nym-words N` | Only accept comets whose nym has at most `N` words. `N` must be between 1 and 12. |
| `-V SPEC`, `--vanity SPEC` | Only accept comets whose nym satisfies a vanity predicate. Repeatable; all given predicates must match. Implies `-m` and requires suite C. |
| `-w FILE`, `--wordlist FILE` | Print and match nyms with the words in `FILE` instead of the English list. See [Custom wordlists](#custom-wordlists). Implies `-m` and requires suite C. |
| `-k`, `--keep-mining` | Continue mining and printing instead of stopping after the first valid result. |

The miner always prints the number of attempts, seed, ring, feed, and comet for
each match. `--mnemonym` adds a `mnemonym:` line.

Short options that take values may be joined to their value or separated by a
space. Long options use a separate value or `=`.

## Examples

In the usage examples below, `COMET_MINER` is the path produced for your target binary:

```sh
COMET_MINER=./zig-out/aarch64-macos-none/comet_miner
```

Mine the first suite C comet under any star:

```sh
$COMET_MINER -c --any-star
```

Mine a suite C comet, print its nym, and require at most 10 words:

```sh
$COMET_MINER -c --any-star --mnemonym --nym-words 10
```

Mine under either `sampel` or `palnet` with a specific life and rift:

```sh
$COMET_MINER -c --life 2 --rift 1 sampel palnet
```

Apply a suite C tweak, which must be a Hoon atom:

```sh
$COMET_MINER -c --any-star --tweak 0x1234
```

```sh
$COMET_MINER -c --any-star --tweak "'foobar'"
```

```sh
$COMET_MINER -c --any-star --tweak "(rap 3 ~[%foo %bar])"
```

Short-name equivalents are also accepted:

```sh
$COMET_MINER -c -a -m -n 10
```

## Vanity nyms

`--vanity` filters candidates by predicates over the mnemonym. Built-in
predicates (see `--help` for the current list):

| SPEC | Meaning |
| --- | --- |
| `word:N=WORD` | The word at printed position `N` is `WORD`. `N` is 1-based; negative counts from the end (`-1` = last word). |
| `rhyme:N,M[,...]` | The words at the given positions rhyme (per the CMU pronouncing dictionary; see `tools/generate_rhyme_table.py`). |
| `aq:VALUE[:N,M,...]` | The AQ (Alphanumeric Qabbala: `0`-`9` face value, `a`=10 … `z`=35, adjacency = addition) sum of the whole printed nym — or of the words at the given positions — equals `VALUE`. Single words range 47–266; a full 12-word nym averages ≈1685 (max 3192). |

```sh
$COMET_MINER -c -a -V word:-1=abyss
$COMET_MINER -c -a -V rhyme:1,2 -V aq:137:1 -k
```

Predicate checks are table lookups against attributes precomputed from
the wordlist and cost far less than one mining attempt's crypto, so they
don't slow the search per se — they only thin the accept rate. Expected
tries multiply: one star is ~2^16, `word:N=X` is ~2^11, `rhyme` and `aq`
vary with the words involved.

Star filtering is unchanged and composes with `--vanity`, but note that
the parent star occupies the comet's low 16 bits, which land in the last
two words of the nym: under any one star only 16 last words (and 4
second-to-last words) are possible. Mining `word:-1=abyss` under a star
that doesn't admit `abyss` never terminates. The mining UI shows the
admissible words per star.

### Custom wordlists

`--wordlist FILE` swaps the English list for your own, both in the
printed `mnemonym:` line and in every predicate: `word:N=WORD` looks
`WORD` up in your list, and `aq:` sums your words. The file must hold
exactly 2048 unique words, one per line, each made only of `a`-`z`.
The miner trims trailing whitespace (so CRLF files work) and refuses a
file with a blank line, a duplicate, any other character, or the wrong
count, naming the line at fault.

```sh
$COMET_MINER -c -a -w mylist.txt -V word:-1=WORD
```

`rhyme:` only works with the built-in English list, since its table was
generated from that list; with any other list the miner refuses it.

To add a new predicate, drop a single `.c` file into
[pkg/vere/vanity/](pkg/vere/vanity/) — see its
[README](pkg/vere/vanity/README.md) for the template; no other code or
build changes are needed.

## Mining UI

A local web UI wraps the miner:

```sh
python3 ui/serve.py            # http://127.0.0.1:8177/
```

It autodetects the newest binary under `zig-out/` (or takes `--miner
PATH`), builds the predicate specs interactively, previews the exact
command, warns about star/word combinations that are impossible, streams
results, and includes rhyme-group and AQ lookup helpers. A tweak field
passes `-t`, so attestation-anchored (tweaked) comets can be
vanity-mined the same way; note the tweak is a Hoon atom (`0x...`,
`1.913.084`-style decimal, or `'text'` — a bare run of digits is not
valid Hoon). Stdlib Python
only; it binds to localhost.


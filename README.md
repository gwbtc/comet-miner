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


#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include "urcrypt.h"
#include "ent/ent.h"
#include "c3/c3.h"
#include "ivory.h"
#include "noun.h"
#include "ur/ur.h"
#include "serial.h"
#include "mnemonyms.h"
#include "mnemonym_english.h"
#include "vanity/vanity.h"
#include <getopt.h>

void
_read_int(const c3_c* str_c, c3_w* out_w)
{
  c3_c* end_c;
  c3_w  par_w = strtoul(str_c, &end_c, 0);

  if ( *str_c == '\0' || *end_c != '\0' ) {
    fprintf(stderr, "Life/rift must be an integer\n");
    exit(EXIT_FAILURE);
  }
  else
    *out_w = par_w;
}

u3_noun
c_ring(uint8_t *seed, size_t tw_len, uint8_t *tweak) {
  u3_noun sed = u3i_bytes(64, seed);
  u3_noun twe = u3i_bytes(tw_len, tweak);

  u3_noun lis = u3i_list(u3nq(u3nc('s', u3_nul), 3, u3nc(1, 'C'), u3_nul),
                         u3nq(u3nc('s', u3_nul), 3, u3nc(64, sed), u3_nul),
                         u3qe_mat(twe),
                         u3_none);
  u3_noun res = u3h(u3qg_plot_fax(0, lis));

  u3z(twe);
  u3z(lis);

  return res;
}

void
urcrypt_shaf(uint8_t *salt, size_t salt_length,
             const uint8_t *message, size_t message_length,
             uint8_t out[16]) {
  uint8_t _out[32];
  memset(_out, 0, 32);
  urcrypt_shas(salt, salt_length, message, message_length, _out);
  for (int i = 0; i < 16; i++)
    out[i] = _out[i] ^ _out[i + 16]; 
}

void set_16_bit(c3_d sar_d[1024], c3_s star) {
  sar_d[star >> 6] |= (1ULL << (star & 0x3f));
}


c3_o
inc_512(c3_y buf_c[512]) {
  c3_d* buf_d = (void*)buf_c;
  for (c3_w i = 0; i < 8; i++) {
    if ( UINT64_MAX != buf_d[i] ) {
      buf_d[i]++;
      return c3y;
    }
  }
  return c3n;
}

c3_o has_16_bit(c3_d sar_d[1024], c3_s star) {
  c3_d star_chunk = sar_d[star >> 6];
  c3_d sti = (1ULL << (star & 0x3f));
  return ((sar_d[star >> 6] & (1ULL << (star & 0x3f))) != 0) ? c3y : c3n;
}

static c3_w
_nym_words(uint8_t comet[16]) {
  // Count leading zero bits in 128-bit comet (comet[15] = MSB)
  c3_w bits_w = 0;
  for (c3_i i = 15; i >= 0; i--) {
    if ( comet[i] == 0 ) {
      bits_w += 8;
    } else {
      uint8_t b = comet[i];
      while ( !(b & 0x80) ) {
        bits_w++;
        b <<= 1;
      }
      break;
    }
  }
  return 12 - (bits_w / 11);
}

/* _load_wordlist(): read and validate a 2048-word list, one per line.
*/
static const c3_c**
_load_wordlist(const c3_c* pat_c)
{
  FILE* fil_u = fopen(pat_c, "r");
  if ( NULL == fil_u ) {
    fprintf(stderr, "--wordlist %s: %s\n", pat_c, strerror(errno));
    exit(EXIT_FAILURE);
  }

  const c3_c** wor_c = c3_calloc(MNEMONYMS_WORDLIST_LENGTH * sizeof(*wor_c));
  c3_c*        lin_c = NULL;
  size_t       cap_i = 0;
  ssize_t      len_i;
  c3_w         num_w = 0;

  while ( -1 != (len_i = getline(&lin_c, &cap_i, fil_u)) ) {
    c3_w lno_w = num_w + 1;

    // trim trailing whitespace, including the newline and any CR
    while ( (len_i > 0) && isspace((c3_y)lin_c[len_i - 1]) ) {
      lin_c[--len_i] = '\0';
    }
    if ( 0 == len_i ) {
      fprintf(stderr, "--wordlist %s: line %u is blank\n", pat_c, lno_w);
      exit(EXIT_FAILURE);
    }
    for ( ssize_t i = 0; i < len_i; i++ ) {
      if ( (lin_c[i] < 'a') || (lin_c[i] > 'z') ) {
        fprintf(stderr, "--wordlist %s: line %u: '%s' has a character "
                        "outside a-z\n", pat_c, lno_w, lin_c);
        exit(EXIT_FAILURE);
      }
    }
    if ( num_w < MNEMONYMS_WORDLIST_LENGTH ) {
      for ( c3_w i = 0; i < num_w; i++ ) {
        if ( 0 == strcmp(wor_c[i], lin_c) ) {
          fprintf(stderr, "--wordlist %s: line %u: '%s' repeats line %u\n",
                  pat_c, lno_w, lin_c, i + 1);
          exit(EXIT_FAILURE);
        }
      }
      wor_c[num_w] = strdup(lin_c);
    }
    num_w++;
  }
  free(lin_c);
  fclose(fil_u);

  if ( MNEMONYMS_WORDLIST_LENGTH != num_w ) {
    fprintf(stderr, "--wordlist %s: has %u words, needs exactly %u\n",
            pat_c, num_w, MNEMONYMS_WORDLIST_LENGTH);
    exit(EXIT_FAILURE);
  }

  // let the mnemonym library check the list too
  mnemonym         ctx;
  mnemonym_status  status = mnemonym_init(&ctx, false, 128, wor_c,
                                          MNEMONYMS_WORDLIST_LENGTH);
  if ( MNEMONYMS_OK != status ) {
    fprintf(stderr, "--wordlist %s: %s\n", pat_c,
            mnemonym_status_string(status));
    exit(EXIT_FAILURE);
  }
  return wor_c;
}

static void
_print_mnemonym(uint8_t comet[16], const c3_c* const* wor_c) {
  uint8_t entropy[16];
  char* nym = NULL;
  size_t nym_len = 0;
  mnemonym ctx;

  // Urbit atoms store bytes least-significant first; mnemonyms are big-endian.
  for (c3_w i_w = 0; i_w < 16; i_w++) {
    entropy[i_w] = comet[15 - i_w];
  }

  // A nym is "false" unless it's verified from onchain data.
  // Words in a custom wordlist have no length limit, so size the buffer
  // from the library's first answer.
  mnemonym_status status = mnemonym_init(
      &ctx, false, 128, wor_c, MNEMONYMS_WORDLIST_LENGTH);
  if ( MNEMONYMS_OK == status ) {
    status = mnemonym_to_nym(&ctx, entropy, sizeof(entropy), NULL, 0,
                             &nym_len);
    if ( MNEMONYMS_BUFFER_TOO_SMALL == status ) {
      nym = c3_malloc(nym_len);
      status = mnemonym_to_nym(&ctx, entropy, sizeof(entropy), nym,
                               nym_len, NULL);
    }
  }
  if ( MNEMONYMS_OK != status ) {
    fprintf(stderr, "failed to encode mnemonym: %s\n",
            mnemonym_status_string(status));
    exit(EXIT_FAILURE);
  }
  printf("mnemonym: %s\n", nym);
  c3_free(nym);
}

static void
_mine_b(c3_d sar_d[1024], c3_o pef_o, c3_s pef_s, c3_w lif_w, c3_w rif_w,
        c3_w nyw_w, c3_o kep_o) {
  uint8_t salt[32];
  memset(salt, 0, 32);
  salt[0] = 'b';
  salt[1] = 'f';
  salt[2] = 'i';
  salt[3] = 'g';

  uint8_t seed[64];
  uint8_t private[64];
  uint8_t public[32];
  uint8_t comet[16];
  uint8_t ring[65];
  uint8_t pass[65];
  pass[0] = 'b';
  ring[0] = 'B';
  memset(seed, 0, 64);
  memset(ring + 1, 0, 64);
  memset(private, 0, 64);
  memset(public, 0, 32);
  memset(comet, 0, 16);
  uint64_t tries = 0;
  ent_getentropy(seed, 64);
  while (true) {
    tries = tries + 1;
    if ( c3n == inc_512(seed) ) {
      ent_getentropy(seed, 64);
    }
    urcrypt_shal(seed, 64, ring + 1);
    urcrypt_ed_luck(ring + 1, pass + 1, private);
    urcrypt_ed_luck(ring + 1 + 32, pass + 1 + 32, private);
    urcrypt_shaf(salt, 32, pass, 65, comet);
    c3_s sar_s, fep_s;
    sar_s = comet[0] + (comet[1] << 8);
    fep_s = comet[14] + (comet[15] << 8);

    if ( ( (NULL == sar_d) ||
           (c3y == has_16_bit(sar_d, sar_s)) ) &&
         ( (c3n == pef_o) ||
           (pef_s == fep_s) ) &&
         ( (0 == nyw_w) ||
           (_nym_words(comet) <= nyw_w) ) ) {

      printf("tries: %" PRIu64 "\n", tries);

      u3_noun sed = u3dc("scot", c3__uw, u3i_bytes(64, seed));
      c3_c* sed_c = u3r_string(sed);
      printf("seed: %s\n", sed_c);
      u3z(sed);
      c3_free(sed_c);

      u3_noun rin = u3dc("scot", c3__uw, u3i_bytes(65, ring));
      c3_c* rin_c = u3r_string(rin);
      printf("ring: %s\n", rin_c);
      u3z(rin);
      c3_free(rin_c);

      u3_noun kyz = u3nc(u3nc(lif_w, u3i_bytes(65, ring)), u3_nul);
      u3_noun fed = u3nq(u3nc(2, u3_nul), u3i_bytes(16, comet), rif_w, kyz);
      u3_noun fuw = u3dc("scot", c3__uw, u3ke_jam(fed));
      c3_c* fuw_c = u3r_string(fuw);
      printf("feed: %s\n", fuw_c);
      u3z(fuw);
      c3_free(fuw_c);

      u3_noun com = u3dc("scot", c3__p, u3i_bytes(16, comet));
      c3_c* com_c = u3r_string(com);
      printf("comet: %s\n\n", com_c);
      u3z(com);
      c3_free(com_c);

      if ( c3n == kep_o ) {
        break;
      }
    } else if ( 0 == (tries % 10000) ) {
      printf("tries: %" PRIu64 "\n", tries);
    }
  }
}

static void
_mine_c(c3_d sar_d[1024], c3_o pef_o, c3_s pef_s, size_t tw_len,
        uint8_t* tweak, c3_w lif_w, c3_w rif_w, c3_o nem_o, c3_w nyw_w,
        c3_o kep_o, vanity_filter* fil_u, const c3_c* const* wor_c) {
  uint8_t salt[32];
  memset(salt, 0, 32);
  salt[0] = 'c';
  salt[1] = 'f';
  salt[2] = 'i';
  salt[3] = 'g';

  uint8_t seed[64];
  uint8_t public[32];
  uint8_t private[64];
  uint8_t comet[16];
  uint8_t ring[64];
  memset(seed, 0, 64);
  memset(public, 0, 32);
  memset(private, 0, 64);
  memset(comet, 0, 16);
  memset(ring, 0, 64);
  uint64_t tries = 0;
  uint8_t tw_dat[4096];
  uint8_t tw_sca[32];
  assert(tw_len + 32 <= 4096);
  ent_getentropy(seed, 64);
  while (true) {
    tries = tries + 1;
    if ( c3n == inc_512(seed) ) {
      ent_getentropy(seed, 64);
    }
    urcrypt_shal(seed, 64, ring);
    urcrypt_ed_luck(ring, public, private);
    memcpy(tw_dat, public, 32);
    memcpy(tw_dat + 32, tweak, tw_len);
    urcrypt_shay(tw_dat, 32 + tw_len, tw_sca);
    urcrypt_ed_add_scalar_public_private(public, private, tw_sca);
    urcrypt_shaf(salt, 32, public, 32, comet);
    c3_s sar_s, fep_s;
    sar_s = comet[0] + (comet[1] << 8);
    fep_s = comet[14] + (comet[15] << 8);

    if ( ( (NULL == sar_d) ||
           (c3y == has_16_bit(sar_d, sar_s)) ) &&
         ( (c3n == pef_o) ||
           (pef_s == fep_s) ) &&
         ( (0 == nyw_w) ||
           (_nym_words(comet) <= nyw_w) ) &&
         ( (NULL == fil_u) ||
           (vanity_filter_check(fil_u, comet)) ) ) {

      printf("tries: %" PRIu64 "\n", tries);

      u3_noun sed = u3dc("scot", c3__uw, u3i_bytes(64, seed));
      c3_c* sed_c = u3r_string(sed);
      printf("seed: %s\n", sed_c);
      u3z(sed);
      c3_free(sed_c);

      u3_noun rin = c_ring(ring, tw_len, tweak);

      u3_noun ruw = u3dc("scot", c3__uw, u3k(rin));
      c3_c* rin_c = u3r_string(ruw);
      printf("ring: %s\n", rin_c);
      u3z(ruw);
      c3_free(rin_c);

      u3_noun kyz = u3nc(u3nc(lif_w, rin), u3_nul);
      u3_noun fed = u3nq(u3nc(2, u3_nul), u3i_bytes(16, comet), rif_w, kyz);
      u3_noun fuw = u3dc("scot", c3__uw, u3ke_jam(fed));
      c3_c* fuw_c = u3r_string(fuw);
      printf("feed: %s\n", fuw_c);
      u3z(fuw);
      c3_free(fuw_c);

      if ( c3y == nem_o ) {
        _print_mnemonym(comet, wor_c);
      }

      u3_noun com = u3dc("scot", c3__p, u3i_bytes(16, comet));
      c3_c* com_c = u3r_string(com);
      printf("comet: %s\n\n", com_c);
      u3z(com);
      c3_free(com_c);

      if ( c3n == kep_o ) {
        break;
      }
    } else if ( 0 == (tries % 10000) ) {
      printf("tries: %" PRIu64 "\n", tries);
    }
  }
}


/* _setup(): prepare for tests.
*/
static void
_setup(void)
{
  c3_d          len_d = u3_Ivory_pill_len;
  c3_y*         byt_y = u3_Ivory_pill;
  u3_cue_xeno*  sil_u;
  u3_weak       pil;

  u3C.wag_w |= u3o_hashless;
  u3m_boot_lite(1ULL << 33);
  sil_u = u3s_cue_xeno_init_with(ur_fib27, ur_fib28);
  if ( u3_none == (pil = u3s_cue_xeno_with(sil_u, len_d, byt_y)) ) {
    printf("*** fail _setup 1\n");
    exit(1);
  }
  u3s_cue_xeno_done(sil_u);
  if ( c3n == u3v_boot_lite(pil) ) {
    printf("*** fail _setup 2\n");
    exit(1);
  }
}

static void _print_help(c3_c* name) {
  printf("Usage: %s [-b | -c] [--no-stars || ~sampel ...]\n", name);
  printf("Comet miner\n");
  
  printf("OPTIONS:\n");
  printf("  -h, --help           Show this help message and exit\n");
  printf("  -b                   Mine a crypto suite B comet\n");
  printf("  -c                   Mine a crypto suite C comet\n");
  printf("  -a, --any-star       Mine under any star\n");
  printf("  -m, --mnemonym       Print the suite C comet as a two-dot mnemonym\n");
  printf("  -n, --nym-words N    Mine a mnemonym of at most N words (1-12)\n");
  printf("  -V, --vanity SPEC    Only accept nyms satisfying a vanity predicate\n");
  printf("                       (repeatable; all must match; implies -m)\n");
  printf("  -w, --wordlist FILE  Print and match nyms with FILE, 2048 unique\n");
  printf("                       words of a-z, one per line, instead of the\n");
  printf("                       English list (implies -m; disables rhyme)\n");
  printf("  -k, --keep-mining    Continue after finding a matching comet\n");

  printf("\nVANITY PREDICATES:\n");
  vanity_print_predicates(stdout);
  printf("\n  Positions refer to the nym as printed. Note that a comet's parent\n");
  printf("  star occupies its low 16 bits, which constrains the last word to 16\n");
  printf("  candidates (and the second-to-last to 4) under any one star.\n");

  printf("\nEXAMPLES:\n");
  printf("  %s -c -a -V word:-1=abyss\n", name);
  printf("  %s -c -a -V rhyme:1,3 -V aq:250:1 -k\n", name);
  printf("  %s -c -V 'aq:11121' sampel\n", name);
  printf("  %s -c -a -w mylist.txt -V word:1=WORD\n", name);
}


c3_i
main(c3_i   argc,
     c3_c** argv)
{
  _setup();
  // Define long options
  static struct option opt_u[] = {
    {"help",      no_argument,        0, 'h'},
    {"suite-b",   no_argument,        0, 'b'},
    {"suite-c",   no_argument,        0, 'c'},
    {"tweak",     required_argument,  0, 't'},
    {"life",      required_argument,  0, 'l'},
    {"rift",      required_argument,  0, 'r'},
    {"prefix",    required_argument,  0, 'p'},
    {"any-star",  no_argument,        0, 'a'},
    {"mnemonym",    no_argument,        0, 'm'},
    {"nym-words",   required_argument,  0, 'n'},
    {"vanity",      required_argument,  0, 'V'},
    {"wordlist",    required_argument,  0, 'w'},
    {"keep-mining", no_argument,        0, 'k'},
    {0, 0, 0, 0}
  };

  c3_w  twe_w = 0;
  c3_c* twe_c = NULL;
  c3_y* twe_y = NULL;
  c3_c* pef_c = NULL;
  c3_d* sar_d = NULL;
  c3_o  any_o = c3n;
  c3_o  suite_b = c3n;
  c3_o  suite_c = c3n;
  c3_c* lif_c = NULL;
  c3_w  lif_w = 1;
  c3_c* rif_c = NULL;
  c3_w  rif_w = 0;
  c3_o  nem_o = c3n;
  c3_c* nyw_c = NULL;
  c3_w  nyw_w = 0;
  c3_o  kep_o = c3n;
  vanity_filter* fil_u = NULL;
  c3_c* wol_c = NULL;
  const c3_c* const* wor_c = mnemonym_english_wordlist;
  // -V specs name words, so parse them after -w has loaded the wordlist
  c3_c** van_c = c3_calloc(argc * sizeof(*van_c));
  c3_w   van_w = 0;

  c3_i opt_i;
  c3_i ind_i = 0;

  // Parse command line arguments
  while ((opt_i = getopt_long(argc, argv, "hbct:l:r:p:amn:kV:w:", opt_u, &ind_i)) != -1) {
    switch (opt_i) {
      case 'h': {
        _print_help(argv[0]);
        exit(EXIT_SUCCESS);
        break;
      }
      case 'a': {
        any_o = c3y;
        break;
      }
      case 'b': {
        suite_b = c3y;
        break;
      }
      case 'c': {
        suite_c = c3y;
        break;
      }
      case 't': {
        twe_c = optarg;
        break;
      }

      case 'l': {
        lif_c = optarg;
        break;
      }

      case 'r': {
        rif_c = optarg;
        break;
      }

      case 'p': {
        pef_c = optarg;
        break;
      }

      case 'm': {
        nem_o = c3y;
        break;
      }

      case 'n': {
        nyw_c = optarg;
        break;
      }

      case 'V': {
        van_c[van_w++] = optarg;
        break;
      }

      case 'w': {
        wol_c = optarg;
        break;
      }

      case 'k': {
        kep_o = c3y;
        break;
      }

      default:
        fprintf(stderr, "Unexpected option: %c\n", opt_i);
        exit(EXIT_FAILURE);
    }
  }

  if ( suite_b == suite_c ) {
    fprintf(stderr, "Must choose exactly one of -b (--suite-b) or -c (--suite-c)\n");
    exit(EXIT_FAILURE);
  }

  if ( (c3y == nem_o) && (c3y == suite_b) ) {
    fprintf(stderr, "--mnemonym requires suite C (-c)\n");
    exit(EXIT_FAILURE);
  }

  if ( (0 != van_w) && (c3y == suite_b) ) {
    fprintf(stderr, "--vanity requires suite C (-c)\n");
    exit(EXIT_FAILURE);
  }

  if ( (NULL != wol_c) && (c3y == suite_b) ) {
    fprintf(stderr, "--wordlist requires suite C (-c)\n");
    exit(EXIT_FAILURE);
  }

  if ( NULL != wol_c ) {
    wor_c = _load_wordlist(wol_c);
  }
  vanity_init(wor_c);

  for ( c3_w i_w = 0; i_w < van_w; i_w++ ) {
    c3_c err_c[256];
    if ( NULL == fil_u ) {
      fil_u = vanity_filter_new();
    }
    if ( !vanity_filter_add(fil_u, van_c[i_w], err_c, sizeof(err_c)) ) {
      fprintf(stderr, "--vanity %s: %s\n", van_c[i_w], err_c);
      fprintf(stderr, "predicates:\n");
      vanity_print_predicates(stderr);
      exit(EXIT_FAILURE);
    }
  }
  c3_free(van_c);

  // A vanity match or a custom wordlist is about the nym, so print it.
  if ( (NULL != fil_u) || (NULL != wol_c) ) {
    nem_o = c3y;
  }

  if ( (c3n == suite_c) && (NULL != twe_c) ) {
    fprintf(stderr, "Tweak incompatible with crypto suite B");
    exit(EXIT_FAILURE);
  }

  if ( NULL != twe_c ) {
    c3_c* twe_opt = twe_c;
    u3_noun twe = u3v_wish(twe_c);
    if ( c3n == u3ud(twe) ) {
      fprintf(stderr, "Tweak must be an atom");
      exit(EXIT_FAILURE);
    }

    twe_y = u3r_bytes_all(&twe_w, twe);
    u3z(twe);
  }
  
  if ( NULL != lif_c ) {
    _read_int(lif_c, &lif_w);
  }

  if ( NULL != rif_c ) {
    _read_int(rif_c, &rif_w);
  }

  if ( NULL != nyw_c ) {
    _read_int(nyw_c, &nyw_w);
    if ( nyw_w < 1 || nyw_w > 12 ) {
      fprintf(stderr, "--nym-words must be between 1 and 12\n");
      exit(EXIT_FAILURE);
    }
  }

  ind_i = optind;
  // Process any remaining non-option arguments
  if (ind_i < argc) {
    if ( c3y == any_o ) {
      printf("Specifying specific stars combined with option -a (--any-star)\n");
      exit(EXIT_FAILURE);
    }
    c3_w len_w = argc - ind_i;
    c3_s* sar_s = c3_calloc(len_w * sizeof(*sar_s));
    c3_c star[8];
    star[0] = '~';
    star[7] = 0;
    printf("mining stars\n");
    for (c3_w i = 0; i < len_w; i++) {
      if ( 6 != strlen(argv[ind_i + i]) ) {
        u3l_log("%s is not a star\n", star);
        exit(EXIT_FAILURE);
      }
      memcpy(&star[1], argv[ind_i + i], 6);
      printf("star: %s", star);
      u3_noun str = u3i_string(star);
      u3_noun sar = u3dc("slaw", c3__p, str);

      if ( u3_nul == sar ) {
        u3l_log("invalid star: %s\n", star);
        exit(EXIT_FAILURE);
      }
      u3_noun ras = u3t(sar);
      u3z(sar);
      sar_s[i] = ras;
    }
    printf("\n");
    sar_d = c3_calloc(1024 * sizeof(c3_d));

    for (c3_w i = 0; i < len_w; i++) {
      set_16_bit(sar_d, sar_s[i]);
    }
    c3_free(sar_s);
  }



  c3_o pef_o = c3n;
  c3_s pef_s;
  if ( NULL != pef_c ) {
    c3_c fep_c[8];
    fep_c[0] = '~';
    fep_c[7] = 0;
    if ( 6 != strlen(pef_c) ) {
      u3l_log("%s is not a valid prefix\n", pef_c);
      exit(EXIT_FAILURE);
    }
    memcpy(&fep_c[1], pef_c, 6);
    printf("fep_c: %s", fep_c);
    u3_noun str = u3i_string(fep_c);
    u3_noun fep = u3dc("slaw", c3__p, str);

    if ( u3_nul == fep ) {
      u3l_log("invalid prefix: %s\n", fep_c);
      exit(EXIT_FAILURE);
    }
    u3_noun pef = u3t(fep);
    u3z(fep);
    pef_o = c3y;
    pef_s = pef;
  }

  if ( c3y == suite_c ) {
    _mine_c(sar_d, pef_o, pef_s, twe_w, twe_y, lif_w, rif_w, nem_o, nyw_w,
            kep_o, fil_u, wor_c);
  } else {
    _mine_b(sar_d, pef_o, pef_s, lif_w, rif_w, nyw_w, kep_o);
  }
}

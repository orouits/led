# LED project

Line EDitor (`led`) is a C command-line text processor built on PCRE2. It applies
a regex selector and up to 16 chained processor functions (substitute, delete,
insert, case, base64, fields, paths, shell escaping, ...) to text or files, as a
single-tool replacement for common sed/grep/tr/awk pipelines.

## Build and test

- `make`: builds `led`, `led_utest`, `VERSION`, and symlinks `~/.local/bin/led`.
- `make utest` or `./led_utest`: unit tests.
- `make test` or `./test.sh`: integration tests. `test.sh` deletes and recreates
  `test/`; it is not a stable data directory.
- `make clean`: removes objects, binaries, archives, the symlink, and `test/`.
  Do not run it while `test/` contains data you need.
- The Makefile compiles every root-level `*.c` (`$(wildcard *.c)`). Put new
  production sources at the repo root; do not leave scratch `*.c` files there.
- Build uses `gcc -Wall -Wextra` and links with `g++` (b64 is C++). Keep it
  warning-free.
- `install`, `release`, and `publish` mutate the system, git, or remote. Use
  them only when explicitly requested.

## Source layout

| File | Role |
|---|---|
| `led.h` | Types, constants, macros, most inline string/UTF-8 APIs, `led_t`, function descriptors. |
| `led_str.c` | Non-inline string/UTF-8 helpers and PCRE2 match helpers. |
| `led_core.c` | Global `led_t led`, assert/debug/free, built-in regex lifecycle. |
| `led_fn.c` | Processor implementations, zone helpers, `LED_FN_TABLE`. |
| `led.c` | CLI parsing/init, selector state machine, read/process/write loop, `main`. |
| `led_utest.c` | Unit tests. |
| `test.sh` | Integration tests and fixture generation. |
| `README.md` | User-facing CLI/function reference. |

Runtime state is a single global `led_t led`; the program is not reentrant or
thread-safe. `led.h` is included once per translation unit by convention (no
include guard).

## String model (`led_str`)

- `led_str_t { char* str; size_t len; size_t size; }` is a mutable view into
  caller-owned storage. No heap allocation is used for string data. `len`
  excludes the NUL, `size` is capacity including the NUL.
- Copy/append intentionally truncate rather than reallocate. The guard is
  `len + 1 < size`; always keep the buffer NUL-terminated.
- `led_str_init(lstr, buf, size)` calls `strlen(buf)` when `buf != NULL`.
  Initialize storage (`buf[0] = '\0'`) before init when starting empty, or use
  the declaration macros.
- `led_str_decl`, `led_str_decl_str`, `led_str_decl_cpy` declare storage in the
  current scope. Do not return a descriptor pointing to that stack/scope-local
  buffer.
- `led_str_clone()` aliases the source buffer (view, not copy).
  `led_str_cut_next()` mutates the source buffer and advances the source view;
  use it only on consumable input.
- Indexes are byte offsets, not Unicode code point indexes. PCRE2 ranges and
  `zone_start`/`zone_stop` are `[start, stop)` byte offsets.
- `led_uchar_t` is a packed UTF-8 byte sequence stored in `uint32_t`, not a
  Unicode code point. Equality compares the encoded character. `led_uchar_to_char`
  and the ctype helpers are ASCII-only (low byte); iteration is not
  grapheme-aware.
- UTF-8 foreach macros assume `start` is on a character boundary.
  `foreach.i` is the byte offset and `foreach.uc_count` is the 1-based character
  count.
- `led_str_str_at()` returns `NULL` when the index is a UTF-8 continuation byte;
  check before using the returned pointer.
- `basename()`/`dirname()` results may point to libgen-owned storage; do not
  keep them in a long-lived descriptor.

## Line buffers and limits

- `led_line_t` owns heap storage (`char* buf`, `size_t cap`) while `lstr` remains
  a `led_str_t` view into it. Allocation is managed only at line level; do not
  make `led_str_t` allocate.
- `LED_BUF_MIN` (4 KiB) is the initial/minimum line capacity. `led_line_ensure()`
  grows geometrically (about 1.5x, at least `LED_BUF_MIN`) and calls
  `led_line_resize()`, which allocates a larger buffer, copies content, and frees
  the old buffer. Capacity never decreases until the line is freed.
- `led_line_reset()` clears content/zones/selection but keeps `buf`/`cap`;
  `led_line_free()` frees `buf` and zeroes the line. `led_line_free_all()` frees
  all lines and is called between files and from `led_free()`.
- Use `led_line_app*()`, `led_line_cpy()`, and `led_line_read()` for line data.
  Do not call `led_str_app*()` on a line's `lstr`: the string API truncates.
- All line storage lives in `led_t`: `line_read`, `line_prep`, `line_write`,
  `line_reg[]`, and `line_tmp[]`. `line_tmp[0]` is used for substitute
  replacement construction; `line_tmp[1]` is scratch for insert/append
  newlines, base64, and realpath. Do not nest their use.
- `pcre2_substitute()` uses `PCRE2_SUBSTITUTE_OVERFLOW_LENGTH` and retries after
  growing the output line.
- Function args and other fixed buffers remain bounded (`LED_FUNC_MAX`,
  `LED_FARG_MAX`, `LED_FNAME_MAX`, `LED_REG_MAX`, `LED_MSG_MAX`); base64 APIs
  take int lengths and assert against `INT_MAX`.

## Regex rules

- Patterns are compiled with `PCRE2_UTF`; packed mode does not imply
  `PCRE2_DOTALL`. Substitute options `s/m/x/i/U` set pattern compile flags
  (`PCRE2_DOTALL`, `PCRE2_MULTILINE`, `PCRE2_EXTENDED`, `PCRE2_CASELESS`,
  `PCRE2_UNGREEDY`); inline PCRE2 modifiers such as `(?s)` also work.
- Compile once and free with `pcre2_code_free`; never compile per line or per
  call in a hot path. Prefer the precompiled `LED_REGEX_*` globals.
- To add a built-in regex: `extern` it in `led.h`, define and compile it in
  `led_regex_init()` (`led_core.c`), free and NULL it in `led_regex_free()`.
- Match offset API:
  - `led_str_match_offset_group(..., group, ...)`: `group == 0` is the whole
    match.
  - `led_str_match_offset(...)`: explicit whole-match wrapper.
  - `led_str_match_offset_selected(...)`: used by function zones; currently
    selects the highest-numbered set capture group (group 0 when there are no
    captures). Treat this as existing behavior and change it only deliberately.
- Use `led_assert_pcre(rc)` for PCRE2 return codes. `led_assert(...)` is fatal:
  it prints, calls `led_free()`, and exits; do not use it for recoverable
  errors.
- Debug formatting: `%zu` for `size_t`/`PCRE2_SIZE`, `%d` for `int`.

## Pipeline, selector, and functions

- Pipeline: `read -> select/pack -> functions -> write`, one input file at a
  time. Main state lives in `line_read`, `line_prep`, and `line_write`.
- Selector: optional start (regex or line number, optional `+shift`) and stop
  (regex, absolute line number, or `>count` selected lines, optional `+shift`
  after a stop regex). Start opens a selected block; stop closes it before the
  matching line or line number. See `led_process_selector()`.
- Processor: 1-16 functions applied in order, syntax
  `name/[regex][/arg...]` or `name:[regex][:arg...]` (colon allows `/` as data).
  `arg0` is the zone regex; empty `arg0` means the whole line.
- Zone helpers `led_zn_pre_process()` and `led_zn_post_process()` copy text
  outside `zone_start..zone_stop`. Implementations should use them instead of
  duplicating zone handling.
- Add a function: implement `led_fn_impl_*` in `led_fn.c`, append a row to
  `LED_FN_TABLE` (short name, long name, implementation, `args_fmt`, help text,
  help format), and update the README reference.
- `args_fmt` codes: `S` required string, `s` optional string, `N` required
  number, `n` optional number, `P` required positive number, `p` optional
  positive number.
- Keep `LED_FN_TABLE` order stable unless reordering is intentional; help and
  IDs are table-position based.

## Testing

- Add UTF-8/string regression cases to `led_utest.c`; use
  `led_assert(cond, LED_ERR_INTERNAL, "test_name")`. Cover multi-byte chars,
  empty strings, truncation, zones, and forward/reverse iteration.
- `test/` is generated test data. Do not store durable fixtures there; both
  `make test` and `make clean` delete or recreate it.
- After `led_str`/UTF-8 changes, run `make -j4 utest` (or
  `make -j4 && ./led_utest`).
- After CLI/selector/function changes, run targeted `./led` invocations and
  `./test.sh` only when deleting/regenerating `test/` is safe.
- `led.h` changes rebuild all objects; keep the header self-contained.

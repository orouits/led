# CHANGELOG

## Release 1.1.1

- Add man page from README.md
- Improve comments
- FIX key_value (`kv`) uses blank separator by default and ignores spaces/tabs around key and separator

## Release 1.1.0
*(assisted by AI)*

- ADD dynamic line memory management to resolve size limits.
- ADD exit code modes improvement and `-x` option implementation
- ADD selector stop condition shift (`+N`).
- CHANGE selector numeric stop condition is an absolute line number; use `>N` for a selected line count.
- CHANGE substitute options `s/m/x/i/U` set regex compile flags; packed mode no longer implies `PCRE2_DOTALL`.
- FIX few string operation bugs
- ADD key_value (`kv`) function to extract values by key from key/value records

## Release 1.0.4

- FIX UTF-8 commandline args (10)
- FIX multiline regex with PCRE2_DOTALL (7)
- ADD windows support (5, 11)

## Release 1.0.3

- FIX Pack lines mode

## Release 1.0.2

- UTF-8 refactoring and foreach macros

## Release 1.0.1

- UTF-8 support

## Release 1.0.0

- Initial draft release

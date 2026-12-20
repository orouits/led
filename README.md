# LED

## OVERVIEW

Line EDitor (led) is a simple command line utility written in C to edit text files using the well known PCRE2 library (Philip Hazel) for modern REGEX syntax and more.
It aims to cover in one tool common text search/replace/process transformations that often need multiple tools combined like sed, grep, tr, awk, perl, xargs ...

### Features

- simple search on multiple files like grep
- advanced block search based on multiple regex boundaries
- STDIN / STDOUT support for pipes
- line based processing with linear workflow of up to 16 function steps
- up to 50 specific text transform functions
- up to 10 registers for memory store/recall in line processing workflow
- simple function format, always applicable on a regex with zone capture.
- transformed lines can be executed as commands
- UTF-8 full support in content and regex patterns
- packed mode to group lines and search with multi-lines regexp
- massive file sets handling
- dynamic memory management optimized for massive file process and sizes: line buffers grow as needed.
- multiple exit code mode (standard match/change or `-x` output value)

### Command line syntax

The **led** command line arguments are composed of sections in the following order:

```
# direct invocation
led [SELECTOR] [PROCESSOR] [-opts...] [-f] [FILES...]

# file content piped invocation
cat [FILES...] | led [SELECTOR] [PROCESSOR] [-opts...]

# file names piped invocation
ls [DIR] | led [SELECTOR] [PROCESSOR] [-opts...] -f
```

- The options (except `-f`) can be everywhere before `-f`
- after `-f` option all args are considered as file names.
- The section recognition (selector, processor) depends on the arguments format and content.

### Invocation modes

There are 4 ways to invoke **led**:

* direct mode with files
* pipe mode with content
* pipe mode with file names (massive changes)
* advanced pipe mode with file names (advanced massive changes)

#### Direct mode with file names

`led ... -f <file> <file> ...`

the `-f` option must be the last option, every subsequent argument is considered as an input file name.

#### Pipe mode with content

`cat <file> | led ...`

this is the default mode when the `-f` option is not given.

#### Pipe mode with file names

`find <dir> | led ... -f`

the last argument is the `-f` option without any files behind. It tells led to read file names from STDIN.

This allows massive changes on multiple files.

#### Advanced pipe mode with file names

`find <dir> | led ... -F -f | led ... -F -f | ...`

See options -F, -W, -A, -E and -D and examples to output filenames instead of content.

This allows multiple led invocations on multiple files and file trees.

## PRINCIPLES

The global Led text processing pipeline is simple:
- For each input file and each line of file:
    - read line ==> select line ==> process line ==> write line

The selector is defined once, the processor is composed of 0 (not defined) to 16 functions.
- Using led without any processor (only selector), is similar to **grep** usage (filter only).

### Dynamic line buffers

Line buffers are allocated dynamically and start with `LED_BUF_MIN` (4 KiB).
They grow geometrically (about 1.5x) as needed, so there is no fixed maximum
line length; packed multi-line buffers grow the same way. Buffers are kept while
processing an input file and freed between files.

### The selector

The selector filters lines of input text that must be processed.

Example:

`cat <file> | led Test`

is equivalent to:

`cat <file> | grep Test`

but PCRE2 regex engine is used.

#### Selector syntax:

`led [start_regex|start_line] [+start_regex_shift] [stop_regex|stop_line|>stop_count] [+stop_regex_shift]`

Start selection condition
- the input line matches start_regex or the line number matches start_line
- an optional shift `+N` after `start_regex` (start_regex_shift) of positive count of lines after the matching line (only valid with a regex start)

Stop selection condition
- the input line matches stop_regex, or the line number matches stop_line, or the selected line count reaches `>stop_count`
- stop_regex and stop_line stop before the matching line; `>stop_count` counts the lines selected in the current block (the first selected line is included)
- `>stop_count` is only valid as a stop condition
- an optional shift `+N` after `stop_regex` (stop_regex_shift) delays stopping by N lines: the stop matching line is included when N >= 1 (followed by N-1 lines), and selection closes before line stop+N
- without shift, the matching line is not included into the last selected block of lines.

If start and stop conditions are defined it is possible to select several block of lines in the current text. Each time the start condition is met a new block of lines is selected until the stop condition is met. If the stop selection condition is not defined, only the lines matching the start condition are selected.

#### Selector examples:

```
# output the first line only
cat file.txt | led 1

# output the block of 3 lines from line 10 (including line 10)
cat file.txt | led 10 >3

# output all lines containing abc (regex)
cat file.txt | led abc

# for each line containing `abc` output the block of lines until it contains `def` (not included)
cat file.txt | led abc def

# for each line containing `abc` output the block of lines until line 20 (not included)
cat file.txt | led abc 20

# for each line containing `abc` output the block of 5 lines (including the matching line)
cat file.txt | led abc >5

# output the block of lines from line 4 to a line containing `def` (not included)
cat file.txt | led 4 def

# for each line containing `abc`; output the line that is 2 lines after
cat file.txt | led abc +2

# output the block from 1 line after lines containing `abc` to a line containing `def` (not included)
cat file.txt | led abc +1 def

# output the block from lines containing `abc` to a line containing `def` (included)
cat file.txt | led abc def +1

# output the block from lines containing `abc` to `def` plus 1 next line (included)
cat file.txt | led abc def +2

# the block of contiguous selected lines will be processed 1 per 1 (default)
cat file.txt | led abc >10 <processor>

# the block of contiguous selected lines will be packed and processed all together (multi-line processing)
cat file.txt | led abc >10 <processor> -p

```

### The processor

The processor is composed of 1 to a maximum of 16 functions applied sequentially on each line. Each function is a shell argument. If space or some specific shell char is used in a function definition, it must be quoted or escaped.

- `function/args... 'function/a r g s...' function/args...`

If the processor is not defined (i.e. no function defined), led will just output lines selected by the selector

Each function process the current line and transform it inplace.

#### Function syntax:

A function always starts by the function name and the argument separator: `function/`. The argument separator can be replaced by `:` instead of `/` to facilitate the usage of `/` as char data.

The global format is `function/[regex][/arg1][/arg2]...`

Each function has a short name and a long name
- example:  `s|substitute`

The first argument (arg0) is always a `regex`. It is used to identify a matching zone of the current line where the function is applied.

- if the regex is NOT defined (empty)
    - `function/`
    - `function//arg1`
    - the default regex is used (`^.*$`; no implicit DOTALL, use the substitute `s` option or `(?s)` in packed mode)
    - the function is applied on the whole line

- if the regex is defined
    - `function/Abc.+/`
    - `function/Abc.+/arg1`
    - the function is applied on the matching zone only.

- if the regex is defined with capture block (...)
    - `function/Abc(\w+)/`
    - `function/Abc(\w+)/arg1`
    - the function is applied on the last matched capture group only (allows improved zone definition)

*Depending on the function, in some few cases, the regex can define multiple capture groups or can be not used*.

## PROCESSOR FUNCTION REFERENCE

### Substitute function

The `s|substitute` function allows to substitute string from a regex.

PCRE2 library substitution feature is used (see https://www.pcre.org/current/doc/html/pcre2_substitute.html).
`PCRE2_SUBSTITUTE_EXTENDED` option is enabled by the `e` option (not enabled by default) (see https://www.pcre.org/current/doc/html/pcre2api.html#SEC36).

`s|substitute/[regex]/replace[/opts]`

- regex: the search regex string
- replace: the replace string
- opts: character sequence of PCRE2 options
    - g: PCRE2_SUBSTITUTE_GLOBAL
    - e: PCRE2_SUBSTITUTE_EXTENDED (replacement string escapes; not PCRE2_EXTENDED)
    - l: PCRE2_SUBSTITUTE_LITERAL
    - s: PCRE2_DOTALL (`.` matches newlines)
    - m: PCRE2_MULTILINE (`^`/`$` match at internal newlines)
    - x: PCRE2_EXTENDED (ignore pattern whitespace/comments)
    - i: PCRE2_CASELESS
    - U: PCRE2_UNGREEDY

The `s`, `m`, `x`, `i`, `U` options are applied when the regex is compiled; they cannot be changed by `pcre2_substitute()`. Inline PCRE2 modifiers such as `(?s)` or `(?sm)` work too. Without a regex, the default `^.*$` only matches the whole input when DOTALL is enabled (`s` option or `(?s)`).

Examples:

```sh
# replace the first occurrence
printf 'foo bar foo\n' | ./led 's/foo/baz/'

# replace all occurrences, case-insensitively
printf 'Foo foo\n' | ./led 's/foo/bar/gi'

# use a capture group and packed multi-line input
printf 'BEGIN\nvalue=42\nEND\n' | ./led -p 's/(?s)^BEGIN\nvalue=(\d+)\nEND$/value=$1/'
```

### Delete function

Delete line

`d|delete/`

Examples:

```sh
# delete lines that start with a comment marker
printf 'keep\n# remove\nkeep 2\n' | ./led 'd/#.*/'

# delete only the matching text and trailing space
printf 'aa old bb\n' | ./led 'd/old /'
```

### Insert function

Insert replaced line(s)

`i|insert/[regex]/<replace>[/N]`

- replace: the replaced string to insert before line
- N: number of line inserted, default 1

Examples:

```sh
# insert one header line before every line
printf 'a\nb\n' | ./led 'i//<item>'

# insert two separator lines before every line
printf 'a\n' | ./led 'i//--/2'
```

### Append function

Append replaced line(s)

`a|append/[regex]/<replace>[/N]`

- replace: the replaced string to append after line
- N: number of line appended, default 1

Examples:

```sh
# append one footer line after every line
printf 'a\nb\n' | ./led 'a//--'

# append two footer lines after every line
printf 'a\n' | ./led 'a//--/2'
```

### Join function

 Join lines.
 This function needs packed mode option `-p` to transmit all lines in the same buffer.

`j|join/`

Examples:

```sh
# pack lines, then remove all embedded newlines
printf 'one\ntwo\nthree\n' | ./led -p 'j/'
```

### Delete blank function

 Delete blank lines.

`db|delete_blank/`

Examples:

```sh
# remove empty, space-only, and tab-only lines
printf 'a\n\n  \n\t\nb\n' | ./led 'db/'
```

### Translate function

Translate characters string of a matching regex.

`tr|translate/[regex]/<src_chars>/<dst_chars>`

- src_chars: a sequence of source characters to be replaced by dest characters
- dst_chars: a sequence of dest characters

Examples:

```sh
# map characters in the whole line: e -> i, l -> p
printf 'hello\n' | ./led 'tr//el/ip/'

# map characters inside a matching zone only
printf 'abc123\n' | ./led 'tr/[a-z]+/abc/XYZ/'
```

### Case functions

Convert to various case

`cl|case_lower/[regex]`

`cu|case_upper/[regex]`

`cf|case_first/[regex]`

`cc|case_camel/[regex]`

`cs|case_snake/[regex]`

Examples:

```sh
# lowercase the whole line
printf 'Hello WORLD\n' | ./led 'cl/'

# uppercase the whole line
printf 'Hello world\n' | ./led 'cu/'

# capitalize the first character and lowercase the rest
printf 'hELLO\n' | ./led 'cf/'

# convert space-separated words to camel case
printf 'hello world\n' | ./led 'cc/'

# convert space-separated words to snake case
printf 'Hello World\n' | ./led 'cs/'
```

### Quote functions

Quote and unquote if needed.

`qt|quote_simple/[regex]`

`qtd|quote_double/[regex]`

`qtb|quote_back/[regex]`

`qtr|quote_remove/[regex]`

Examples:

```sh
# surround with single, double, or backtick quotes
printf 'hello world\n' | ./led 'qt/'
printf 'hello world\n' | ./led 'qtd/'
printf 'hello world\n' | ./led 'qtb/'

# remove matching outer quotes
printf '"quoted"\n' | ./led 'qtr/'
```

### Trim functions

`tm|trim/[regex]`

`tml|trim_left/[regex]`

`tmr|trim_right/[regex]`

Examples:

```sh
# trim spaces on both sides
printf '  hello  \n' | ./led 'tm/'

# trim leading spaces only
printf '  hello  \n' | ./led 'tml/'

# trim trailing spaces only
printf '  hello  \n' | ./led 'tmr/'
```

### Split functions

 split line with given separators

`sp|split/[regex]/<sep_chars>`

split line with comma separators

`spc|split_csv/[regex]`

split line with space separators

`sps|split_space/[regex]`

split line with space and comma separators

`spm|split_mixed/[regex]`

Examples:

```sh
# split on colon characters
printf 'a:b:c\n' | ./led 'sp//:/'

# split on commas or semicolons
printf 'a,b;c\n' | ./led 'spc/'

# split on spaces, tabs, or newlines
printf 'a b\tc\n' | ./led 'sps/'

# split on commas, semicolons, or whitespace
printf 'a,b c\n' | ./led 'spm/'
```

### Revert function

revert the char order of the line

`rv|revert/[regex]`

Examples:

```sh
# reverse characters in the whole line
printf 'abc123\n' | ./led 'rv/'

# reverse only a matching zone
printf 'abc123\n' | ./led 'rv/[0-9]+/'
```

### Field functions

 Extract fields of a line.

`fld|field/[regex]/<N>/<sep_chars>[/count]`

`flc|field_csv/[regex]/<N>[/count]`

`fls|field_space/[regex]/<N>[/count]`

`flm|field_mixed/[regex]/<N>[/count]`

- N: field offset (zero-based; 0 is the first field); if omitted, 0 is used.
- sep: separator chars
- count: not yet implemented; intended to extract `count` fields starting at field N, separated by a space (count = 1 by default)

Examples:

```sh
# extract the third colon-separated field (zero-based index 2)
printf 'alice:30:paris\n' | ./led 'fld//2/:/'

# extract the second comma/semicolon-separated field
printf 'red,green;blue\n' | ./led 'flc//1/'

# extract the second whitespace-separated field
printf 'one  two   three\n' | ./led 'fls//1/'

# extract the second comma/space-separated field
printf 'one, two three\n' | ./led 'flm//1/'
```

### Key/value function

Extract values of key/value entries from the matching zone.

`kv|key_value/[regex]/<key>,<key>[/<sep>]`

- keys: comma-separated list of keys to extract, in the requested order
- sep: key/value separator string; if omitted or made only of spaces/tabs, any run of spaces/tabs separates key and value (default)
- leading spaces/tabs before a key are ignored; with an explicit separator, spaces/tabs before and after it are ignored
- a key matches the first non-blank token of a line (or of the matching zone); its value runs from the first non-blank after the separator to the end of that line
- the first matching entry is used for each key; missing keys are skipped
- multiple values are output one per line
- use packed mode `-p` to search a whole multi-line block or file

Examples:

```sh
# password value from key=value or key = value
./led 'kv//password/='

# username and password from a packed multi-line record (separate output lines)
git credential fill | ./led -p 'kv//username,password/='

# blank separator by default (e.g. ssh_config entries)
./led -p 'kv//HostName,User,Port' -f ~/.ssh/config

# custom key/value separator, blanks around it are ignored
./led -p 'kv//user,role/:' -f config.txt
```

### Base64 encoding functions

 encode/decode lines.
 This function can work with `-p` packed mode to encode a block of lines or a whole file.

`b64e|base64_encode/[regex]`

`b64d|base64_decode/[regex]`

Examples:

```sh
# encode a line
printf 'hello\n' | ./led 'b64e/'

# decode a line
printf 'aGVsbG8=\n' | ./led 'b64d/'

# encode a packed multi-line block as one base64 string
printf 'hello\nworld\n' | ./led -p 'b64e/'
```

### Url encoding function

 URL encode line or part of line.

`urle|url_encode/[regex]`

Examples:

```sh
# percent-encode spaces, slashes, and UTF-8 bytes
printf 'hello world/é\n' | ./led 'urle/'
```

### Shell escaping functions

 Escape chars for shell executions.

`she|shell_escape/[regex]`

`shu|shell_unescape/[regex]`

Examples:

```sh
# escape spaces and shell metacharacters
printf '%s\n' 'a b$c' | ./led 'she/'

# restore one escaped character
printf '%s\n' 'a\ b' | ./led 'shu/'
```

### Path functions

Modify path in a line.

`rp|realpath/[regex]`

`dn|dirname/[regex]`

`bn|basename/[regex]`

Examples:

```sh
# canonicalize an existing path
printf '/tmp/../tmp\n' | ./led 'rp/'

# extract the directory part
printf '/home/user/docs/file.txt\n' | ./led 'dn/'

# extract the file name part
printf '/home/user/docs/file.txt\n' | ./led 'bn/'
```

### File name functions

Modify file name in a line, path prefix is not modified.

`fnl|fname_lower/[regex]`

`fnu|fname_upper/[regex]`

`fnc|fname_camel/[regex]`

`fns|fname_snake/[regex]`

Examples:

```sh
# lowercase and simplify the filename part
printf '/home/user/My File.TXT\n' | ./led 'fnl/'

# uppercase and simplify the filename part
printf '/home/user/My File.TXT\n' | ./led 'fnu/'

# convert the filename part to camel case
printf '/home/user/my file-name.txt\n' | ./led 'fnc/'

# convert the filename part to snake case
printf '/home/user/My File-Name.TXT\n' | ./led 'fns/'
```

### Randomize functions

Generate randomized characters

`rzn|randomize_num/[regex]`

`rza|randomize_alpha/[regex]`

`rzan|randomize_alnum/[regex]`

`rzh|randomize_hexa/[regex]`

`rzm|randomize_mixed/[regex]`

Examples:

```sh
# randomize digits
printf '12345\n' | ./led 'rzn/'

# randomize ASCII letters
printf 'abcde\n' | ./led 'rza/'

# randomize alphanumeric characters
printf 'abc123\n' | ./led 'rzan/'

# randomize uppercase hexadecimal digits
printf 'abcdef\n' | ./led 'rzh/'

# randomize using mixed symbols and alphanumerics
printf 'abc123\n' | ./led 'rzm/'
```

### Generate chars function

Generate randomized characters

`gen|generate/[regex]/<char>[/N]`

- char: the character to repeat
- N: repeated char count; if omitted or 0, generate one char for each character of the matching zone

Examples:

```sh
# repeat '*' for each character in the line
printf 'abc\n' | ./led 'gen//*'

# generate a fixed five-character string
printf 'abc\n' | ./led 'gen//*/5'
```

### Range function

Extract a range of characters in the line

`rn|range_sel/[regex]/N[/C]`

Extract all characters in the line except for the range given

`rnu|range_unsel/[regex]/N[/C]`

- N: start offset (zero-based; if N is negative, it is relative to the end of line)
- C: character count; if omitted, select until the end of line

Examples:

```sh
# keep three characters starting at offset 2
printf 'abcdef\n' | ./led 'rn//2/3'

# keep two characters starting three from the end
printf 'abcdef\n' | ./led 'rn//-3/2'

# remove three characters starting at offset 2
printf 'abcdef\n' | ./led 'rnu//2/3'

# remove two characters starting three from the end
printf 'abcdef\n' | ./led 'rnu//-3/2'
```

### Register functions

Registering line or part of line into one or more temporary registers (0 to 9)
A register can be used in a substitute replace string with `$R` or `$R<N>` notation (N = 0..9).

`r|register/[regex][/N]`

- without N: each capture of the regex is copied into subsequent register IDs
- N: the last matched capture group (or whole match if there is no capture) is copied in the given register ID

`r/` => all the line into R0

`r/=(\w+)/` => all the matching zone into R0, first captured group into R1

`r/=(\w+)/2` => first captured group of line into R2

`r//1` => all the line into R1

`r/(\w+),(\w+)/` => all the matching zone into R0, first capture into R1, second capture into R2

Examples:

```sh
# store the whole line in R0
printf 'hello\n' | ./led 'r/'

# store the whole line in R1
printf 'hello\n' | ./led 'r//1'

# store the last captured group in R2 and substitute it
printf 'user=alice\n' | ./led 'r/=(\w+)/2' 's//hello $R2/'

# store the whole match in R0 and capture groups in R1, R2, ...
printf 'user=alice\n' | ./led 'r/=(\w+)/' 's//$R0:$R1/'
```

Copy a register value (or part of the value) to line

`rr|register_recall/[regex][/N]`

- `[regex]`: regex to copy only a part of the register value
- `N`: the register ID to be copied, 0 if not defined.

`rr/` => R0 copied to the current line

`rr//1` => R1 copied to the current line

`rr/=(\w+)/1` => first captured group of R1 copied to the current line

Examples:

```sh
# recall R1 to the current line
printf 'user=alice\n' | ./led 'r/=(\w+)/1' 'rr//1'

# capture only the value part of R1
printf 'user=alice\n' | ./led 'r//1' 'rr/=(.+)/1'
```

## OPTIONS

### Selector options

- `-n` invert selection
- `-p` pack contiguous selected lines in one multi-line before function processing (does not imply `PCRE2_DOTALL`; use `(?s)` or the substitute `s` option for `.` to match newlines)
- `-s` output only selected

### Processor options

- `-m` output only the processed matching zone when a function regex is used

### File options

- `-f` read file names (paths) from STDIN instead of content, or from command line if followed by arguments as file names (file section)
- `-U` (not implemented yet): when combined with `-F`, also output unchanged file names

The following file options write filenames to STDOUT instead of file content. This allows advanced pipe mode on chained led invocations on multiple given files from STDIN. `-F` and `-D` require input file names (`-f` with file names or a piped file list); `-W` and `-A` also work with piped content.

- `-F` change each input file inplace.
- `-W<path>` write content to a fixed file
- `-A<path>` append content to a fixed file
- `-E<ext>`  write content to <file>.ext
- `-D<dir>`  write to same file names in a given target dir.

### Execution option

- `-X` execute each line (after processing) instead of output.

### Global options

- `-v` verbose to STDERR
- `-r` report to STDERR
- `-q` quiet, do not output anything (exit code only) (not implemented yet)
- `-e` filter read blank lines
- `-x` exit code on output value (`LED_SUCCESS` = output not empty, `LED_NO_RESULT` = output empty, `LED_ERR_*` = error)
- `-h` display help

## EXIT CODES

Exit code constants are defined in `led.h` under LED error management.

Standard mode:
- `LED_SUCCESS` (0) = match found or change done
- `LED_NO_RESULT` (1) = no match found and no change done

On value mode (`-x` option):
- `LED_SUCCESS` (0) = output not empty
- `LED_NO_RESULT` (1) = output empty

Errors (both modes):
- `LED_ERR_ARG` (2) = argument error
- `LED_ERR_PCRE` (3) = PCRE error
- `LED_ERR_FILE` (4) = file error
- `LED_ERR_INTERNAL` (5) = internal error

## EXAMPLES

### "grep" like

`cat file.txt | led <regex>`

`led <regex> -f file.txt`

### "sed" like for simple substitute

`led s/<regex>/<replace> -f file.txt`

`cat file.txt | led s/<regex>/<replace> -Wfile-changed.txt`

### change in-place:

`led s/<regex>/<replace> -F -f file.txt`

### massive multi change inplace:

`ls -1 *.txt | led s/<regex>/<replace> s/<regex>/<replace>  ... -F -f`

### massive command execution (rename files in camel case)

`find /path/to/dir -type f | led she/ r/ shu/ fnc/ 's//mv $R $0' -X`

## STATUS

- Some documented options are not all implemented yet.
- Tests coverage is not fully completed (in progress).

Global current status is unstable.

## FUTURE PLANS

- Add hash and encryption functions
- Add negative shift on line selection
- Provide a debian package
- re-write **led** in Rust !

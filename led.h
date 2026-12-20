/***************************************************************************
 Copyright (C) 2024 - Olivier ROUITS <olivier.rouits@free.fr>

 This library is free software; you can redistribute it and/or
 modify it under the terms of the GNU Lesser General Public
 License as published by the Free Software Foundation; either
 version 2.1 of the License, or any later version.

 This library is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 Lesser General Public License for more details.

 You should have received a copy of the GNU Lesser General Public
 License along with this library; if not, write to the Free Software
 Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301
 USA
 ***************************************************************************/

#include <limits.h>
#include <unistd.h>
#include <string.h>
#include <ctype.h>
#include <locale.h>
#include <stdlib.h>
#include <stdarg.h>
#include <stdio.h>
#include <libgen.h>
#include <stdbool.h>
#include <stdint.h>

#ifdef WIN32
#define realpath(N,R) _fullpath((R),(N),PATH_MAX)
#endif

#define PCRE2_CODE_UNIT_WIDTH 8
#include <pcre2.h>

//-----------------------------------------------
// LED error management
//-----------------------------------------------
#define LED_SUCCESS 0
#define LED_NO_RESULT 1
#define LED_ERR_ARG 2
#define LED_ERR_PCRE 3
#define LED_ERR_FILE 4
#define LED_ERR_INTERNAL 5

#define LED_MSG_MAX 0x1000

void led_assert(bool cond, int code, const char* message, ...);
void led_assert_pcre(int rc);
void led_debug(const char* message, ...);

//------------------------------------------------------------------------------
// generic loops
//------------------------------------------------------------------------------

#define led_foreach_char(STR) \
    for (struct{size_t i; char c;} foreach = {0, (STR)[0]};\
        foreach.c;\
        foreach.c = (STR)[++foreach.i])

#define led_foreach_int_range(START, STOP) \
    for (struct{size_t i;} foreach = {0};\
        foreach.i < (size_t)STOP;\
        foreach.i++)

#define led_foreach_int(LEN) led_foreach_int_range(0, LEN)

#define led_foreach_pval_len(ARRAY, LEN) \
    for (struct{size_t i; typeof(*(ARRAY))* pval;} foreach = {0, ARRAY};\
        foreach.i < LEN;\
        foreach.pval = &((ARRAY)[++foreach.i]))

#define led_foreach_pval(ARRAY) led_foreach_pval_len(ARRAY, sizeof(ARRAY)/sizeof(*(ARRAY)))

#define led_foreach_val_len(ARRAY, LEN) \
    for (struct{size_t i; typeof(*(ARRAY)) val;} foreach = {0, ARRAY[0]};\
        foreach.i < LEN;\
        foreach.val = (ARRAY)[++foreach.i])

#define led_foreach_val(ARRAY) led_foreach_val_len(ARRAY, sizeof(ARRAY)/sizeof(*(ARRAY)))

//------------------------------------------------------------------------------
// LED UTF8 support
//------------------------------------------------------------------------------

typedef uint32_t led_uchar_t;

#define led_foreach_uchar(STR) \
    for (struct{size_t i; led_uchar_t uc; size_t uc_len;} foreach = {0, led_uchar_of_str(STR), led_uchar_size_str(STR)};\
        foreach.uc;\
        foreach.i += foreach.uc_len, foreach.uc_len = led_uchar_from_str(STR + foreach.i, &foreach.uc ))

extern const size_t led_uchar_size_table[];

// extract the low ASCII byte from a packed UTF-8 character
inline char led_uchar_to_char(led_uchar_t uc) {
    return (char)(uc & 0xFF);
}

// return the UTF-8 byte length of the leading character in a string
inline size_t led_uchar_size_str(const char* str) {
    return led_uchar_size_table[(((uint8_t *)(str))[0] & 0xFF) >> 4];
}

// return the byte length of a packed UTF-8 character
inline size_t led_uchar_size(led_uchar_t uc) {
    return 1 + ((uc & 0x8000)>>15) + ((uc & 0x800000)>>23) + ((uc & 0x80000000)>>31);
}

// check whether a byte is a UTF-8 continuation byte
inline bool led_uchar_iscont(char c) {
    return (c & 0xC0) == 0x80;
}

// return the byte offset after the character at idx
inline size_t led_uchar_pos_next(const char* str, size_t idx) {
    return idx + led_uchar_size_str(str + idx);
}

// return the byte offset of the character ending before idx
inline size_t led_uchar_pos_prev(const char* str, size_t idx) {
    if (idx)
        for (idx--; idx && led_uchar_iscont(str[idx]); idx--);
    return idx;
}

// check whether a packed character is alphanumeric (low byte)
inline bool led_uchar_isalnum(led_uchar_t uc) {
    return isalnum(led_uchar_to_char(uc));
}

// check whether a packed character is a digit (low byte)
inline bool led_uchar_isdigit(led_uchar_t uc) {
    return isdigit(led_uchar_to_char(uc));
}

// check whether a packed character is whitespace (low byte)
inline bool led_uchar_isspace(led_uchar_t uc) {
    return isspace(led_uchar_to_char(uc));
}

// check whether a packed character is blank space or tab (low byte)
inline bool led_uchar_isblank(led_uchar_t uc) {
    return isblank(led_uchar_to_char(uc));
}

// convert an uppercase ASCII packed character to lowercase
inline led_uchar_t led_uchar_tolower(led_uchar_t uc) {
    if (uc >= 'A' && uc <= 'Z') uc = tolower(led_uchar_to_char(uc));
    return uc;
}
// convert a lowercase ASCII packed character to uppercase
inline led_uchar_t led_uchar_toupper(led_uchar_t uc) {
    if (uc >= 'a' && uc <= 'z') uc = toupper(led_uchar_to_char(uc));
    return uc;
}

size_t led_uchar_to_str(char* str, led_uchar_t uc);
size_t led_uchar_from_str(const char* str, led_uchar_t* puchar);

// read a packed UTF-8 character from a NUL-terminated string
inline led_uchar_t led_uchar_of_str(const char* str) {
    led_uchar_t uc;
    led_uchar_from_str(str, &uc);
    return uc;
}

// check whether a packed character appears in a NUL-terminated string
inline bool led_uchar_in_str(led_uchar_t uc, const char* str) {
    led_foreach_uchar(str)
        if (uc == foreach.uc) return true;
    return false;
}

/* codepoints UFT-8 functions are not necessary but we let it if needed.

bool led_uchar_isvalid(led_uchar_t uc);
led_uchar_t led_uchar_encode(uint32_t code);
uint32_t led_uchar_decode(led_uchar_t uc);

*/

//------------------------------------------------------------------------------
// Led poor & simple string management without any memory allocation.
// Led strings only wraps buffers declared statically or in the stack
// to make utf-8 string management easyer.
//------------------------------------------------------------------------------

typedef struct {
    char* str;
    size_t len;
    size_t size;
} led_str_t;

#define led_str_init_buf(VAR,BUF) led_str_init(VAR,BUF,sizeof(BUF))
#define led_str_init_str(VAR,STR) led_str_init(VAR,(char*)STR,0)

#define led_str_decl_str(VAR,STR) \
    led_str_t VAR; \
    led_str_init_str(&VAR,STR)

#define led_str_decl(VAR,LEN) \
    led_str_t VAR; \
    char VAR##_buf[LEN]; \
    VAR##_buf[0] = '\0'; \
    led_str_init_buf(&VAR,VAR##_buf)

#define led_str_decl_cpy(VAR,SRC) \
    led_str_t VAR; \
    char VAR##_buf[(SRC).len + 1]; \
    VAR##_buf[0] = '\0'; \
    led_str_init(&VAR, VAR##_buf, sizeof(VAR##_buf)); \
    led_str_cpy(&VAR, &(SRC))

#define led_str_foreach_char_zn(VAR, START, STOP) \
    for (struct{size_t i; char c;} foreach = {START, led_str_str(VAR)[START]};\
        foreach.i < STOP;\
        foreach.c = led_str_str(VAR)[++foreach.i])

#define led_str_foreach_char(VAR) led_str_foreach_char_zn(VAR, 0, led_str_len(VAR))

#define led_str_foreach_uchar_zn(VAR, START, STOP) \
    for (struct{size_t i; size_t i_next; led_uchar_t uc; size_t uc_count; size_t uc_size;} foreach = {START, led_str_pos_uchar_next(VAR, START), led_str_uchar_at(VAR, START), 1, led_str_uchar_size_at(VAR, START)};\
        foreach.i < STOP;\
        foreach.i = foreach.i_next, foreach.uc = led_str_uchar_next(VAR, foreach.i_next, &foreach.i_next), foreach.uc_count++, foreach.uc_size = foreach.i_next - foreach.i)

#define led_str_foreach_uchar(VAR) led_str_foreach_uchar_zn(VAR, 0, led_str_len(VAR))

#define led_str_foreach_uchar_zn_r(VAR, START, STOP) \
    for (struct{size_t i; size_t i_next; led_uchar_t uc; size_t uc_count; size_t uc_size;} foreach = {led_str_pos_uchar_prev(VAR, STOP), STOP, led_str_uchar_prev(VAR, STOP, NULL), 1, STOP - led_str_pos_uchar_prev(VAR, STOP)};\
        foreach.i_next > START;\
        foreach.i_next = foreach.i, foreach.uc = led_str_uchar_prev(VAR, foreach.i, &foreach.i), foreach.uc_count++, foreach.uc_size = foreach.i_next - foreach.i)

#define led_str_foreach_uchar_r(VAR) led_str_foreach_uchar_zn_r(VAR, 0, led_str_len(VAR))

// return the stored byte length of a string view
inline size_t led_str_len(led_str_t* lstr) {
    return lstr->len;
}

// return the mutable buffer pointer of a string view
inline char* led_str_str(led_str_t* lstr) {
    return lstr->str;
}

// return the buffer capacity of a string view
inline size_t led_str_size(led_str_t* lstr) {
    return lstr->size;
}

// check whether a string view holds a non-NULL buffer
inline bool led_str_isinit(led_str_t* lstr) {
    return lstr->str != NULL;
}

// check whether a string view is initialized and empty
inline bool led_str_isempty(led_str_t* lstr) {
    return led_str_isinit(lstr) && lstr->len == 0;
}

// check whether a string view is initialized with content
inline bool led_str_iscontent(led_str_t* lstr) {
    return led_str_isinit(lstr) && lstr->len > 0;
}

// check whether a string view has no room for another byte
inline bool led_str_isfull(led_str_t* lstr) {
    return led_str_isinit(lstr) && lstr->len + 1 == lstr->size;
}

// zero all fields of a string view without freeing memory
inline led_str_t* led_str_reset(led_str_t* lstr) {
    memset(lstr, 0, sizeof(*lstr));
    return lstr;
}

led_str_t* led_str_init(led_str_t* lstr, char* buf, size_t size);

// clear a string view in place while keeping its buffer
inline led_str_t* led_str_empty(led_str_t* lstr) {
    lstr->str[0] = '\0';
    lstr->len = 0;
    return lstr;
}

// alias another string view without copying its buffer
inline led_str_t* led_str_clone(led_str_t* lstr, led_str_t* lstr_src) {
    lstr->str = lstr_src->str;
    lstr->len = lstr_src->len;
    lstr->size = lstr_src->size;
    return lstr;
}

// copy a string view into existing storage, truncating if needed
// requires a preallocated destination buffer and always NUL-terminates
inline led_str_t* led_str_cpy(led_str_t* lstr, led_str_t* lstr_src) {
    lstr->len = 0;
    led_str_foreach_char(lstr_src)
        if (lstr->len+1 < lstr->size )
            lstr->str[lstr->len++] = foreach.c;
        else break;
    lstr->str[lstr->len] = '\0';
    return lstr;
}

// copy a NUL-terminated string into existing storage, truncating if needed
inline led_str_t* led_str_cpy_str(led_str_t* lstr, const char* str) {
    lstr->len = 0;
    led_foreach_char(str)
        if (lstr->len+1 < lstr->size )
            lstr->str[lstr->len++] = foreach.c;
        else break;
    lstr->str[lstr->len] = '\0';
    return lstr;
}

// append a string view to existing storage, truncating if needed
inline led_str_t* led_str_app(led_str_t* lstr, led_str_t* lstr_src) {
    led_str_foreach_char(lstr_src)
        if (lstr->len+1 < lstr->size )
            lstr->str[lstr->len++] = foreach.c;
        else break;
    lstr->str[lstr->len] = '\0';
    return lstr;
}

// append a NUL-terminated string to existing storage, truncating if needed
inline led_str_t* led_str_app_str(led_str_t* lstr, const char* str) {
    led_foreach_char(str)
        if (lstr->len+1 < lstr->size )
            lstr->str[lstr->len++] = foreach.c;
        else break;
    lstr->str[lstr->len] = '\0';
    return lstr;
}

// append a byte range from a string view, truncating if needed
inline led_str_t* led_str_app_zn(led_str_t* lstr, led_str_t* lstr_src, size_t start, size_t stop) {
    led_str_foreach_char_zn(lstr_src, start, stop)
        if (lstr->len+1 < lstr->size )
            lstr->str[lstr->len++] = foreach.c;
        else break;
    lstr->str[lstr->len] = '\0';
    return lstr;
}

// append one packed UTF-8 character if capacity allows
inline led_str_t* led_str_app_uchar(led_str_t* lstr, led_uchar_t uc) {
    size_t uc_size = led_uchar_size(uc);
    if (lstr->len + uc_size < lstr->size) {
        led_uchar_to_str(lstr->str + lstr->len, uc);
        lstr->len += uc_size;
        lstr->str[lstr->len] = '\0';
    }
    return lstr;
}

// remove a trailing packed character when it equals uc
inline led_str_t* led_str_trunk_uchar(led_str_t* lstr, led_uchar_t uc) {
    size_t idx = led_uchar_pos_prev(lstr->str, lstr->len);
    if (uc == led_uchar_of_str(lstr->str + idx)) {
        lstr->len = idx;
        lstr->str[lstr->len] = '\0';
    }
    return lstr;
}

// remove the last UTF-8 character from a string view
inline led_str_t* led_str_trunk_uchar_last(led_str_t* lstr) {
    while ( lstr->len > 0 && led_uchar_iscont(--(lstr->len)) );
    lstr->str[lstr->len] = '\0';
    return lstr;
}

// truncate a string view to at most len bytes
inline led_str_t* led_str_trunk(led_str_t* lstr, size_t len) {
    if (len < lstr->len) {
        lstr->len = len;
        lstr->str[lstr->len] = '\0';
    }
    return lstr;
}

// remove up to len bytes from the end of a string view
inline led_str_t* led_str_trunk_end(led_str_t* lstr, size_t len) {
    if (len < lstr->len) {
        lstr->len -= len;
        lstr->str[lstr->len] = '\0';
    }
    return lstr;
}

// trim trailing whitespace from a string view in place
inline led_str_t* led_str_rtrim(led_str_t* lstr) {
    while (lstr->len > 0 && isspace(lstr->str[lstr->len-1])) lstr->len--;
    lstr->str[lstr->len] = '\0';
    return lstr;
}

// trim leading whitespace from a string view in place
inline led_str_t* led_str_ltrim(led_str_t* lstr) {
    size_t i=0,j=0;
    for (; i < lstr->len && isspace(lstr->str[i]); i++);
    for (; i < lstr->len; i++,j++) lstr->str[j] = lstr->str[i];
    lstr->len = j;
    lstr->str[lstr->len] = '\0';
    return lstr;
}

// trim whitespace from both ends of a string view in place
inline led_str_t* led_str_trim(led_str_t* lstr) {
    return led_str_ltrim(led_str_rtrim(lstr));
}

led_str_t* led_str_cut_next(led_str_t* lstr, led_uchar_t uc, led_str_t* stok);

// return the packed UTF-8 character at byte offset idx
inline led_uchar_t led_str_uchar_at(led_str_t* lstr, size_t idx) {
    if (led_uchar_iscont(lstr->str[idx])) return '\0';
    led_uchar_t uc;
    led_uchar_from_str(lstr->str + idx, &uc);
    return uc;
}

// return the UTF-8 byte size of the character at idx
inline size_t led_str_uchar_size_at(led_str_t* lstr, size_t idx) {
    return idx <= lstr->len ? led_uchar_size_str(lstr->str + idx): 0;
}

// return the first packed UTF-8 character of a string view
inline led_uchar_t led_str_uchar_first(led_str_t* lstr) {
    return led_str_uchar_at(lstr, 0);
}

// return the last packed UTF-8 character of a string view
inline led_uchar_t led_str_uchar_last(led_str_t* lstr) {
    size_t idx = led_uchar_pos_prev(lstr->str, lstr->len);
    return led_uchar_of_str(lstr->str + idx);
}

// read the character at idx and optionally advance newidx
inline led_uchar_t led_str_uchar_next(led_str_t* lstr, size_t idx, size_t* newidx) {
    led_uchar_t uc;
    size_t ucharlen = led_uchar_from_str(lstr->str + idx, &uc);
    if (newidx) *newidx += ucharlen;
    return uc;
}

// return the byte offset after the character at idx
inline size_t led_str_pos_uchar_next(led_str_t* lstr, size_t idx) {
    return led_uchar_pos_next(lstr->str, idx);
}

// read the character before idx and optionally set newidx to its start
inline led_uchar_t led_str_uchar_prev(led_str_t* lstr, size_t idx, size_t* newidx) {
    idx = led_uchar_pos_prev(lstr->str, idx);
    if (newidx) *newidx = idx;
    return led_uchar_of_str(lstr->str + idx);
}

// return the byte offset before the character ending at idx
inline size_t led_str_pos_uchar_prev(led_str_t* lstr, size_t idx) {
    return led_uchar_pos_prev(lstr->str, idx);
}


// return the nth 1-based packed character of a string view
inline led_uchar_t led_str_uchar_n(led_str_t* lstr, size_t n) {
    led_str_foreach_uchar(lstr)
        if (foreach.uc_count == n)
            return foreach.uc;
    return '\0';
}
// return a pointer to byte offset idx or NULL inside a continuation byte
inline char* led_str_str_at(led_str_t* lstr, size_t idx) {
    if (led_uchar_iscont(lstr->str[idx])) return '\0';
    return lstr->str + idx;
}

// compare two string views for byte equality
inline bool led_str_equal(led_str_t* lstr1, led_str_t* lstr2) {
    return lstr1->len == lstr2->len && strcmp(lstr1->str, lstr2->str) == 0;
}

// compare a string view to a NUL-terminated string
inline bool led_str_equal_str(led_str_t* lstr, const char* str) {
    return strcmp(lstr->str, str) == 0;
}

// compare a string suffix at idx to a NUL-terminated string
inline bool led_str_equal_str_at(led_str_t* lstr, const char* str, size_t idx) {
    if ( idx > lstr->len ) return false;
    return strcmp(lstr->str + idx, str) == 0;
}

// check whether lstr1 contains lstr2 starting at byte offset start
inline bool led_str_startswith_at(led_str_t* lstr1, led_str_t* lstr2, size_t start) {
    led_str_foreach_char(lstr2) {
        size_t i = foreach.i + start;
        if (i >= led_str_len(lstr1) || foreach.c != led_str_str(lstr1)[i]) return false;
    }
    return true;
}

// check whether lstr1 starts with lstr2
inline bool led_str_startswith(led_str_t* lstr1, led_str_t* lstr2) {
    return led_str_startswith_at(lstr1, lstr2, 0);
}

// check whether a string view starts with a C string at byte offset start
inline bool led_str_startswith_str_at(led_str_t* lstr, const char* str, size_t start) {
    led_str_decl_str(lstr2, str);
    return led_str_startswith_at(lstr, &lstr2, start);
}

// check whether a string view starts with a C string
inline bool led_str_startswith_str(led_str_t* lstr, const char* str) {
    return led_str_startswith_str_at(lstr, str, 0);
}

// find a packed character in a byte range or return string length
inline size_t led_str_find_uchar_zn(led_str_t* lstr, led_uchar_t uc, size_t start, size_t stop) {
    led_str_foreach_uchar_zn(lstr, start, stop)
        if (foreach.uc == uc) return foreach.i;
    return led_str_len(lstr);
}

// find a packed character in a string view or return string length
inline size_t led_str_find_uchar(led_str_t* lstr, led_uchar_t uc) {
    return led_str_find_uchar_zn(lstr, uc, 0, lstr->len);
}

// find the first non-blank character in a byte range
// clamps bounds to the string and returns stop when only blanks remain
inline size_t led_str_find_notblank_zn(led_str_t* lstr, size_t start, size_t stop) {
    if (!led_str_isinit(lstr)) return start;
    if (start > lstr->len) start = lstr->len;
    if (stop > lstr->len) stop = lstr->len;
    if (start >= stop) return stop;
    led_str_foreach_uchar_zn(lstr, start, stop)
        if (!led_uchar_isblank(foreach.uc)) return foreach.i;
    return stop;
}

// check whether a byte range contains only blanks or is empty
inline bool led_str_isblank_zn(led_str_t* lstr, size_t start, size_t stop) {
    return led_str_find_notblank_zn(lstr, start, stop) >= stop;
}

// return the byte offset of the next newline or stop if none
// clamps bounds to the string and never scans past stop
inline size_t led_str_line_stop(led_str_t* lstr, size_t start, size_t stop) {
    if (!led_str_isinit(lstr)) return start;
    if (start > lstr->len) start = lstr->len;
    if (stop > lstr->len) stop = lstr->len;
    if (start >= stop) return stop;
    size_t pos = led_str_find_uchar_zn(lstr, '\n', start, stop);
    return pos < stop ? pos : stop;
}

// find a packed character in reverse within a byte range or return string length
inline size_t led_str_rfind_uchar_zn(led_str_t* lstr, led_uchar_t uc, size_t start, size_t stop) {
    led_str_foreach_uchar_zn_r(lstr, start, stop)
        if (foreach.uc == uc) return foreach.i;
    return led_str_len(lstr);
}

// find a packed character in reverse within a string view or return string length
inline size_t led_str_rfind_uchar(led_str_t* lstr, led_uchar_t uc) {
    return led_str_rfind_uchar_zn(lstr, uc, 0, lstr->len);
}

// check whether a string view contains a packed character
inline bool led_str_has_uchar(led_str_t* lstr, led_uchar_t uc) {
    return led_str_find_uchar(lstr, uc) < lstr->len;
}

// find a substring view and return its first byte offset or string length
inline size_t led_str_find(led_str_t* lstr, led_str_t* lstr_sub) {
    size_t isub=0;
    led_str_foreach_char(lstr)
        if (isub == lstr_sub->len)
            return foreach.i - isub;
        else if (lstr_sub->str[isub] == foreach.c)
            isub++;
        else {
            foreach.i -= isub;
            isub = 0;
        }
    return lstr->len;
}

// find a C substring and return its first byte offset or string length
inline size_t led_str_find_str(led_str_t* lstr, const char* str_sub) {
    size_t isub=0;
    led_str_foreach_char(lstr)
        if (!str_sub[isub])
            return foreach.i - isub;
        else if (str_sub[isub] == foreach.c)
            isub++;
        else {
            foreach.i -= isub;
            isub = 0;
        }
    return lstr->len;
}

// replace a string view with the libgen basename of its buffer
inline led_str_t* led_str_basename(led_str_t* lstr) {
    lstr->str = basename(lstr->str);
    lstr->len = strlen(lstr->str);
    lstr->size = lstr->len + 1;
    return lstr;
}

// replace a string view with the libgen dirname of its buffer
inline led_str_t* led_str_dirname(led_str_t* lstr) {
    lstr->str = dirname(lstr->str);
    lstr->len = strlen(lstr->str);
    lstr->size = lstr->len + 1;
    return lstr;
}

//-----------------------------------------------
// LED string pcre management
//-----------------------------------------------

#define LED_RGX_NO_MATCH 0
#define LED_RGX_STR_MATCH 1
#define LED_RGX_GROUP_MATCH 2

extern pcre2_code* LED_REGEX_ALL_LINE;
extern pcre2_code* LED_REGEX_BLANK_LINE;
extern pcre2_code* LED_REGEX_INTEGER;
extern pcre2_code* LED_REGEX_PLUS_INTEGER;
extern pcre2_code* LED_REGEX_GT_INTEGER;
extern pcre2_code* LED_REGEX_REGISTER;
extern pcre2_code* LED_REGEX_FUNC;
extern pcre2_code* LED_REGEX_FUNC2;
extern pcre2_code* LED_REGEX_ARG_OPTION;

void led_regex_init();
void led_regex_free();

pcre2_code* led_regex_compile(const char* pat, size_t opt);
bool led_str_match(led_str_t* lstr, pcre2_code* regex);
bool led_str_match_offset_group(led_str_t* lstr, pcre2_code* regex, int group, size_t* pzone_start, size_t* pzone_stop);
bool led_str_match_offset(led_str_t* lstr, pcre2_code* regex, size_t* pzone_start, size_t* pzone_stop);
bool led_str_match_offset_selected(led_str_t* lstr, pcre2_code* regex, size_t* pzone_start, size_t* pzone_stop);

// compile a string view as a PCRE2 UTF-8 regex
inline pcre2_code* led_str_regex_compile(led_str_t* pat, size_t opt) {
    return led_regex_compile(pat->str, opt);
}


// check whether a string view is empty or contains only blanks
inline bool led_str_isblank(led_str_t* lstr) {
    return led_str_isblank_zn(lstr, 0, lstr->len);
}

//-----------------------------------------------
// LED constants
//-----------------------------------------------

#define LED_BUF_MIN 0x1000 //4KB initial/minimum line buffer capacity
#define LED_FARG_MAX 3
#define LED_SEL_MAX 2
#define LED_FUNC_MAX 16
#define LED_FNAME_MAX 0x1000
#define LED_REG_MAX 10
#define LED_LINE_TMP_MAX 2

#define SEL_TYPE_NONE 0
#define SEL_TYPE_REGEX 1
#define SEL_TYPE_LINE 2
#define SEL_TYPE_COUNT 3
#define SEL_COUNT 2

#define LED_EXIT_STD 0
#define LED_EXIT_VAL 1

#define LED_INPUT_STDIN 0
#define LED_INPUT_FILE 1

#define LED_OUTPUT_STDOUT 0
#define LED_OUTPUT_FILE_INPLACE 1
#define LED_OUTPUT_FILE_WRITE 2
#define LED_OUTPUT_FILE_APPEND 3
#define LED_OUTPUT_FILE_NEWEXT 4
#define LED_OUTPUT_FILE_DIR 5

#define ARGS_SEC_SELECT 0
#define ARGS_SEC_FUNCT 1
#define ARGS_SEC_FILES 2

//-----------------------------------------------
// LED line management
//-----------------------------------------------

typedef struct {
    led_str_t lstr;
    char* buf;
    size_t cap;
    size_t zone_start;
    size_t zone_stop;
    bool selected;
} led_line_t;

led_line_t* led_line_resize(led_line_t* pline, size_t size);
led_line_t* led_line_ensure(led_line_t* pline, size_t needed);
bool led_line_read(led_line_t* pline, FILE* file);
void led_line_free_all();

// clear line content, zones, and selection while keeping allocated storage
inline led_line_t* led_line_reset(led_line_t* pline) {
    pline->lstr.str = NULL;
    pline->lstr.len = 0;
    pline->lstr.size = 0;
    pline->zone_start = 0;
    pline->zone_stop = 0;
    pline->selected = false;
    return pline;
}

// free a line buffer and zero its descriptor
inline led_line_t* led_line_free(led_line_t* pline) {
    free(pline->buf);
    memset(pline, 0, sizeof *pline);
    return pline;
}

// ensure line storage exists and reset it to an empty initialized line
inline led_line_t* led_line_init(led_line_t* pline) {
    led_line_ensure(pline, LED_BUF_MIN);
    pline->buf[0] = '\0';
    pline->lstr.str = pline->buf;
    pline->lstr.len = 0;
    pline->lstr.size = pline->cap;
    pline->zone_start = 0;
    pline->zone_stop = 0;
    pline->selected = false;
    return pline;
}

// check whether a line has an initialized string view
inline bool led_line_isinit(led_line_t* pline) {
    return led_str_isinit(&pline->lstr);
}

// set the line selection flag and return its new value
inline bool led_line_select(led_line_t* pline, bool selected) {
    pline->selected = selected;
    return selected;
}

// return the line selection flag
inline bool led_line_isselected(led_line_t* pline) {
    return pline->selected;
}

// append a byte range from a string view to a line, growing as needed
// handles self-overlapping source buffers with memmove to remain alias-safe
inline led_line_t* led_line_app_zn(led_line_t* pline, led_str_t* lstr_src, size_t start, size_t stop) {
    if (!led_line_isinit(pline))
        led_line_init(pline);
    if (lstr_src == NULL || lstr_src->str == NULL)
        return pline;
    if (stop > lstr_src->len)
        stop = lstr_src->len;
    if (start >= stop)
        return pline;
    size_t count = stop - start;
    led_assert(count <= SIZE_MAX - pline->lstr.len - 1, LED_ERR_INTERNAL, "Line size overflow");

    uintptr_t src_start = (uintptr_t)(lstr_src->str + start);
    uintptr_t buf_start = (uintptr_t)pline->buf;
    uintptr_t buf_end = buf_start + pline->cap;
    bool alias = (buf_start != 0 && src_start >= buf_start && src_start < buf_end);
    size_t offset = alias ? (size_t)(src_start - buf_start) : 0;

    led_line_ensure(pline, pline->lstr.len + count + 1);
    char* dst = pline->buf + pline->lstr.len;
    if (alias)
        memmove(dst, pline->buf + offset, count);
    else
        memcpy(dst, lstr_src->str + start, count);
    pline->lstr.str = pline->buf;
    pline->lstr.len += count;
    pline->lstr.size = pline->cap;
    pline->buf[pline->lstr.len] = '\0';
    return pline;
}

// append another line's content to a line
inline led_line_t* led_line_app(led_line_t* pline, led_line_t* pline_src) {
    return led_line_app_zn(pline, &pline_src->lstr, 0, pline_src->lstr.len);
}

// append a NUL-terminated string to a line
inline led_line_t* led_line_app_str(led_line_t* pline, const char* str) {
    if (str == NULL)
        return pline;
    led_str_t src;
    src.str = (char*)str;
    src.len = strlen(str);
    src.size = src.len + 1;
    return led_line_app_zn(pline, &src, 0, src.len);
}

// append one packed UTF-8 character to a line
inline led_line_t* led_line_app_uchar(led_line_t* pline, led_uchar_t uc) {
    char ucbuf[4] = {0};
    size_t uc_size = led_uchar_to_str(ucbuf, uc);
    led_str_t src;
    src.str = ucbuf;
    src.len = uc_size;
    src.size = sizeof ucbuf;
    return led_line_app_zn(pline, &src, 0, uc_size);
}

// copy another line's content, zones, and selection into a line
// resets destination zones to the full copied line
inline led_line_t* led_line_cpy(led_line_t* pline, led_line_t* pline_src) {
    if (pline == pline_src)
        return pline;
    if (!led_str_isinit(&pline_src->lstr)) {
        led_line_reset(pline);
        pline->selected = pline_src->selected;
        return pline;
    }
    size_t len = pline_src->lstr.len;
    led_assert(len <= SIZE_MAX - 1, LED_ERR_INTERNAL, "Line size overflow");
    led_line_ensure(pline, len + 1);
    memcpy(pline->buf, pline_src->lstr.str, len);
    pline->buf[len] = '\0';
    pline->lstr.str = pline->buf;
    pline->lstr.len = len;
    pline->lstr.size = pline->cap;
    pline->selected = pline_src->selected;
    pline->zone_start = 0;
    pline->zone_stop = len;
    return pline;
}

// append the selected zone of another line to a line
inline led_line_t* led_line_append_zn(led_line_t* pline, led_line_t* pline_src) {
    return led_line_app_zn(pline, &pline_src->lstr, pline_src->zone_start, pline_src->zone_stop);
}

// append bytes before another line's selected zone
inline led_line_t* led_line_append_before_zn(led_line_t* pline, led_line_t* pline_src) {
    return led_line_app_zn(pline, &pline_src->lstr, 0, pline_src->zone_start);
}

// append bytes after another line's selected zone
inline led_line_t* led_line_append_after_zn(led_line_t* pline, led_line_t* pline_src) {
    return led_line_app_zn(pline, &pline_src->lstr, pline_src->zone_stop, pline_src->lstr.len);
}

//-----------------------------------------------
// LED function management
//-----------------------------------------------

typedef struct {
    size_t id;
    pcre2_code* regex;
    uint32_t subst_opts;

    struct {
        led_str_t lstr;
        long val;
        size_t uval;
    } arg[LED_FARG_MAX];
    size_t arg_count;
} led_fn_t;

typedef void (*led_fn_impl)(led_fn_t*);

typedef struct {
    const char* short_name;
    const char* long_name;
    led_fn_impl impl;
    const char* args_fmt;
    const char* help_desc;
    const char* help_format;
} led_fn_desc_t;

void led_fn_config();

led_fn_desc_t* led_fn_table_descriptor(size_t fn_id);
size_t led_fn_table_size();

//-----------------------------------------------
// LED runtime
//-----------------------------------------------

void led_free();

typedef struct {
    // options
    struct {
        bool help;
        bool verbose;
        bool report;
        bool quiet;
        bool exit_mode;
        bool invert_selected;
        bool pack_selected;
        bool output_selected;
        bool output_match;
        bool filter_blank;
        int file_in;
        int file_out;
        bool file_out_unchanged;
        bool file_out_extn;
        bool exec;
        bool had_cmd_line_files;
        led_str_t file_out_ext;
        led_str_t file_out_dir;
        led_str_t file_out_path;
    } opt;

    // selector
    struct {
        int type_start;
        pcre2_code* start_regex;
        size_t start_line;
        size_t start_regex_shift;

        int type_stop;
        pcre2_code* stop_regex;
        size_t stop_line;
        size_t stop_regex_shift;

        size_t total_count;
        size_t count;
        size_t start_shift;
        size_t stop_shift;
        bool selected;
        bool inboundary;
    } sel;

    led_fn_t func_list[LED_FUNC_MAX];
    size_t func_count;

    struct {
        size_t line_read_count;
        size_t line_match_count;
        size_t line_write_count;
        size_t file_in_count;
        size_t file_out_count;
        size_t file_match_count;
        bool match_found;
        bool change_done;
        bool output_written;
    } report;

    // files
    char**  file_names;
    size_t  file_count;
    bool     stdin_ispipe;
    bool     stdout_ispipe;

    // runtime variables
    struct {
        led_str_t name;
        char buf_name[LED_FNAME_MAX+1];
        FILE* file;
    } file_in;
    struct {
        led_str_t name;
        char buf_name[LED_FNAME_MAX+1];
        FILE* file;
    } file_out;

    led_line_t line_read;
    led_line_t line_prep;
    led_line_t line_write;

    led_line_t line_reg[LED_REG_MAX];
    led_line_t line_tmp[LED_LINE_TMP_MAX];

    PCRE2_UCHAR8 buf_message[LED_MSG_MAX+1];

} led_t;

extern led_t led;

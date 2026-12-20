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

#include "led.h"

//-----------------------------------------------
// LED object
//-----------------------------------------------

led_t led;

//-----------------------------------------------
// LED line management
//-----------------------------------------------

// resize a line buffer to at least the requested size
// reallocates storage, preserves content, and never shrinks the buffer
led_line_t* led_line_resize(led_line_t* pline, size_t size) {
    if (size <= pline->cap)
        return pline;
    char* buf = malloc(size);
    led_assert(buf != NULL, LED_ERR_INTERNAL, "Line buffer allocation failed (%zu bytes)", size);
    bool is_init = led_str_isinit(&pline->lstr);
    size_t len = is_init ? pline->lstr.len : 0;
    if (len >= size)
        len = size - 1;
    if (len > 0)
        memcpy(buf, pline->lstr.str, len);
    buf[len] = '\0';
    free(pline->buf);
    pline->buf = buf;
    pline->cap = size;
    if (is_init) {
        pline->lstr.str = buf;
        pline->lstr.len = len;
        pline->lstr.size = size;
    }
    return pline;
}

// grow a line buffer geometrically until it can hold needed bytes
// keeps at least LED_BUF_MIN and delegates allocation to led_line_resize
led_line_t* led_line_ensure(led_line_t* pline, size_t needed) {
    if (needed <= pline->cap)
        return pline;
    size_t newcap = pline->cap ? pline->cap : LED_BUF_MIN;
    while (newcap < needed) {
        size_t grow = newcap / 2;
        if (grow < LED_BUF_MIN)
            grow = LED_BUF_MIN;
        if (newcap > SIZE_MAX - grow) {
            newcap = needed;
            break;
        }
        newcap += grow;
    }
    return led_line_resize(pline, newcap);
}

// read one line from a file into a line buffer
// grows the buffer as needed, strips the trailing newline, and resets zones and selection
bool led_line_read(led_line_t* pline, FILE* file) {
    led_line_reset(pline);
    if (file == NULL)
        return false;
    led_line_ensure(pline, LED_BUF_MIN);
    pline->buf[0] = '\0';
    pline->lstr.str = pline->buf;
    pline->lstr.len = 0;
    pline->lstr.size = pline->cap;
    size_t len = 0;
    bool got_data = false;

    for (;;) {
        size_t avail = pline->cap - len;
        if (avail < 2) {
            led_line_ensure(pline, len + 2);
            avail = pline->cap - len;
        }
        int read_size = avail > (size_t)INT_MAX ? INT_MAX : (int)avail;
        if (fgets(pline->buf + len, read_size, file) == NULL)
            break;
        got_data = true;
        size_t chunk_len = strlen(pline->buf + len);
        len += chunk_len;
        pline->lstr.str = pline->buf;
        pline->lstr.len = len;
        pline->lstr.size = pline->cap;
        if (len > 0 && pline->buf[len - 1] == '\n') {
            pline->buf[--len] = '\0';
            pline->lstr.len = len;
            break;
        }
        if (feof(file) || ferror(file) || chunk_len == 0)
            break;
    }

    if (!got_data) {
        led_line_reset(pline);
        return false;
    }
    pline->lstr.str = pline->buf;
    pline->lstr.len = len;
    pline->lstr.size = pline->cap;
    pline->buf[len] = '\0';
    pline->zone_start = 0;
    pline->zone_stop = len;
    pline->selected = false;
    return true;
}

// append a byte range from a string view to a line, growing as needed
// handles self-overlapping source buffers with memmove to remain alias-safe
led_line_t* led_line_app_zn(led_line_t* pline, led_str_t* lstr_src, size_t start, size_t stop) {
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

// copy another line's content, zones, and selection into a line
// resets destination zones to the full copied line
led_line_t* led_line_cpy(led_line_t* pline, led_line_t* pline_src) {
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

// free all runtime line buffers held by the global led state
void led_line_free_all() {
    led_line_free(&led.line_read);
    led_line_free(&led.line_prep);
    led_line_free(&led.line_write);
    led_foreach_pval(led.line_reg)
        led_line_free(foreach.pval);
    led_foreach_pval(led.line_tmp)
        led_line_free(foreach.pval);
}

//-----------------------------------------------
// LED tech trace and error functions
//-----------------------------------------------

// release files, regexes, registers, and line buffers at shutdown
void led_free() {
    if (led.opt.file_in && led.file_in.file) {
        fclose(led.file_in.file);
        led.file_in.file = NULL;
        led_str_empty(&led.file_in.name);
    }
    if (led.opt.file_out && led.file_out.file) {
        fclose(led.file_out.file);
        led.file_out.file = NULL;
        led_str_empty(&led.file_out.name);
    }
    if (led.sel.start_regex != NULL) {
        pcre2_code_free(led.sel.start_regex);
        led.sel.start_regex = NULL;
    }
    if (led.sel.stop_regex != NULL) {
        pcre2_code_free(led.sel.stop_regex);
        led.sel.stop_regex = NULL;
    }
    led_foreach_pval(led.func_list) {
        // do not free STD regex here.
        if (foreach.pval->regex == LED_REGEX_ALL_LINE) continue;
        if (foreach.pval->regex != NULL) {
            pcre2_code_free(foreach.pval->regex);
            foreach.pval->regex = NULL;
        }
    }
    led_regex_free();
    led_line_free_all();
}

// print an error and terminate when a condition is false
// formats the optional message with varargs, frees resources, and exits with code
void led_assert(bool cond, int code, const char* message, ...) {
    if (!cond) {
        if (message) {
            va_list args;
            va_start(args, message);
            vsnprintf((char*)led.buf_message, sizeof(led.buf_message), message, args);
            va_end(args);
            fprintf(stderr, "\e[31m[ERROR] %s\e[0m\n", led.buf_message);
        }
        led_free();
        exit(code);
    }
}

// abort with a PCRE2 error message when a PCRE2 status is negative
void led_assert_pcre(int rc) {
    if (rc < 0) {
        pcre2_get_error_message(rc, led.buf_message, LED_MSG_MAX);
        fprintf(stderr, "\e[31m[ERROR] (PCRE) %s\e[0m\n", led.buf_message);
        led_free();
        exit(LED_ERR_PCRE);
    }
}

// print a verbose debug message to stderr when enabled
void led_debug(const char* message, ...) {
    if (led.opt.verbose) {
        va_list args;
        va_start(args, message);
        vsnprintf((char*)led.buf_message, LED_MSG_MAX, message, args);
        va_end(args);
        fprintf(stderr, "\e[34m[DEBUG] %s\e[0m\n", led.buf_message);
    }
}

//-----------------------------------------------
// LED init functions
//-----------------------------------------------

pcre2_code* LED_REGEX_ALL_LINE;
pcre2_code* LED_REGEX_BLANK_LINE;
pcre2_code* LED_REGEX_INTEGER;
pcre2_code* LED_REGEX_PLUS_INTEGER;
pcre2_code* LED_REGEX_GT_INTEGER;
pcre2_code* LED_REGEX_REGISTER;
pcre2_code* LED_REGEX_FUNC;
pcre2_code* LED_REGEX_FUNC2;
pcre2_code* LED_REGEX_ARG_OPTION;

// compile all built-in regular expressions used by led
void led_regex_init() {
    LED_REGEX_ALL_LINE = led_regex_compile("^.*$",0);
    LED_REGEX_BLANK_LINE = led_regex_compile("^[ \t]*$",0);
    LED_REGEX_INTEGER = led_regex_compile("^[0-9]+$",0);
    LED_REGEX_PLUS_INTEGER = led_regex_compile("^\\+[0-9]+$",0);
    LED_REGEX_GT_INTEGER = led_regex_compile("^>[0-9]+$",0);
    LED_REGEX_REGISTER = led_regex_compile("\\$R[0-9]?",0);
    LED_REGEX_FUNC = led_regex_compile("^[a-z0-9_]+/",0);
    LED_REGEX_FUNC2 = led_regex_compile("^[a-z0-9_]+:",0);
    LED_REGEX_ARG_OPTION = led_regex_compile("^-[a-zA-Z]+",0);
}

// free all built-in compiled regular expressions
void led_regex_free() {
    if (LED_REGEX_ALL_LINE != NULL) { pcre2_code_free(LED_REGEX_ALL_LINE); LED_REGEX_ALL_LINE = NULL; }
    if (LED_REGEX_BLANK_LINE != NULL) { pcre2_code_free(LED_REGEX_BLANK_LINE); LED_REGEX_BLANK_LINE = NULL; }
    if (LED_REGEX_INTEGER != NULL) { pcre2_code_free(LED_REGEX_INTEGER); LED_REGEX_INTEGER = NULL; }
    if (LED_REGEX_PLUS_INTEGER != NULL) { pcre2_code_free(LED_REGEX_PLUS_INTEGER); LED_REGEX_PLUS_INTEGER = NULL; }
    if (LED_REGEX_GT_INTEGER != NULL) { pcre2_code_free(LED_REGEX_GT_INTEGER); LED_REGEX_GT_INTEGER = NULL; }
    if (LED_REGEX_REGISTER != NULL) { pcre2_code_free(LED_REGEX_REGISTER); LED_REGEX_REGISTER = NULL; }
    if (LED_REGEX_FUNC != NULL) { pcre2_code_free(LED_REGEX_FUNC); LED_REGEX_FUNC = NULL; }
    if (LED_REGEX_FUNC2 != NULL) { pcre2_code_free(LED_REGEX_FUNC2); LED_REGEX_FUNC2 = NULL; }
    if (LED_REGEX_ARG_OPTION != NULL) { pcre2_code_free(LED_REGEX_ARG_OPTION); LED_REGEX_ARG_OPTION = NULL; }
}

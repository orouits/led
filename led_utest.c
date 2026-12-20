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
#pragma GCC diagnostic ignored "-Wmultichar"

#define test(NAME) printf("-- %s...\n", #NAME);NAME();printf("OK\n")

// test packed UTF-8 character representation and debug output
void test_led_uchar() {
    char buf[5] = "";
    led_uchar_to_str(buf, 'â');
    led_uchar_t uc = led_uchar_of_str(buf);
    led_debug("native char: x=%X s=%s lc=%lc, ls=%lu, luc=%lu", 'â', "â", L'â', led_uchar_size_str("â"), led_uchar_size('â'));
    led_debug("led_uchar:   x=%X s=%s lc=%lc, ls=%lu, luc=%lu", uc, buf, uc, led_uchar_size_str(buf), led_uchar_size(uc));
}

// test membership checks for packed characters in strings
void test_led_uchar_in_str() {
    led_assert(led_uchar_in_str('t', "a testAâ"), LED_ERR_INTERNAL, "led_uchar_in_str");
    led_assert(led_uchar_in_str('â', "a testAâ"), LED_ERR_INTERNAL, "led_uchar_in_str");
    led_assert(!led_uchar_in_str('b', "a testAâ"), LED_ERR_INTERNAL, "led_uchar_in_str");
}

// test string view append helpers with ASCII and UTF-8
void test_led_str_app() {
    led_str_decl(test, 16);
    led_str_app_str(&test,"a test");
    led_str_app_uchar(&test, 'A');
    led_str_app_uchar(&test, 'â');
    led_debug("%s",led_str_str(&test));
    led_assert(led_str_equal_str(&test, "a testAâ"), LED_ERR_INTERNAL, "test_led_str_app");
}

// test reading and re-appending the last UTF-8 character
void test_led_str_uchar_last() {
    led_str_decl(test, 16);
    led_str_app_str(&test,"test=à");
    led_uchar_t uc = led_str_uchar_last(&test);
    led_str_app_uchar(&test, uc);
    led_debug("%s",led_str_str(&test));
    led_assert(led_str_equal_str(&test, "test=àà"), LED_ERR_INTERNAL, "test_led_str_uchar_last");
}

// test trimming matching trailing packed characters
void test_led_str_trunk_uchar() {
    led_str_decl(test, 16);
    led_str_app_str(&test,"test=àa");
    led_str_trunk_uchar(&test, 'à');
    led_debug("%s",led_str_str(&test));
    led_str_trunk_uchar(&test, 'a');
    led_debug("%s",led_str_str(&test));
    led_str_trunk_uchar(&test, 'à');
    led_debug("%s",led_str_str(&test));
    led_assert(led_str_equal_str(&test, "test="), LED_ERR_INTERNAL, "test_led_str_trunk_uchar");
}

// test forward UTF-8 foreach iteration with and without zones
void test_led_str_foreach_uchar() {
    led_str_decl(test, 16);
    led_str_app_str(&test,"ÂBCDÊF");
    led_debug("%s", test.str);
    size_t i = 0;
    led_str_foreach_uchar(&test) {
        led_str_decl(schar, 5);
        led_str_app_uchar(&schar, foreach.uc);
        i = foreach.uc_count;
        led_debug("%lu %lu %lu %s",foreach.i, foreach.i_next, foreach.uc_count, led_str_str(&schar));
    }
    led_assert(i == 6, LED_ERR_INTERNAL, "test_led_str_foreach_uchar_r: error in count");
    led_debug("with zone");
    led_str_foreach_uchar_zn(&test,3,6) {
        led_str_decl(schar, 5);
        led_str_app_uchar(&schar, foreach.uc);
        i = foreach.uc_count;
        led_debug("%lu %lu %lu %s",foreach.i, foreach.i_next, foreach.uc_count, led_str_str(&schar));
    }
    led_assert(i == 3, LED_ERR_INTERNAL, "test_led_str_foreach_uchar_r: error in count");
}

// test reverse UTF-8 foreach iteration with and without zones
void test_led_str_foreach_uchar_r() {
    led_str_decl_str(test, "ÂBCDÊF");
    led_debug("%s last is %lu", test.str, led_str_pos_uchar_prev(&test, led_str_len(&test)));

    size_t i = 0;
    led_str_foreach_uchar_r(&test) {
        led_debug("%lu %lu %lu %c",foreach.i, foreach.i_next, foreach.uc_count, foreach.uc);
        i = foreach.uc_count;
    }
    led_assert(i == 6, LED_ERR_INTERNAL, "test_led_str_foreach_uchar_r: error in count");
    led_debug("with zone");
    led_str_foreach_uchar_zn_r(&test, 2, 5) {
        led_debug("%lu %lu %lu %c",foreach.i, foreach.i_next, foreach.uc_count, foreach.uc);
        i = foreach.uc_count;
    }
    led_assert(i == 3, LED_ERR_INTERNAL, "test_led_str_foreach_uchar_r: error in count");
    //led_assert(led_str_equal_str(&test, "test="), LED_ERR_INTERNAL, "test_led_str_foreach_uchar_zn");
}

// test token splitting and source advancement with UTF-8 delimiters
void test_led_str_cut_next() {
    led_str_decl(test, 256);
    led_str_app_str(&test, "chara/charà/charÂ");
    led_str_t tok;

    led_debug("%s",led_str_str(&test));
    led_str_cut_next(&test, '/', &tok);
    led_debug("%s -> tok=%s",led_str_str(&test), led_str_str(&tok));
    led_assert(led_str_equal_str(&test, "charà/charÂ"), LED_ERR_INTERNAL, "test_led_str_cut_next");
    led_assert(led_str_equal_str(&tok, "chara"), LED_ERR_INTERNAL, "test_led_str_cut_next");

    led_str_cpy_str(&test, "char1àchar2àchar3Â");
    led_str_cut_next(&test, 'à', &tok);
    led_debug("%s -> tok=%s",led_str_str(&test), led_str_str(&tok));
    led_assert(led_str_equal_str(&test, "char2àchar3Â"), LED_ERR_INTERNAL, "test_led_str_cut_next");
    led_assert(led_str_equal_str(&tok, "char1"), LED_ERR_INTERNAL, "test_led_str_cut_next");
}

// test string view prefix matching including boundaries
void test_led_str_startswith() {
    led_str_decl_str(test1, "â short test");
    led_str_decl_str(test2, "â short");
    led_str_decl_str(test3, "â lông");
    led_str_decl_str(test4, "â short test ");
    led_debug("smaller");
    led_assert(led_str_startswith(&test1, &test2), LED_ERR_INTERNAL, "test_led_str_startswith");
    led_debug("smaller different");
    led_assert(!led_str_startswith(&test1, &test3), LED_ERR_INTERNAL, "test_led_str_startswith (not)");
    led_debug("equal");
    led_assert(led_str_startswith(&test1, &test1), LED_ERR_INTERNAL, "test_led_str_startswith (equal)");
    led_debug("longer");
    led_assert(!led_str_startswith(&test1, &test4), LED_ERR_INTERNAL, "test_led_str_startswith (longer)");
}

// test C-string prefix matching on string views
void test_led_str_startswith_str() {
    led_str_decl_str(test1, "â short test");
    led_debug("smaller");
    led_assert(led_str_startswith_str(&test1, "â short"), LED_ERR_INTERNAL, "test_led_str_startswith_str");
    led_debug("smaller different");
    led_assert(!led_str_startswith_str(&test1, "â lông"), LED_ERR_INTERNAL, "test_led_str_startswith_str (not)");
    led_debug("equal");
    led_assert(led_str_startswith_str(&test1, "â short test"), LED_ERR_INTERNAL, "test_led_str_startswith_str (equzl)");
    led_debug("longer");
    led_assert(!led_str_startswith_str(&test1, "â short test "), LED_ERR_INTERNAL, "test_led_str_startswith_str (longer)");
}


// test packed character search offsets including absent characters
void test_led_str_find_uchar() {
    led_str_decl_str(test1, "â short tëst");
    size_t idx;

    idx = led_str_find_uchar(&test1, 'â');
    led_debug("present %lu", idx);
    led_assert(idx == 0, LED_ERR_INTERNAL, "test_led_str_find_uchar");

    idx = led_str_find_uchar(&test1, 'ë');
    led_debug("present %lu", idx);
    led_assert(idx == 10, LED_ERR_INTERNAL, "test_led_str_find_uchar");

    idx = led_str_find_uchar(&test1, 'k');
    led_debug("absent %lu", idx);
    led_assert(idx == led_str_len(&test1), LED_ERR_INTERNAL, "test_led_str_find_uchar (not)");
}

// test blank-range, non-blank search, and line-end helpers
void test_led_str_blank_zn() {
    led_str_decl_str(test, " \tâ x\n  \n\t");
    size_t len = led_str_len(&test);

    led_assert(led_uchar_isblank(' ') && led_uchar_isblank('\t'), LED_ERR_INTERNAL, "test_led_str_blank_zn: isblank");
    led_assert(!led_uchar_isblank('\n'), LED_ERR_INTERNAL, "test_led_str_blank_zn: isblank (newline)");
    led_assert(led_str_isblank_zn(&test, 0, 2), LED_ERR_INTERNAL, "test_led_str_blank_zn: leading blanks");
    led_assert(!led_str_isblank_zn(&test, 0, 3), LED_ERR_INTERNAL, "test_led_str_blank_zn: leading blanks (content)");
    led_assert(led_str_find_notblank_zn(&test, 0, 3) == 2, LED_ERR_INTERNAL, "test_led_str_blank_zn: find content");
    led_assert(led_str_isblank_zn(&test, 7, 9), LED_ERR_INTERNAL, "test_led_str_blank_zn: blank line");
    led_assert(led_str_line_stop(&test, 0, len) == 6, LED_ERR_INTERNAL, "test_led_str_blank_zn: first line stop");
    led_assert(led_str_line_stop(&test, 7, len) == 9, LED_ERR_INTERNAL, "test_led_str_blank_zn: second line stop");
}

// test substring search helpers for views and C strings
void test_led_str_find() {
    led_str_decl_str(test, "â short tëst");
    led_str_decl_str(test_sub, "short");

    led_assert(led_str_find(&test,&test_sub) == 3, LED_ERR_INTERNAL, "test_led_str_find: test sub ");
    led_assert(led_str_find_str(&test,"short") == 3, LED_ERR_INTERNAL, "test_led_str_find_str: test sub ");
    led_assert(led_str_find_str(&test,"shot") == led_str_len(&test), LED_ERR_INTERNAL, "test_led_str_find_str: test sub not found");
}

// test line growth, copies, reset, and free for large content
void test_led_line_big_line() {
    led_line_t line = {0};
    led_line_t copy = {0};
    char chunk[1001];
    memset(chunk, 'x', sizeof chunk - 1);
    chunk[sizeof chunk - 1] = '\0';

    led_line_init(&line);
    size_t initial_cap = line.cap;
    led_assert(initial_cap >= LED_BUF_MIN, LED_ERR_INTERNAL, "test_led_line_big_line: init cap");

    led_foreach_int(600)
        led_line_app_str(&line, chunk);
    led_line_app_uchar(&line, 'â');
    led_line_app_str(&line, ":END");

    size_t expected_len = 600000 + 2 + 4;
    led_assert(line.lstr.len == expected_len, LED_ERR_INTERNAL, "test_led_line_big_line: len");
    led_assert(line.cap >= line.lstr.len + 1, LED_ERR_INTERNAL, "test_led_line_big_line: cap");
    led_assert(line.cap > initial_cap, LED_ERR_INTERNAL, "test_led_line_big_line: growth");
    led_assert(strncmp(line.buf, "xxx", 3) == 0, LED_ERR_INTERNAL, "test_led_line_big_line: start");
    led_assert(strcmp(line.buf + line.lstr.len - 4, ":END") == 0, LED_ERR_INTERNAL, "test_led_line_big_line: end");

    size_t cap = line.cap;
    led_line_resize(&line, cap - 1);
    led_assert(line.cap == cap, LED_ERR_INTERNAL, "test_led_line_big_line: resize decrease");

    led_line_reset(&line);
    led_assert(!led_line_isinit(&line), LED_ERR_INTERNAL, "test_led_line_big_line: reset init");
    led_assert(line.buf != NULL && line.cap == cap, LED_ERR_INTERNAL, "test_led_line_big_line: reset keep");

    led_line_init(&line);
    led_assert(line.cap == cap && line.lstr.len == 0 && line.buf[0] == '\0', LED_ERR_INTERNAL, "test_led_line_big_line: reinit");

    led_line_app_str(&line, "copy source");
    line.selected = true;
    led_line_cpy(&copy, &line);
    led_assert(copy.lstr.len == 11, LED_ERR_INTERNAL, "test_led_line_big_line: copy len");
    led_assert(strcmp(copy.lstr.str, "copy source") == 0, LED_ERR_INTERNAL, "test_led_line_big_line: copy str");
    led_line_app_uchar(&line, '!');
    led_assert(strcmp(copy.lstr.str, "copy source") == 0, LED_ERR_INTERNAL, "test_led_line_big_line: copy isolated");

    led_line_free(&line);
    led_line_free(&copy);
    led_assert(line.buf == NULL && line.cap == 0 && !led_line_isinit(&line), LED_ERR_INTERNAL, "test_led_line_big_line: free");
}

// test reading long lines and EOF handling from a file
void test_led_line_read_big() {
    FILE* file = tmpfile();
    led_assert(file != NULL, LED_ERR_INTERNAL, "test_led_line_read_big: tmpfile");
    char chunk[1001];
    memset(chunk, 'a', sizeof chunk);
    fwrite("HEAD:", sizeof(char), 5, file);
    led_foreach_int(20)
        fwrite(chunk, sizeof(char), sizeof chunk, file);
    fwrite(":TAIL\nsecond\n", sizeof(char), 13, file);
    rewind(file);

    led_line_t line = {0};
    bool rc = led_line_read(&line, file);
    led_assert(rc, LED_ERR_INTERNAL, "test_led_line_read_big: read big");
    led_assert(line.lstr.len == 5 + 20 * 1001 + 5, LED_ERR_INTERNAL, "test_led_line_read_big: big len");
    led_assert(line.zone_start == 0 && line.zone_stop == line.lstr.len, LED_ERR_INTERNAL, "test_led_line_read_big: big zone");
    led_assert(strncmp(line.buf, "HEAD:", 5) == 0, LED_ERR_INTERNAL, "test_led_line_read_big: big head");
    for (size_t i = 5; i < 5 + 20 * 1001; i++)
        led_assert(line.buf[i] == 'a', LED_ERR_INTERNAL, "test_led_line_read_big: big body");
    led_assert(strcmp(line.buf + line.lstr.len - 5, ":TAIL") == 0, LED_ERR_INTERNAL, "test_led_line_read_big: big tail");

    rc = led_line_read(&line, file);
    led_assert(rc, LED_ERR_INTERNAL, "test_led_line_read_big: read second");
    led_assert(strcmp(line.lstr.str, "second") == 0, LED_ERR_INTERNAL, "test_led_line_read_big: second value");

    size_t cap = line.cap;
    rc = led_line_read(&line, file);
    led_assert(!rc, LED_ERR_INTERNAL, "test_led_line_read_big: eof");
    led_assert(!led_line_isinit(&line) && line.cap == cap, LED_ERR_INTERNAL, "test_led_line_read_big: eof keep cap");

    fclose(file);
    led_line_free(&line);
}

//-----------------------------------------------
// LEDTEST main
//-----------------------------------------------

// run all led unit tests with locale-aware UTF-8 setup
int main(int , char* []) {
    setlocale(LC_ALL, "");
    led.opt.verbose = true;

    test(test_led_uchar);
    test(test_led_uchar_in_str);
    test(test_led_str_app);
    test(test_led_str_uchar_last);
    test(test_led_str_trunk_uchar);
    test(test_led_str_foreach_uchar);
    test(test_led_str_foreach_uchar_r);
    test(test_led_str_cut_next);
    test(test_led_str_startswith);
    test(test_led_str_startswith_str);
    test(test_led_str_find_uchar);
    test(test_led_str_blank_zn);
    test(test_led_str_find);
    test(test_led_line_big_line);
    test(test_led_line_read_big);
    return 0;
}

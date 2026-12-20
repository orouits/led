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

#include <b64/cencode.h>
#include <b64/cdecode.h>

//-----------------------------------------------
// LED functions utilities
//-----------------------------------------------

#define countof(a) (sizeof(a)/sizeof(a[0]))

// prepare the function zone, initial line_write, and optional output-match prefix
// matches the function regex if present and records match_found
bool led_zn_pre_process(led_fn_t* pfunc) {
    bool rc;
    led_line_init(&led.line_write);

    if (pfunc->regex) {
        led.line_prep.zone_start = led.line_prep.zone_stop = led_str_len(&led.line_prep.lstr);
        rc = led_str_match_offset_selected(&led.line_prep.lstr, pfunc->regex, &led.line_prep.zone_start, &led.line_prep.zone_stop);
        if (rc)
            led.report.match_found = true;
        if (!led.opt.output_match)
            led_line_app_zn(&led.line_write, &led.line_prep.lstr, 0, led.line_prep.zone_start);
    }
    else {
        led.line_prep.zone_start = 0;
        led.line_prep.zone_stop = led_str_len(&led.line_prep.lstr);
        rc = true;
    }

    return rc;
}

// append the part of line_prep after the processed zone to line_write
// does nothing when output-match mode omits surrounding text
void led_zn_post_process() {
    if (!led.opt.output_match)
        led_line_app_zn(&led.line_write, &led.line_prep.lstr, led.line_prep.zone_stop, led.line_prep.lstr.len);
}

//-----------------------------------------------
// LED functions
//-----------------------------------------------

// store line content and regex groups into registers without changing the line
// uses a fixed register ID when given, otherwise distributes all groups with R0 as the whole match
void led_fn_impl_register(led_fn_t* pfunc) {
    // register is a passtrough function, line stays unchanged
    led_line_cpy(&led.line_write, &led.line_prep);

    if (pfunc->regex) {
        pcre2_match_data* match_data = pcre2_match_data_create_from_pattern(pfunc->regex, NULL);
        int rc = pcre2_match(pfunc->regex, (PCRE2_SPTR)led_str_str(&led.line_prep.lstr), led_str_len(&led.line_prep.lstr), 0, 0, match_data, NULL);
        PCRE2_SIZE *ovector = pcre2_get_ovector_pointer(match_data);
        led_debug("led_fn_impl_register: match_count %d ", rc);

        if (pfunc->arg_count > 0) {
            // usecase with fixed register ID argument
            size_t ir = pfunc->arg[0].uval;
            led_assert(ir < LED_REG_MAX, LED_ERR_ARG, "Register ID %lu exeed maximum register ID %d", ir, LED_REG_MAX-1);
            if( rc > 0) {
                led.report.match_found = true;
                int iv = (rc - 1) * 2;
                led_debug("led_fn_impl_register: match_offset values %d %d", ovector[iv], ovector[iv+1]);
                led_line_init(&led.line_reg[ir]);
                led_line_app_zn(&led.line_reg[ir], &led.line_prep.lstr, ovector[iv], ovector[iv+1]);
                led_debug("led_fn_impl_register: register value %d (%s)", ir, led_str_str(&led.line_reg[ir].lstr));
            }
        }
        else {
            // usecase with unfixed register ID, catch all groups and distribute into registers, R0 is the global matching zone
            if (rc > 0) {
                led.report.match_found = true;
                led_foreach_int(rc)
                    if (foreach.i < LED_REG_MAX) {
                        int iv = foreach.i * 2;
                        led_debug("led_fn_impl_register: match_offset values %d %d", ovector[iv], ovector[iv+1]);
                        led_line_init(&led.line_reg[foreach.i]);
                        led_line_app_zn(&led.line_reg[foreach.i], &led.line_prep.lstr, ovector[iv], ovector[iv+1]);
                        led_debug("led_fn_impl_register: register value %d (%s)", foreach.i, led_str_str(&led.line_reg[foreach.i].lstr));
                    }
            }
        }
        pcre2_match_data_free(match_data);
    }
    else {
        led_debug("led_fn_impl_register: no regx, match all");
        size_t ir = pfunc->arg_count > 0 ? pfunc->arg[0].uval : 0;
        led_assert(ir < LED_REG_MAX, LED_ERR_ARG, "Register ID %lu exeed maximum register ID %d", ir, LED_REG_MAX-1);
        led_line_cpy(&led.line_reg[ir], &led.line_prep);
    }
}

// write a register zone or its regex-selected subzone into line_write
void led_fn_impl_register_recall(led_fn_t* pfunc) {
    size_t ir = pfunc->arg_count > 0 ? pfunc->arg[0].uval : 0;
    led_assert(ir < LED_REG_MAX, LED_ERR_ARG, "Register ID %lu exeed maximum register ID %d", ir, LED_REG_MAX-1);

    if (led_line_isinit(&led.line_reg[ir])) {
        if (pfunc->regex) {
            led.line_reg[ir].zone_start = led.line_reg[ir].zone_stop = led_str_len(&led.line_reg[ir].lstr);
            if (led_str_match_offset_selected(&led.line_reg[ir].lstr, pfunc->regex, &led.line_reg[ir].zone_start, &led.line_reg[ir].zone_stop))
                led.report.match_found = true;
        }
        else {
            led.line_reg[ir].zone_start = 0;
            led.line_reg[ir].zone_stop = led_str_len(&led.line_reg[ir].lstr);
        }
        led_line_init(&led.line_write);
        led_line_app_zn(&led.line_write, &led.line_reg[ir].lstr, led.line_reg[ir].zone_start, led.line_reg[ir].zone_stop);
    }
    else {
        // no change to current line if register is not init
        led_line_cpy(&led.line_write, &led.line_prep);
    }
}

// expand $R register references and run PCRE2 substitution into soutput
// grows the output line on overflow and keeps compile flags baked in the regex
void led_fn_helper_substitute(led_fn_t* pfunc, led_str_t* sinput, led_line_t* soutput) {
    led_line_t* sreplace = &led.line_tmp[0];
    led_line_init(sreplace);
    led_debug("led_fn_helper_substitute: Replace registers in substitute string (len=%lu) %s", led_str_len(&pfunc->arg[0].lstr), led_str_str(&pfunc->arg[0].lstr));

    led_str_foreach_uchar(&pfunc->arg[0].lstr) {
        if (foreach.uc == '$' && led_str_uchar_at(&pfunc->arg[0].lstr, foreach.i_next) == 'R') {
            size_t ir = 0;
            // set next position after "$R".
            foreach.i_next++;
            // check for the register ID if given.
            if ( foreach.i_next < led_str_len(&pfunc->arg[0].lstr) && led_uchar_isdigit(led_str_uchar_at(&pfunc->arg[0].lstr, foreach.i_next)) ) {
                // get register ID and increment next position.
                ir = led_str_uchar_at(&pfunc->arg[0].lstr, foreach.i_next++) - '0';
            }
            led_debug("led_fn_helper_substitute: Replace register %lu found at %lu next chars at %lu", ir, foreach.i, foreach.i_next) ;
            led_line_app_zn(sreplace, &led.line_reg[ir].lstr, 0, led.line_reg[ir].lstr.len);
        }
        else {
            // led_debug("led_fn_helper_substitute: append to sreplace %c", c);
            led_line_app_uchar(sreplace, foreach.uc);
        }
    }

    // pcre2_substitute options are prepared at init time; compile-time
    // options (DOTALL, MULTILINE, ...) are already baked into pfunc->regex.
    uint32_t opts = PCRE2_SUBSTITUTE_OVERFLOW_LENGTH | pfunc->subst_opts;
    pcre2_code* regex = pfunc->regex ? pfunc->regex : LED_REGEX_ALL_LINE;

    led_line_init(soutput);
    led_debug("led_fn_helper_substitute: Substitute input line (len=%lu) to sreplace (len=%lu)", led_str_len(sinput), led_str_len(&sreplace->lstr));
    int rc;
    for (;;) {
        PCRE2_SIZE len = soutput->cap;
        rc = pcre2_substitute(
            regex,
            (PCRE2_UCHAR*)led_str_str(sinput),
            led_str_len(sinput),
            0,
            opts,
            NULL,
            NULL,
            (PCRE2_UCHAR*)sreplace->buf,
            led_str_len(&sreplace->lstr),
            (PCRE2_UCHAR*)soutput->buf,
            &len);
        if (rc == PCRE2_ERROR_NOMEMORY && len != PCRE2_UNSET && len > soutput->cap) {
            led_line_ensure(soutput, (size_t)len);
            continue;
        }
        led_assert_pcre(rc);
        soutput->lstr.str = soutput->buf;
        soutput->lstr.len = (size_t)len;
        soutput->lstr.size = soutput->cap;
        soutput->buf[len] = '\0';
        break;
    }
    if (rc > 0)
        led.report.match_found = true;
}

// substitute a matched regex zone in line_prep into line_write
void led_fn_impl_substitute(led_fn_t* pfunc) {
    led_fn_helper_substitute(pfunc, &led.line_prep.lstr, &led.line_write);
}

// delete the matching regex zone or the whole line when fully selected
void led_fn_impl_delete(led_fn_t* pfunc) {
    led_zn_pre_process(pfunc);

    if (led.line_prep.zone_start == 0 && led.line_prep.zone_stop == led_str_len(&led.line_prep.lstr))
        // delete all the line if it all match
        led_line_reset(&led.line_write);
    else
        // only remove matching zone
        led_zn_post_process();
}

// replace line_prep with empty output when it is blank or empty
void led_fn_impl_delete_blank(led_fn_t* pfunc) {
    (void) pfunc;
    if (led_str_isempty(&led.line_prep.lstr) || led_str_isblank(&led.line_prep.lstr))
        led_line_reset(&led.line_write);
    else
        led_line_cpy(&led.line_write, &led.line_prep);
}

// insert one or more substituted lines before line_prep
void led_fn_impl_insert(led_fn_t* pfunc) {
    led_line_t* newline = &led.line_tmp[1];
    led_fn_helper_substitute(pfunc, &led.line_prep.lstr, newline);

    led_line_init(&led.line_write);
    size_t lcount = pfunc->arg_count > 1 ? pfunc->arg[1].uval : 1;
    led_foreach_int(lcount) {
        led_line_app_zn(&led.line_write, &newline->lstr, 0, newline->lstr.len);
        led_line_app_uchar(&led.line_write, '\n');
    }
    led_line_app_zn(&led.line_write, &led.line_prep.lstr, 0, led.line_prep.lstr.len);
}

// append one or more substituted lines after line_prep
void led_fn_impl_append(led_fn_t* pfunc) {
    led_line_t* newline = &led.line_tmp[1];
    led_fn_helper_substitute(pfunc, &led.line_prep.lstr, newline);

    led_line_init(&led.line_write);
    led_line_app_zn(&led.line_write, &led.line_prep.lstr, 0, led.line_prep.lstr.len);
    size_t lcount = pfunc->arg_count > 1 ? pfunc->arg[1].uval : 1;
    led_foreach_int(lcount) {
        led_line_app_uchar(&led.line_write, '\n');
        led_line_app_zn(&led.line_write, &newline->lstr, 0, newline->lstr.len);
    }
}

// select a character range by start offset and optional count
// negative start counts from the end; requires zone args in pfunc
void led_fn_impl_range_sel(led_fn_t* pfunc) {
    led_line_init(&led.line_write);

    if (led_str_iscontent(&pfunc->arg[0].lstr)) {
        long val = pfunc->arg[0].val;
        size_t uval = pfunc->arg[0].uval;
        if (val >= 0) {
            led.line_prep.zone_start = 0;
            led_foreach_int(uval)
                if (led.line_prep.zone_start < led_str_len(&led.line_prep.lstr))
                    led_str_uchar_next(&led.line_prep.lstr, led.line_prep.zone_start, &led.line_prep.zone_start);
        }
        else {
            led.line_prep.zone_start = led_str_len(&led.line_prep.lstr);
            led_foreach_int(uval)
                if (led.line_prep.zone_start > 0)
                    led_str_uchar_prev(&led.line_prep.lstr, led.line_prep.zone_start, &led.line_prep.zone_start);
        }
    }
    if (led_str_iscontent(&pfunc->arg[1].lstr)) {
        size_t uval = pfunc->arg[1].uval;
        led.line_prep.zone_stop = led.line_prep.zone_start;
        led_foreach_int(uval)
            if (led.line_prep.zone_stop < led_str_len(&led.line_prep.lstr))
                led_str_uchar_next(&led.line_prep.lstr, led.line_prep.zone_stop, &led.line_prep.zone_stop);
    }
    else
        led.line_prep.zone_stop = led_str_len(&led.line_prep.lstr);

    led_line_append_zn(&led.line_write, &led.line_prep);
}

// unselect a character range by start offset and optional count
// negative start counts from the end; keeps text outside the range
void led_fn_impl_range_unsel(led_fn_t* pfunc) {
    led_line_init(&led.line_write);

    if (led_str_iscontent(&pfunc->arg[0].lstr)) {
        long val = pfunc->arg[0].val;
        size_t uval = pfunc->arg[0].uval;
        if (val >= 0) {
            led.line_prep.zone_start = 0;
            led_foreach_int(uval)
                if (led.line_prep.zone_start < led_str_len(&led.line_prep.lstr))
                    led_str_uchar_next(&led.line_prep.lstr, led.line_prep.zone_start, &led.line_prep.zone_start);
        }
        else {
            led.line_prep.zone_start = led_str_len(&led.line_prep.lstr);
            led_foreach_int(uval)
                if (led.line_prep.zone_start > 0)
                    led_str_uchar_prev(&led.line_prep.lstr, led.line_prep.zone_start, &led.line_prep.zone_start);
        }
    }
    if (led_str_iscontent(&pfunc->arg[1].lstr)) {
        size_t uval = pfunc->arg[1].uval;
        led.line_prep.zone_stop = led.line_prep.zone_start;
        led_foreach_int(uval)
            if (led.line_prep.zone_stop < led_str_len(&led.line_prep.lstr))
                led_str_uchar_next(&led.line_prep.lstr, led.line_prep.zone_stop, &led.line_prep.zone_stop);
    }
    else
        led.line_prep.zone_stop = led_str_len(&led.line_prep.lstr);

    led_line_append_before_zn(&led.line_write, &led.line_prep);
    led_line_append_after_zn(&led.line_write, &led.line_prep);
}

// translate characters in the matched zone using two argument strings
void led_fn_impl_translate(led_fn_t* pfunc) {
    led_zn_pre_process(pfunc);

    led_str_foreach_uchar_zn(&led.line_prep.lstr, led.line_prep.zone_start, led.line_prep.zone_stop) {
        led_uchar_t uc = foreach.uc;
        led_uchar_t uct = '\0';
        led_str_foreach_uchar(&pfunc->arg[0].lstr) {
            if (foreach.uc == uc) {
                if ((uct = led_str_uchar_n(&pfunc->arg[1].lstr, foreach.uc_count)))
                    led_line_app_uchar(&led.line_write, uct);
                break;
            }
        }
        if (!uct)
            led_line_app_uchar(&led.line_write, uc);
    }

    led_zn_post_process();
}

// convert characters in the matched zone to lowercase
void led_fn_impl_case_lower(led_fn_t* pfunc) {
    led_zn_pre_process(pfunc);

    led_str_foreach_uchar_zn(&led.line_prep.lstr, led.line_prep.zone_start, led.line_prep.zone_stop)
        led_line_app_uchar(&led.line_write, led_uchar_tolower(foreach.uc));

    led_zn_post_process();
}

// convert characters in the matched zone to uppercase
void led_fn_impl_case_upper(led_fn_t* pfunc) {
    led_zn_pre_process(pfunc);

    led_str_foreach_uchar_zn(&led.line_prep.lstr, led.line_prep.zone_start, led.line_prep.zone_stop)
        led_line_app_uchar(&led.line_write, led_uchar_toupper(foreach.uc));

    led_zn_post_process();
}

// uppercase the first character of the zone and lowercase the rest
void led_fn_impl_case_first(led_fn_t* pfunc) {
    led_zn_pre_process(pfunc);

    led_line_app_uchar(&led.line_write, led_uchar_toupper(led_str_uchar_next(&led.line_prep.lstr, led.line_prep.zone_start, &led.line_prep.zone_start)));

    led_str_foreach_uchar_zn(&led.line_prep.lstr, led.line_prep.zone_start, led.line_prep.zone_stop)
        led_line_app_uchar(&led.line_write, led_uchar_tolower(foreach.uc));

    led_zn_post_process();
}

// convert the matched zone to camel case, keeping alphanumeric words
void led_fn_impl_case_camel(led_fn_t* pfunc) {
    led_zn_pre_process(pfunc);

    bool wasword = false;
    led_str_foreach_uchar_zn(&led.line_prep.lstr, led.line_prep.zone_start, led.line_prep.zone_stop) {
        bool isword = led_uchar_isalnum(foreach.uc) || foreach.uc == '_';
        if (isword) {
            if (wasword) led_line_app_uchar(&led.line_write, led_uchar_tolower(foreach.uc));
            else led_line_app_uchar(&led.line_write, led_uchar_toupper(foreach.uc));
        }
        wasword = isword;
    }

    led_zn_post_process();
}

// convert the matched zone to snake case separated by underscores
void led_fn_impl_case_snake(led_fn_t* pfunc) {
    led_zn_pre_process(pfunc);

    led_str_foreach_uchar_zn(&led.line_prep.lstr, led.line_prep.zone_start, led.line_prep.zone_stop) {
        led_uchar_t ucnext = led_str_uchar_at(&led.line_write.lstr, foreach.i_next);
        if (led_uchar_isalnum(foreach.uc))
            led_line_app_uchar(&led.line_write, led_uchar_tolower(foreach.uc));
        else if (ucnext != '_')
            led_line_app_uchar(&led.line_write, '_');
    }

    led_zn_post_process();
}

// surround the zone with quote q unless it is already quoted
void led_fn_impl_quote_base(led_fn_t* pfunc, led_uchar_t q) {
    led_zn_pre_process(pfunc);

    if (! (led_str_uchar_at(&led.line_prep.lstr, led.line_prep.zone_start) == q && led_str_uchar_at(&led.line_prep.lstr, led.line_prep.zone_stop - 1) == q) ) {
        led_debug("led_fn_impl_quote_base: quote active");
        led_line_app_uchar(&led.line_write, q);
        led_line_append_zn(&led.line_write, &led.line_prep);
        led_line_app_uchar(&led.line_write, q);
    }
    else
        led_line_append_zn(&led.line_write, &led.line_prep);

    led_zn_post_process();
}

// surround the zone with single quotes
void led_fn_impl_quote_simple(led_fn_t* pfunc) { led_fn_impl_quote_base(pfunc, '\''); }
// surround the zone with double quotes
void led_fn_impl_quote_double(led_fn_t* pfunc) { led_fn_impl_quote_base(pfunc, '"'); }
// surround the zone with backticks
void led_fn_impl_quote_back(led_fn_t* pfunc) { led_fn_impl_quote_base(pfunc, '`'); }

// remove matching outer quote characters from the zone when present
void led_fn_impl_quote_remove(led_fn_t* pfunc) {
    const char QUOTES[] = "'\"`";
    led_zn_pre_process(pfunc);

    bool found = false;
    led_foreach_char(QUOTES)
        if (led_str_uchar_at(&led.line_prep.lstr, led.line_prep.zone_start) == (led_uchar_t)foreach.c
            && led_str_uchar_at(&led.line_prep.lstr, led.line_prep.zone_stop - 1) == (led_uchar_t)foreach.c) {
            found = true;
            led_debug("led_fn_impl_quote_remove: quote found %c", foreach.c);
            break;
        }
    if (found)
        led_line_app_zn(&led.line_write, &led.line_prep.lstr, led.line_prep.zone_start + 1, led.line_prep.zone_stop - 1);
    else
        led_line_append_zn(&led.line_write, &led.line_prep);

    led_zn_post_process();
}

//TODO use led_str trim functions

// trim leading and trailing whitespace from the zone
void led_fn_impl_trim(led_fn_t* pfunc) {
    led_zn_pre_process(pfunc);

    led_str_foreach_uchar_zn(&led.line_prep.lstr, led.line_prep.zone_start, led.line_prep.zone_stop) {
        if (!led_uchar_isspace(foreach.uc)) {
            led_line_app_zn(&led.line_write, &led.line_prep.lstr, foreach.i, led.line_prep.zone_stop);
            break;
        }
    }

    led_str_foreach_uchar_zn_r(&led.line_prep.lstr, led.line_prep.zone_start, led.line_prep.zone_stop) {
        if (!led_uchar_isspace(foreach.uc)) {
            led_line_app_zn(&led.line_write, &led.line_prep.lstr, led.line_prep.zone_start, foreach.i_next);
            break;
        }
    }

    led_zn_post_process();
}

// trim leading whitespace from the zone
void led_fn_impl_trim_left(led_fn_t* pfunc) {
    led_zn_pre_process(pfunc);

    led_str_foreach_uchar_zn(&led.line_prep.lstr, led.line_prep.zone_start, led.line_prep.zone_stop) {
        if (!led_uchar_isspace(foreach.uc)) {
            led_line_app_zn(&led.line_write, &led.line_prep.lstr, foreach.i, led.line_prep.zone_stop);
            break;
        }
    }

    led_zn_post_process();
}

// trim trailing whitespace from the zone
void led_fn_impl_trim_right(led_fn_t* pfunc) {
    led_zn_pre_process(pfunc);

    led_str_foreach_uchar_zn_r(&led.line_prep.lstr, led.line_prep.zone_start, led.line_prep.zone_stop) {
        if (!led_uchar_isspace(foreach.uc)) {
            led_line_app_zn(&led.line_write, &led.line_prep.lstr, led.line_prep.zone_start, foreach.i_next);
            break;
        }
    }

    led_zn_post_process();
}

// base64-encode the matched zone into line_write
// uses temporary line storage and strips the encoder trailing newline
void led_fn_impl_base64_encode(led_fn_t* pfunc) {
    led_zn_pre_process(pfunc);

    led_line_t* b64line = &led.line_tmp[1];
    led_line_init(b64line);
    base64_encodestate base64_state;
    size_t count = 0;
    size_t inlen = led.line_prep.zone_stop - led.line_prep.zone_start;
    led_assert(inlen <= INT_MAX, LED_ERR_INTERNAL, "Base64 input too large");
    size_t blocks = inlen / 3 + (inlen % 3 != 0);
    led_assert(blocks <= (SIZE_MAX - 2) / 4, LED_ERR_INTERNAL, "Base64 output too large");
    led_line_ensure(b64line, blocks * 4 + 2);

    base64_init_encodestate(&base64_state);
    count = base64_encode_block(
        led_str_str_at(&led.line_prep.lstr, led.line_prep.zone_start),
        (int)inlen,
        b64line->buf,
        &base64_state);
    count += base64_encode_blockend(
        b64line->buf + count,
        &base64_state);
    // remove newline and final 0
    count--;
    b64line->buf[count] = '\0';
    b64line->lstr.str = b64line->buf;
    b64line->lstr.len = count;
    b64line->lstr.size = b64line->cap;

    led_line_app_zn(&led.line_write, &b64line->lstr, 0, b64line->lstr.len);
    led_zn_post_process();
}

// base64-decode the matched zone into line_write
void led_fn_impl_base64_decode(led_fn_t* pfunc) {
    led_zn_pre_process(pfunc);

    led_line_t* b64line = &led.line_tmp[1];
    led_line_init(b64line);
    base64_decodestate base64_state;
    size_t count = 0;
    size_t inlen = led.line_prep.zone_stop - led.line_prep.zone_start;
    led_assert(inlen <= INT_MAX, LED_ERR_INTERNAL, "Base64 input too large");
    led_line_ensure(b64line, inlen + 1);

    base64_init_decodestate(&base64_state);
    count = base64_decode_block(
        led_str_str_at(&led.line_prep.lstr, led.line_prep.zone_start),
        (int)inlen,
        b64line->buf,
        &base64_state);
    b64line->buf[count] = '\0';
    b64line->lstr.str = b64line->buf;
    b64line->lstr.len = count;
    b64line->lstr.size = b64line->cap;

    led_line_app_zn(&led.line_write, &b64line->lstr, 0, b64line->lstr.len);
    led_zn_post_process();
}

// percent-encode the matched zone as UTF-8 bytes
void led_fn_impl_url_encode(led_fn_t* pfunc) {
    static const char NOTRESERVED[] = "-._~";
    static const char HEX[] = "0123456789ABCDEF";
    char pcbuf[4] = "%00";

    led_zn_pre_process(pfunc);

    led_str_foreach_uchar_zn(&led.line_prep.lstr, led.line_prep.zone_start, led.line_prep.zone_stop)
        // we encode UTF8 chars byte per byte.
        if (led_uchar_isalnum(foreach.uc) || led_uchar_in_str(foreach.uc, NOTRESERVED))
            led_line_app_uchar(&led.line_write, foreach.uc);
        else {
            led_uchar_t uc = foreach.uc;
            size_t uc_size = foreach.uc_size;
            led_foreach_int(uc_size) {
                uint8_t cbyte = uc >> (8*(uc_size-1 - foreach.i));
                pcbuf[1] = HEX[(cbyte >> 4) & 0x0F];
                pcbuf[2] = HEX[cbyte & 0x0F];
                led_line_app_str(&led.line_write, pcbuf);
            }
        }
    led_zn_post_process();
}

// backslash-escape non-shell-safe characters in the matched zone
void led_fn_impl_shell_escape(led_fn_t* pfunc) {
    static const char fname_stdchar_table[] = "/._-~:=%";
    led_str_decl_str(table, fname_stdchar_table);

    led_zn_pre_process(pfunc);

    led_str_foreach_uchar_zn(&led.line_prep.lstr, led.line_prep.zone_start, led.line_prep.zone_stop)
        if (led_uchar_isalnum(foreach.uc) || led_str_has_uchar(&table, foreach.uc))
            led_line_app_uchar(&led.line_write, foreach.uc);
        else {
            led_line_app_uchar(&led.line_write, '\\');
            led_line_app_uchar(&led.line_write, foreach.uc);
        }

    led_zn_post_process();
}

// remove one backslash before each escaped character in the zone
void led_fn_impl_shell_unescape(led_fn_t* pfunc) {
    led_zn_pre_process(pfunc);

    bool prev_is_esc = false;
    led_str_foreach_uchar_zn(&led.line_prep.lstr, led.line_prep.zone_start, led.line_prep.zone_stop) {
        if (!prev_is_esc && foreach.uc == '\\')
            prev_is_esc = true;
        else
            led_line_app_uchar(&led.line_write, foreach.uc);
    }
    led_zn_post_process();
}

// replace the zone with its canonical real path when resolution succeeds
// falls back to the original zone text when realpath fails
void led_fn_impl_realpath(led_fn_t* pfunc) {
    led_zn_pre_process(pfunc);

    led_line_t* resolved = &led.line_tmp[1];
#ifdef PATH_MAX
    led_line_ensure(resolved, PATH_MAX + 1);
#else
    led_line_ensure(resolved, LED_BUF_MIN);
#endif
    char c = led.line_prep.buf[led.line_prep.zone_stop]; // temporary save this char for realpath function
    led.line_prep.buf[led.line_prep.zone_stop] = '\0';
    if (realpath(led_str_str_at(&led.line_prep.lstr, led.line_prep.zone_start), resolved->buf) != NULL ) {
        led.line_prep.buf[led.line_prep.zone_stop] = c;
        led_line_app_str(&led.line_write, resolved->buf);
    }
    else {
        led.line_prep.buf[led.line_prep.zone_stop] = c;
        led_line_append_zn(&led.line_write, &led.line_prep);
    }
    led_zn_post_process();
}

// replace the zone with the dirname of the zone path
void led_fn_impl_dirname(led_fn_t* pfunc) {
    led_zn_pre_process(pfunc);

    const char* dir = dirname(led_str_str_at(&led.line_prep.lstr, led.line_prep.zone_start));
    if (dir != NULL) led_line_app_str(&led.line_write, dir);
    else led_line_append_zn(&led.line_write, &led.line_prep);

    led_zn_post_process();
}

// replace the zone with the basename of the zone path
void led_fn_impl_basename(led_fn_t* pfunc) {
    led_zn_pre_process(pfunc);

    const char* fname = basename(led_str_str_at(&led.line_prep.lstr, led.line_prep.zone_start));
    if (fname != NULL) led_line_app_str(&led.line_write, fname);
    else led_line_append_zn(&led.line_write, &led.line_prep);

    led_zn_post_process();
}

// reverse the order of characters in the matched zone
void led_fn_impl_revert(led_fn_t* pfunc) {
    led_zn_pre_process(pfunc);

    led_str_foreach_uchar_zn_r(&led.line_prep.lstr, led.line_prep.zone_start, led.line_prep.zone_stop)
        led_line_app_uchar(&led.line_write, foreach.uc);

    led_zn_post_process();
}

// copy the nth field from the zone using a set of separator characters
// fields are numbered from zero and separators are treated as character classes
void led_fn_impl_field_base(led_fn_t* pfunc, const char* field_sep) {
    led_zn_pre_process(pfunc);

    led_str_decl_str(sepsval, field_sep);
    size_t field_n = pfunc->arg[0].uval;
    size_t n = 0;
    bool was_sep = false;

    led_str_foreach_uchar_zn(&led.line_prep.lstr, led.line_prep.zone_start, led.line_prep.zone_stop) {
        bool is_sep = led_str_has_uchar(&sepsval, foreach.uc);
        led_debug("i=%lu sep=%d was=%d char=%c n=%lu", foreach.i, is_sep, was_sep, foreach.uc, n);
        if (was_sep && !is_sep) n++;
        if (n == field_n) {
            if (is_sep) break;
            led_line_app_uchar(&led.line_write, foreach.uc);
        }
        was_sep = is_sep;
    }

    led_zn_post_process();
}

// extract a field separated by explicit argument 1 separators
void led_fn_impl_field(led_fn_t* pfunc) { led_fn_impl_field_base(pfunc, led_str_str(&pfunc->arg[1].lstr)); }
// extract a field separated by commas or semicolons
void led_fn_impl_field_csv(led_fn_t* pfunc) { led_fn_impl_field_base(pfunc, ",;"); }
// extract a field separated by whitespace
void led_fn_impl_field_space(led_fn_t* pfunc) { led_fn_impl_field_base(pfunc, " \t\n"); }
// extract a field separated by commas, semicolons, or whitespace
void led_fn_impl_field_mixed(led_fn_t* pfunc) { led_fn_impl_field_base(pfunc, ",; \t\n"); }

// find a key entry within a byte range and return its value offsets
// skips leading blanks and accepts blank or explicit separators per line
static bool led_fn_helper_kv_find(led_str_t* input, size_t start, size_t stop,
                                  led_str_t* key, led_str_t* sep,
                                  size_t* val_start, size_t* val_stop) {
    size_t line_start = start;
    while (line_start < stop) {
        size_t line_stop = led_str_line_stop(input, line_start, stop);
        size_t key_pos = led_str_find_notblank_zn(input, line_start, line_stop);
        if (key->len <= line_stop - key_pos
            && led_str_startswith_at(input, key, key_pos)) {
            size_t sep_pos = key_pos + key->len;
            if (!sep) {
                size_t val_pos = led_str_find_notblank_zn(input, sep_pos, line_stop);
                if (val_pos > sep_pos) {
                    *val_start = val_pos;
                    *val_stop = line_stop;
                    return true;
                }
            }
            else {
                sep_pos = led_str_find_notblank_zn(input, sep_pos, line_stop);
                if (sep->len <= line_stop - sep_pos
                    && led_str_startswith_at(input, sep, sep_pos)) {
                    size_t val_pos = led_str_find_notblank_zn(input, sep_pos + sep->len, line_stop);
                    *val_start = val_pos;
                    *val_stop = line_stop;
                    return true;
                }
            }
        }
        line_start = line_stop + 1;
    }
    return false;
}

// extract comma-separated key values from the matched zone
// outputs each found value on its own line in requested key order
void led_fn_impl_key_value(led_fn_t* pfunc) {
    led_str_t* keys = &pfunc->arg[0].lstr;
    led_str_t* sep = NULL;
    if (pfunc->arg_count > 1
        && led_str_iscontent(&pfunc->arg[1].lstr)
        && !led_str_isblank(&pfunc->arg[1].lstr))
        sep = &pfunc->arg[1].lstr;

    led_zn_pre_process(pfunc);
    led_str_t* input = &led.line_prep.lstr;
    size_t zone_start = led.line_prep.zone_start;
    size_t zone_stop = led.line_prep.zone_stop;
    size_t output_count = 0;
    size_t key_start = 0;

    while (key_start < keys->len) {
        size_t key_stop = led_str_find_uchar_zn(keys, ',', key_start, keys->len);
        if (key_stop > key_start) {
            led_str_t key;
            led_str_clone(&key, keys);
            key.str += key_start;
            key.len = key_stop - key_start;
            size_t val_start, val_stop;
            if (led_fn_helper_kv_find(input, zone_start, zone_stop,
                                      &key, sep, &val_start, &val_stop)) {
                if (output_count > 0)
                    led_line_app_uchar(&led.line_write, '\n');
                led_line_app_zn(&led.line_write, input, val_start, val_stop);
                output_count++;
                led.report.match_found = true;
            }
        }
        key_start = key_stop + 1;
    }

    led_zn_post_process();
}

// remove newline characters from line_prep into line_write
void led_fn_impl_join(led_fn_t* pfunc) {
    (void) pfunc;
    led_str_foreach_uchar(&led.line_prep.lstr) {
        if (foreach.uc != '\n') led_line_app_uchar(&led.line_write, foreach.uc);
    }
}

// copy line content into line_write replacing separator characters with newlines
void led_fn_impl_split_base(led_fn_t* pfunc, const char* field_sep) {
    led_str_decl_str(sepsval, field_sep);
    led_zn_pre_process(pfunc);

    led_str_foreach_uchar_zn(&led.line_prep.lstr, led.line_prep.zone_start, led_str_len(&led.line_prep.lstr)) {
        if ( led_str_has_uchar(&sepsval, foreach.uc) ) foreach.uc = '\n';
        led_line_app_uchar(&led.line_write, foreach.uc);
    }
    led_zn_post_process();
}

// split line content using separator characters from argument 0
void led_fn_impl_split(led_fn_t* pfunc) { led_fn_impl_split_base(pfunc, led_str_str(&pfunc->arg[0].lstr)); }
// split line content using spaces, tabs, and newlines
void led_fn_impl_split_space(led_fn_t* pfunc) { led_fn_impl_split_base(pfunc, " \t\n"); }
// split line content using commas and semicolons
void led_fn_impl_split_csv(led_fn_t* pfunc) { led_fn_impl_split_base(pfunc, ",;"); }
// split line content using commas, semicolons, and whitespace
void led_fn_impl_split_mixed(led_fn_t* pfunc) { led_fn_impl_split_base(pfunc, ",; \t\n"); }

// replace zone characters with random characters from a charset
void led_fn_impl_randomize_base(led_fn_t* pfunc, const char* charset, size_t len) {
    led_zn_pre_process(pfunc);

    led_str_foreach_uchar_zn(&led.line_prep.lstr, led.line_prep.zone_start, led.line_prep.zone_stop)
        led_line_app_uchar(&led.line_write, charset[rand() % len]);

    led_zn_post_process();
}

const char randomize_table_num[] = "0123456789";
const char randomize_table_alpha[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ";
const char randomize_table_alnum[] = "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ";
const char randomize_table_hexa[] = "0123456789ABCDEF";
const char randomize_table_mixed[] = "0123456789-_/=!:;,~#$*?%abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ";

// replace zone characters with random digits
void led_fn_impl_randomize_num(led_fn_t* pfunc) { led_fn_impl_randomize_base(pfunc, randomize_table_num, sizeof randomize_table_num - 1); }
// replace zone characters with random ASCII letters
void led_fn_impl_randomize_alpha(led_fn_t* pfunc) { led_fn_impl_randomize_base(pfunc, randomize_table_alpha, sizeof randomize_table_alpha -1); }
// replace zone characters with random alphanumeric characters
void led_fn_impl_randomize_alnum(led_fn_t* pfunc) { led_fn_impl_randomize_base(pfunc, randomize_table_alnum, sizeof randomize_table_alnum - 1); }
// replace zone characters with random uppercase hexadecimal digits
void led_fn_impl_randomize_hexa(led_fn_t* pfunc) { led_fn_impl_randomize_base(pfunc, randomize_table_hexa, sizeof randomize_table_hexa - 1); }
// replace zone characters with random mixed symbols and alphanumerics
void led_fn_impl_randomize_mixed(led_fn_t* pfunc) { led_fn_impl_randomize_base(pfunc, randomize_table_mixed, sizeof randomize_table_mixed - 1); }

// return the start offset of the filename part after the last slash
// uses zone_start when the zone contains no slash
size_t led_fn_helper_fname_pos() {
    size_t iname = led_str_rfind_uchar_zn(&led.line_prep.lstr, '/', led.line_prep.zone_start, led.line_prep.zone_stop);
    if (iname == led_str_len(&led.line_prep.lstr)) iname = led.line_prep.zone_start;
    else iname++;
    led_debug("led_fn_helper_fname_pos: iname: %u %s", iname, led_str_str_at(&led.line_prep.lstr, iname));
    return iname;
}

// rewrite the filename after its last slash in lowercase
// keeps dots and joins alphanumeric runs with underscores
void led_fn_impl_fname_lower(led_fn_t* pfunc) {
    led_zn_pre_process(pfunc);

    if (led.line_prep.zone_start < led.line_prep.zone_stop) {
        size_t iname = led_fn_helper_fname_pos();
        led_line_app_zn(&led.line_write, &led.line_prep.lstr, led.line_prep.zone_start, iname);

        led_str_foreach_uchar_zn(&led.line_prep.lstr, iname, led.line_prep.zone_stop) {
            led_uchar_t luc = led_str_uchar_last(&led.line_write.lstr);
            if (led_uchar_isalnum(foreach.uc))
                led_line_app_uchar(&led.line_write, led_uchar_tolower(foreach.uc));
            else if (foreach.uc == '.') {
                if (!led_uchar_isalnum(luc))
                    led_str_trunk_uchar_last(&led.line_write.lstr);
                led_line_app_uchar(&led.line_write, foreach.uc);
            }
            else {
                if (led_uchar_isalnum(luc))
                    led_line_app_uchar(&led.line_write, '_');
            }
        }
    }
    led_zn_post_process();
}

// rewrite the filename after its last slash in uppercase
// keeps dots and joins alphanumeric runs with underscores
void led_fn_impl_fname_upper(led_fn_t* pfunc) {
    led_zn_pre_process(pfunc);

    if (led.line_prep.zone_start < led.line_prep.zone_stop) {
        size_t iname = led_fn_helper_fname_pos();
        led_line_app_zn(&led.line_write, &led.line_prep.lstr, led.line_prep.zone_start, iname);

        led_str_foreach_uchar_zn(&led.line_prep.lstr, iname, led.line_prep.zone_stop) {
            led_uchar_t luc = led_str_uchar_last(&led.line_write.lstr);
            if (led_uchar_isalnum(foreach.uc))
                led_line_app_uchar(&led.line_write, led_uchar_toupper(foreach.uc));
            else if (foreach.uc == '.') {
                if (!led_uchar_isalnum(luc))
                    led_str_trunk_uchar_last(&led.line_write.lstr);
                led_line_app_uchar(&led.line_write, foreach.uc);
            }
            else {
                if (led_uchar_isalnum(luc))
                    led_line_app_uchar(&led.line_write, '_');
            }
        }
    }
    led_zn_post_process();
}

// rewrite the filename after its last slash in camel case
void led_fn_impl_fname_camel(led_fn_t* pfunc) {
    led_zn_pre_process(pfunc);

    if (led.line_prep.zone_start < led.line_prep.zone_stop) {
        size_t iname = led_fn_helper_fname_pos();
        led_line_app_zn(&led.line_write, &led.line_prep.lstr, led.line_prep.zone_start, iname);

        bool wasword = true;
        bool isfirst = true;
        led_str_foreach_uchar_zn(&led.line_prep.lstr, iname, led.line_prep.zone_stop) {
            led_uchar_t luc = led_str_uchar_last(&led.line_write.lstr);
            if (led_uchar_isalnum(luc) && foreach.uc == '.') {
                led_line_app_uchar(&led.line_write, foreach.uc);
                isfirst = true;
            }
            else {
                bool isword = led_uchar_isalnum(foreach.uc);
                if (isword) {
                    if (wasword || isfirst) led_line_app_uchar(&led.line_write, led_uchar_tolower(foreach.uc));
                    else led_line_app_uchar(&led.line_write, led_uchar_toupper(foreach.uc));
                    isfirst = false;
                }
                wasword = isword;
            }
        }
    }
    led_zn_post_process();
}

// rewrite the filename after its last slash in lower snake case
void led_fn_impl_fname_snake(led_fn_t* pfunc) {
    led_zn_pre_process(pfunc);

    if (led.line_prep.zone_start < led.line_prep.zone_stop) {
        size_t iname = led_fn_helper_fname_pos();
        led_line_app_zn(&led.line_write, &led.line_prep.lstr, led.line_prep.zone_start, iname);

        led_str_foreach_uchar_zn(&led.line_prep.lstr, iname, led.line_prep.zone_stop) {
            led_uchar_t luc = led_str_uchar_last(&led.line_write.lstr);
            if (led_uchar_isalnum(foreach.uc))
                led_line_app_uchar(&led.line_write, led_uchar_tolower(foreach.uc));
            else if (foreach.uc == '.') {
                led_str_trunk_uchar(&led.line_write.lstr, '.');
                led_str_trunk_uchar(&led.line_write.lstr, '_');
                led_line_app_uchar(&led.line_write, '.');
            }
            else if (luc != '\0' && luc != '.') {
                led_str_trunk_uchar(&led.line_write.lstr, '_');
                led_line_app_uchar(&led.line_write, '_');
            }
        }
    }
    led_zn_post_process();
}

// repeat the first argument character over the zone or a fixed count
// repeats for each character in the zone when the count argument is zero or omitted
void led_fn_impl_generate(led_fn_t* pfunc) {
    led_zn_pre_process(pfunc);

    led_uchar_t cdup = led_str_uchar_first(&pfunc->arg[0].lstr);

    if ( pfunc->arg[1].uval > 0  ) {
        led_foreach_int(pfunc->arg[1].uval)
            led_line_app_uchar(&led.line_write, cdup);
    }
    else {
        led_str_foreach_uchar_zn(&led.line_prep.lstr, led.line_prep.zone_start, led.line_prep.zone_stop)
            led_line_app_uchar(&led.line_write, cdup);
    }

    led_zn_post_process();
}

led_fn_desc_t LED_FN_TABLE[] = {
    { "s", "substitute", &led_fn_impl_substitute, "Ss", "Substitute", "s/[regex]/replace[/opts]" },
    { "d", "delete", &led_fn_impl_delete, "", "Delete line", "d/" },
    { "i", "insert", &led_fn_impl_insert, "Sp", "Insert line", "i/[regex]/<string>[/N]" },
    { "a", "append", &led_fn_impl_append, "Sp", "Append line", "a/[regex]/<string>[/N]" },
    { "j", "join", &led_fn_impl_join, "", "Join lines (only with pack mode)", "j/" },
    { "db", "delete_blank", &led_fn_impl_delete_blank, "", "Delete blank/empty lines", "db/" },
    { "tr", "translate", &led_fn_impl_translate, "SS", "Translate", "tr/[regex]/chars/chars" },
    { "cl", "case_lower", &led_fn_impl_case_lower, "", "Case to lower", "cl/[regex]" },
    { "cu", "case_upper", &led_fn_impl_case_upper, "", "Case to upper", "cu/[regex]" },
    { "cf", "case_first", &led_fn_impl_case_first, "", "Case first upper", "cf/[regex]" },
    { "cc", "case_camel", &led_fn_impl_case_camel, "", "Case to camel style", "cc/[regex]" },
    { "cs", "case_snake", &led_fn_impl_case_snake, "", "Case to snake style", "cs/[regex]" },
    { "qt", "quote_simple", &led_fn_impl_quote_simple, "", "Quote simple", "qt/[regex]" },
    { "qtd", "quote_double", &led_fn_impl_quote_double, "", "Quote double", "qtd/[regex]" },
    { "qtb", "quote_back", &led_fn_impl_quote_back, "", "Quote back", "qtb/[regex]" },
    { "qtr", "quote_remove", &led_fn_impl_quote_remove, "", "Quote remove", "qtr/[regex]" },
    { "sp", "split", &led_fn_impl_split, "S", "Split using characters", "sp/[regex]/chars" },
    { "spc", "split_csv", &led_fn_impl_split_csv, "", "Split using comma", "spc/[regex]" },
    { "sps", "split_space", &led_fn_impl_split_space, "", "Split using space", "sps/[regex]" },
    { "spm", "split_mixed", &led_fn_impl_split_mixed, "", "Split using comma and space", "spm/[regex]" },
    { "tm", "trim", &led_fn_impl_trim, "", "Trim", "tm/[regex]" },
    { "tml", "trim_left", &led_fn_impl_trim_left, "", "Trim left", "tml/[regex]" },
    { "tmr", "trim_right", &led_fn_impl_trim_right, "", "Trim right", "tmr/[regex]" },
    { "rv", "revert", &led_fn_impl_revert, "", "Revert", "rv/[regex]" },
    { "fld", "field", &led_fn_impl_field, "PSp", "Extract field with separator chars", "fld/[regex]/N/sep[/count: not implemented]" },
    { "fls", "field_space", &led_fn_impl_field_space, "Pp", "Extract field separated by space", "fls/[regex]/N[/count: not implemented]" },
    { "flc", "field_csv", &led_fn_impl_field_csv, "Pp", "Extract field separated by comma", "flc/[regex]/N[/count: not implemented]" },
    { "flm", "field_mixed", &led_fn_impl_field_mixed, "Pp", "Extract field separated by space or comma", "flm/[regex]/N[/count: not implemented]" },
    { "b64e", "base64_encode", &led_fn_impl_base64_encode, "", "Encode base64", "b64e/[regex]" },
    { "b64d", "base64_decode", &led_fn_impl_base64_decode, "", "Decode base64", "b64d/[regex]" },
    { "urle", "url_encode", &led_fn_impl_url_encode, "", "Encode URL", "urle/[regex]" },
    { "she", "shell_escape", &led_fn_impl_shell_escape, "", "Shell escape", "she/[regex]" },
    { "shu", "shell_unescape", &led_fn_impl_shell_unescape, "", "Shell un-escape", "shu/[regex]" },
    { "rp", "realpath", &led_fn_impl_realpath, "", "Convert to real path (canonical)", "rp/[regex]" },
    { "dn", "dirname", &led_fn_impl_dirname, "", "Extract last dir of the path", "dn/[regex]" },
    { "bn", "basename", &led_fn_impl_basename, "", "Extract file of the path", "bn/[regex]" },
    { "fnl", "fname_lower", &led_fn_impl_fname_lower, "", "simplify file name using lower case", "fnl/[regex]" },
    { "fnu", "fname_upper", &led_fn_impl_fname_upper, "", "simplify file name using upper case", "fnu/[regex]" },
    { "fnc", "fname_camel", &led_fn_impl_fname_camel, "", "simplify file name using camel case", "fnc/[regex]" },
    { "fns", "fname_snake", &led_fn_impl_fname_snake, "", "simplify file name using snake case", "fns/[regex]" },
    { "rzn", "randomize_num", &led_fn_impl_randomize_num, "", "Randomize numeric values", "rzn/[regex]" },
    { "rza", "randomize_alpha", &led_fn_impl_randomize_alpha, "", "Randomize alpha values", "rza/[regex]" },
    { "rzan", "randomize_alnum", &led_fn_impl_randomize_alnum, "", "Randomize alpha numeric values", "rzan/[regex]" },
    { "rzh", "randomize_hexa", &led_fn_impl_randomize_hexa, "", "Randomize alpha numeric values", "rzh/[regex]" },
    { "rzm", "randomize_mixed", &led_fn_impl_randomize_mixed, "", "Randomize alpha numeric and custom chars", "rzm/[regex]" },
    { "gen", "generate", &led_fn_impl_generate, "Sp", "Generate chars", "gen/[regex]/<char>[/N]" },
    { "rn", "range_sel", &led_fn_impl_range_sel, "Np", "Range select", "rn/[regex]/start[/count]" },
    { "rnu", "range_unsel", &led_fn_impl_range_unsel, "Np", "Range unselect", "rnu/[regex]/start[/count]" },
    { "r", "register", &led_fn_impl_register, "p", "Register line content", "r/[regex][/N]" },
    { "rr", "register_recall", &led_fn_impl_register_recall, "p", "Register recall to line", "rr/[regex][/N]" },
    { "kv", "key_value", &led_fn_impl_key_value, "Ss", "Extract key values", "kv/[regex]/<key>,<key>[/<sep>]" },
};

#define LED_FN_TABLE_MAX sizeof(LED_FN_TABLE)/sizeof(led_fn_desc_t)

// return the function descriptor at the given table index or abort
led_fn_desc_t* led_fn_table_descriptor(size_t id) {
    led_assert(id < LED_FN_TABLE_MAX, LED_ERR_INTERNAL, "Function index out of table");
    return LED_FN_TABLE + id;
}

// return the number of entries in the processor function table
size_t led_fn_table_size() {
    return LED_FN_TABLE_MAX;
}

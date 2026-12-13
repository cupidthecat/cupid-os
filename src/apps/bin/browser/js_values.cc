/**
 * @file js_values.cc
 * @brief Convert and compare JavaScript values.
 *
 * Numbers use binary64. String comparisons walk UTF-16 code units.
 */

/* JavaScript treats both zero encodings and NaN as false. */
int js_number_truth(double v) {
    return v != 0.0 && v == v;
}

/* coercion */
double js_nan_value() {
    return 0.0 / 0.0;
}

int js_utf8_next(char *s, int end, int *index) {
    int i = *index;
    if (i >= end)
        return -1;
    int b0 = (unsigned char)s[i];
    if (b0 < 0x80) {
        *index = i + 1;
        return b0;
    }

    if (b0 >= 0xC2 && b0 <= 0xDF && i + 1 < end) {
        int b1 = (unsigned char)s[i + 1];
        if (b1 >= 0x80 && b1 <= 0xBF) {
            *index = i + 2;
            return ((b0 & 0x1F) << 6) | (b1 & 0x3F);
        }
    }

    if (b0 >= 0xE0 && b0 <= 0xEF && i + 2 < end) {
        int b1 = (unsigned char)s[i + 1];
        int b2 = (unsigned char)s[i + 2];
        int valid_second = b1 >= 0x80 && b1 <= 0xBF;
        if (b0 == 0xE0 && b1 < 0xA0)
            valid_second = 0;
        if (b0 == 0xED && b1 >= 0xA0)
            valid_second = 0;
        if (valid_second && b2 >= 0x80 && b2 <= 0xBF) {
            *index = i + 3;
            return ((b0 & 0x0F) << 12) | ((b1 & 0x3F) << 6) | (b2 & 0x3F);
        }
    }

    if (b0 >= 0xF0 && b0 <= 0xF4 && i + 3 < end) {
        int b1 = (unsigned char)s[i + 1];
        int b2 = (unsigned char)s[i + 2];
        int b3 = (unsigned char)s[i + 3];
        int valid_second = b1 >= 0x80 && b1 <= 0xBF;
        if (b0 == 0xF0 && b1 < 0x90)
            valid_second = 0;
        if (b0 == 0xF4 && b1 > 0x8F)
            valid_second = 0;
        if (valid_second && b2 >= 0x80 && b2 <= 0xBF && b3 >= 0x80 && b3 <= 0xBF) {
            *index = i + 4;
            return ((b0 & 0x07) << 18) | ((b1 & 0x3F) << 12) | ((b2 & 0x3F) << 6) | (b3 & 0x3F);
        }
    }

    /* Keep malformed input deterministic without reading past its byte. */
    *index = i + 1;
    return b0;
}

int js_number_space(int c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == 11 || c == 12 || c == 0x00A0 ||
           c == 0x1680 || (c >= 0x2000 && c <= 0x200A) || c == 0x2028 || c == 0x2029 ||
           c == 0x202F || c == 0x205F || c == 0x3000 || c == 0xFEFF;
}

void js_trim_number_string(char *s, int length, int *start_out, int *end_out) {
    int i = 0;
    int start = length;
    int end = 0;
    int found = 0;
    while (i < length) {
        int byte_start = i;
        int codepoint = js_utf8_next(s, length, &i);
        if (!js_number_space(codepoint)) {
            if (!found)
                start = byte_start;
            end = i;
            found = 1;
        }
    }
    if (!found)
        start = end;
    *start_out = start;
    *end_out = end;
}

int js_number_string_matches(char *s, int start, int end, char *word) {
    int i = start;
    int w = 0;
    while (i < end && word[w] && s[i] == word[w]) {
        i = i + 1;
        w = w + 1;
    }
    return i == end && word[w] == 0;
}

double js_to_number_at(int idx) {
    int t = jvs_tag[idx];
    if (t == JS_VAL_NUM)
        return jvs_num[idx];
    if (t == JS_VAL_BOOL)
        return jvs_num[idx];
    if (t == JS_VAL_NULL)
        return 0.0;
    if (t == JS_VAL_UNDEF)
        return js_nan_value();
    if (t == JS_VAL_STR) {
        char *s = js_str_pool + jvs_str_off[idx];
        int i = 0;
        int end = jvs_str_len[idx];
        js_trim_number_string(s, end, &i, &end);
        if (i == end)
            return 0.0;

        int sign_negative = 0;
        int sign_present = 0;
        if (s[i] == '-' || s[i] == '+') {
            sign_negative = s[i] == '-';
            sign_present = 1;
            i = i + 1;
        }
        if (i == end)
            return js_nan_value();

        if (js_number_string_matches(s, i, end, "Infinity")) {
            double infinity = 1.0 / 0.0;
            if (sign_negative)
                return -infinity;
            return infinity;
        }

        if (!sign_present && i + 2 <= end && s[i] == '0' &&
            (s[i + 1] == 'x' || s[i + 1] == 'X' || s[i + 1] == 'b' || s[i + 1] == 'B' ||
             s[i + 1] == 'o' || s[i + 1] == 'O')) {
            int prefix = s[i + 1];
            int base = 16;
            if (prefix == 'b' || prefix == 'B')
                base = 2;
            else if (prefix == 'o' || prefix == 'O')
                base = 8;
            i = i + 2;
            int digits = 0;
            double radix_value = 0.0;
            while (i < end) {
                int digit = js_digit_value((unsigned char)s[i]);
                if (digit < 0 || digit >= base)
                    return js_nan_value();
                radix_value = radix_value * (double)base + (double)digit;
                digits = digits + 1;
                i = i + 1;
            }
            if (digits == 0)
                return js_nan_value();
            return radix_value;
        }

        double v = 0.0;
        int digits = 0;
        while (i < end && s[i] >= '0' && s[i] <= '9') {
            v = v * 10.0 + (double)(s[i] - '0');
            i = i + 1;
            digits = digits + 1;
        }
        if (i < end && s[i] == '.') {
            i = i + 1;
            double frac = 0.1;
            while (i < end && s[i] >= '0' && s[i] <= '9') {
                v = v + frac * (double)(s[i] - '0');
                frac = frac * 0.1;
                i = i + 1;
                digits = digits + 1;
            }
        }
        if (digits == 0)
            return js_nan_value();

        if (i < end && (s[i] == 'e' || s[i] == 'E')) {
            i = i + 1;
            int exponent_negative = 0;
            if (i < end && (s[i] == '+' || s[i] == '-')) {
                exponent_negative = s[i] == '-';
                i = i + 1;
            }
            int exponent = 0;
            int exponent_digits = 0;
            while (i < end && s[i] >= '0' && s[i] <= '9') {
                if (exponent < 400) {
                    exponent = exponent * 10 + (s[i] - '0');
                    if (exponent > 400)
                        exponent = 400;
                }
                exponent_digits = exponent_digits + 1;
                i = i + 1;
            }
            if (exponent_digits == 0)
                return js_nan_value();
            while (exponent > 0) {
                v = exponent_negative ? v / 10.0 : v * 10.0;
                exponent = exponent - 1;
            }
        }
        if (i != end)
            return js_nan_value();
        if (sign_negative)
            return -v;
        return v;
    }
    return js_nan_value();
}

int js_to_bool_at(int idx) {
    int t = jvs_tag[idx];
    if (t == JS_VAL_UNDEF || t == JS_VAL_NULL)
        return 0;
    if (t == JS_VAL_BOOL)
        return js_number_truth(jvs_num[idx]);
    if (t == JS_VAL_NUM)
        return js_number_truth(jvs_num[idx]);
    if (t == JS_VAL_STR)
        return jvs_str_len[idx] > 0;
    return 1; /* objects/funcs always truthy */
}

/* Format an int into buf. Returns count. Caller's buf must be >=12 bytes. */
int js_format_int(int v, char *buf) {
    int b = 0;
    if (v == (-2147483647 - 1)) {
        char *minimum = "-2147483648";
        while (minimum[b]) {
            buf[b] = minimum[b];
            b = b + 1;
        }
        buf[b] = 0;
        return b;
    }
    if (v < 0) {
        buf[b] = '-';
        b = b + 1;
        v = 0 - v;
    }
    char tmp[16];
    int tn = 0;
    if (v == 0) {
        tmp[tn] = '0';
        tn = tn + 1;
    }
    while (v > 0 && tn < 15) {
        tmp[tn] = '0' + (v % 10);
        v = v / 10;
        tn = tn + 1;
    }
    while (tn > 0) {
        tn = tn - 1;
        buf[b] = tmp[tn];
        b = b + 1;
    }
    buf[b] = 0;
    return b;
}

int js_format_positive_integer(double value, char *buf) {
    char reversed[32];
    int count = 0;
    if (value == 0.0) {
        buf[0] = '0';
        buf[1] = 0;
        return 1;
    }
    while (value >= 1.0 && count < 31) {
        int digit = (int)fmod(value, 10.0);
        reversed[count] = '0' + digit;
        count = count + 1;
        value = (value - (double)digit) / 10.0;
    }
    int length = count;
    for (int i = 0; i < length; i++) {
        count = count - 1;
        buf[i] = reversed[count];
    }
    buf[length] = 0;
    return length;
}

int js_format_large_uint_key(double value, char *buf) {
    return js_format_positive_integer(value, buf);
}

int js_append_fraction_six(double fraction, char *buf, int b) {
    int micros = (int)(fraction * 1000000.0);
    if (micros <= 0)
        return b;
    buf[b] = '.';
    b = b + 1;
    int trimmed = micros;
    while (trimmed > 0 && (trimmed % 10) == 0)
        trimmed = trimmed / 10;
    int leading = 6;
    int width = micros;
    while (width > 0) {
        width = width / 10;
        leading = leading - 1;
    }
    while (leading > 0) {
        buf[b] = '0';
        b = b + 1;
        leading = leading - 1;
    }
    char digits[16];
    int length = js_format_int(trimmed, digits);
    for (int i = 0; i < length; i++) {
        buf[b] = digits[i];
        b = b + 1;
    }
    return b;
}

/* Format a double without %f. The buffer must hold at least 64 bytes. */
int js_format_num(double v, char *buf) {
    int b = 0;
    char *special;
    double cancelled;
    if (v != v) {
        special = "NaN";
        while (special[b]) {
            buf[b] = special[b];
            b = b + 1;
        }
        buf[b] = 0;
        return b;
    }
    cancelled = v + -v;
    if (cancelled != cancelled) {
        if (v < 0.0) {
            buf[b] = '-';
            b = b + 1;
        }
        special = "Infinity";
        int i = 0;
        while (special[i]) {
            buf[b] = special[i];
            b = b + 1;
            i = i + 1;
        }
        buf[b] = 0;
        return b;
    }
    if (v < 0.0) {
        buf[b] = '-';
        b = b + 1;
        v = -v;
    }
    if (v >= 1e21 || (v > 0.0 && v < 0.000001)) {
        int exponent = 0;
        while (v >= 10.0 && exponent < 400) {
            v = v / 10.0;
            exponent = exponent + 1;
        }
        while (v > 0.0 && v < 1.0 && exponent > -400) {
            v = v * 10.0;
            exponent = exponent - 1;
        }
        int leading_digit = (int)v;
        buf[b] = '0' + leading_digit;
        b = b + 1;
        b = js_append_fraction_six(v - (double)leading_digit, buf, b);
        buf[b] = 'e';
        b = b + 1;
        if (exponent >= 0) {
            buf[b] = '+';
            b = b + 1;
        }
        char exponent_text[16];
        int exponent_length = js_format_int(exponent, exponent_text);
        for (int i = 0; i < exponent_length; i++) {
            buf[b] = exponent_text[i];
            b = b + 1;
        }
    } else {
        double fraction = fmod(v, 1.0);
        double integer_value = v - fraction;
        char integer_text[32];
        int integer_length = js_format_positive_integer(integer_value, integer_text);
        for (int i = 0; i < integer_length; i++) {
            buf[b] = integer_text[i];
            b = b + 1;
        }
        b = js_append_fraction_six(fraction, buf, b);
    }
    buf[b] = 0;
    return b;
}

int js_to_string_at(int idx, char *buf, int max) {
    int t = jvs_tag[idx];
    if (t == JS_VAL_UNDEF) {
        char *s = "undefined";
        int i = 0;
        while (s[i] && i < max - 1) {
            buf[i] = s[i];
            i = i + 1;
        }
        buf[i] = 0;
        return i;
    }
    if (t == JS_VAL_NULL) {
        char *s = "null";
        int i = 0;
        while (s[i] && i < max - 1) {
            buf[i] = s[i];
            i = i + 1;
        }
        buf[i] = 0;
        return i;
    }
    if (t == JS_VAL_BOOL) {
        char *s = js_number_truth(jvs_num[idx]) ? "true" : "false";
        int i = 0;
        while (s[i] && i < max - 1) {
            buf[i] = s[i];
            i = i + 1;
        }
        buf[i] = 0;
        return i;
    }
    if (t == JS_VAL_NUM) {
        char fbuf[64];
        int fl = js_format_num(jvs_num[idx], fbuf);
        if (fl > max - 1)
            fl = max - 1;
        int fk = 0;
        while (fk < fl) {
            buf[fk] = fbuf[fk];
            fk = fk + 1;
        }
        buf[fl] = 0;
        return fl;
    }
    if (t == JS_VAL_STR) {
        int i = 0;
        int n = jvs_str_len[idx];
        char *s = js_str_pool + jvs_str_off[idx];
        while (i < n && i < max - 1) {
            buf[i] = s[i];
            i = i + 1;
        }
        buf[i] = 0;
        return i;
    }
    char *s = "[object]";
    int i = 0;
    while (s[i] && i < max - 1) {
        buf[i] = s[i];
        i = i + 1;
    }
    buf[i] = 0;
    return i;
}

void js_concat_at(int a, int b) {
    char left_scratch[64];
    char right_scratch[64];
    char *left = left_scratch;
    char *right = right_scratch;
    int left_len;
    int right_len;
    if (jvs_tag[a] == JS_VAL_STR) {
        left = js_str_pool + jvs_str_off[a];
        left_len = jvs_str_len[a];
    } else {
        left_len = js_to_string_at(a, left_scratch, 64);
    }
    if (jvs_tag[b] == JS_VAL_STR) {
        right = js_str_pool + jvs_str_off[b];
        right_len = jvs_str_len[b];
    } else {
        right_len = js_to_string_at(b, right_scratch, 64);
    }

    int available = JS_STR_POOL - js_str_pool_pos;
    if (left_len > available - 1 || right_len > available - 1 - left_len) {
        js_set_err("js: string pool full");
        jvs_top = a;
        return;
    }

    int off = js_str_pool_pos;
    int p = 0;
    int i = 0;
    while (i < left_len) {
        js_str_pool[off + p] = left[i];
        p = p + 1;
        i = i + 1;
    }
    i = 0;
    while (i < right_len) {
        js_str_pool[off + p] = right[i];
        p = p + 1;
        i = i + 1;
    }
    js_str_pool[off + p] = 0;
    js_str_pool_pos = off + p + 1;
    jvs_top = a;
    js_push_str(off, p);
}

int js_utf16_next(char *s, int length, int *index, int *pending) {
    if (*pending >= 0) {
        int unit = *pending;
        *pending = -1;
        return unit;
    }
    int codepoint = js_utf8_next(s, length, index);
    if (codepoint < 0)
        return -1;
    if (codepoint <= 0xFFFF)
        return codepoint;
    codepoint = codepoint - 0x10000;
    *pending = 0xDC00 | (codepoint & 0x3FF);
    return 0xD800 | (codepoint >> 10);
}

int js_string_compare_at(int a, int b) {
    char *left = js_str_pool + jvs_str_off[a];
    char *right = js_str_pool + jvs_str_off[b];
    int left_len = jvs_str_len[a];
    int right_len = jvs_str_len[b];
    int left_index = 0;
    int right_index = 0;
    int left_pending = -1;
    int right_pending = -1;
    while (1) {
        int lc = js_utf16_next(left, left_len, &left_index, &left_pending);
        int rc = js_utf16_next(right, right_len, &right_index, &right_pending);
        if (lc < 0 && rc < 0)
            return 0;
        if (lc < 0)
            return -1;
        if (rc < 0)
            return 1;
        if (lc < rc)
            return -1;
        if (lc > rc)
            return 1;
    }
}

int js_same_type_eq_at(int a, int b) {
    int tag = jvs_tag[a];
    if (tag != jvs_tag[b])
        return 0;
    if (tag == JS_VAL_UNDEF || tag == JS_VAL_NULL)
        return 1;
    if (tag == JS_VAL_NUM || tag == JS_VAL_BOOL) {
        return jvs_num[a] == jvs_num[b];
    }
    if (tag == JS_VAL_STR)
        return js_string_compare_at(a, b) == 0;
    if (tag == JS_VAL_OBJ || tag == JS_VAL_ARR || tag == JS_VAL_FUNC) {
        return jvs_obj_idx[a] == jvs_obj_idx[b];
    }
    if (tag == JS_VAL_NATIVE) {
        return jvs_native_id[a] == jvs_native_id[b];
    }
    if (tag == JS_VAL_DOMNODE || tag == JS_VAL_STYLE) {
        return jvs_dom_idx[a] == jvs_dom_idx[b];
    }
    return 0;
}

int js_eq_at(int a, int b) {
    int ta = jvs_tag[a];
    int tb = jvs_tag[b];
    if (ta == tb)
        return js_same_type_eq_at(a, b);
    if ((ta == JS_VAL_NULL && tb == JS_VAL_UNDEF) || (ta == JS_VAL_UNDEF && tb == JS_VAL_NULL))
        return 1;
    if ((ta == JS_VAL_NUM && tb == JS_VAL_STR) || (ta == JS_VAL_STR && tb == JS_VAL_NUM)) {
        return js_to_number_at(a) == js_to_number_at(b);
    }
    if (ta == JS_VAL_BOOL) {
        if (tb == JS_VAL_NUM)
            return jvs_num[a] == jvs_num[b];
        if (tb == JS_VAL_STR)
            return jvs_num[a] == js_to_number_at(b);
        return 0;
    }
    if (tb == JS_VAL_BOOL) {
        if (ta == JS_VAL_NUM)
            return jvs_num[a] == jvs_num[b];
        if (ta == JS_VAL_STR)
            return js_to_number_at(a) == jvs_num[b];
        return 0;
    }
    return 0;
}

int js_strict_eq_at(int a, int b) {
    if (jvs_tag[a] != jvs_tag[b])
        return 0;
    return js_same_type_eq_at(a, b);
}

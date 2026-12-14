// help: Check integer widths, wide arithmetic, and C declarations
// help: Usage: feature24_widetypes

/**
 * @file feature24_widetypes.cc
 * @brief Check integer widths and wide arithmetic.
 *
 * The test passes wide values through calls and switch dispatch.
 * Declarations include storage classes and the control flow tests use goto.
 */

extern int unused_extern_var;
static float wide_float_initializer = 0x8000008000000001ULL;
enum WideFixture { WideBase = 1ULL << 32, WideNext };
static U64 wide_table[WideNext - WideBase + 1] = { WideBase, WideNext };
static I16 narrow_table[2] = { -32.75, 17.5f };

inline int square_inline(int x) {
    return x * x;
}

register int __attribute__((unused)) maybe_reg;

U64 add_wide(U64 value, int increment) {
    return value + increment;
}

int check_wide_switch(U64 value) {
    int score = 0;
    switch (value) {
        case 1:
            score += 1;
            break;
        case WideBase + 1:
            score += 2;
        default:
            score += 4;
    }
    return score;
}

struct WideView { int *data; };

int advance_view(const WideView *view) {
    view->data[0] += 2;
    return ++view->data[0];
}

const int *read_view(const WideView *view) {
    return view->data;
}

class WideCounter {
    U64 value;

    U64 *Value() {
        return &self->value;
    }

    U64 Add(U64 amount) {
        self->value += amount;
        return self->value;
    }
};

U64 *counter_value(WideCounter *counter) {
    return counter->Value();
}

void main() {
    int a = 1;
    long b = 2;
    long int c = 3;
    short d = 4;
    short int e = 5;
    signed int f = 6;
    unsigned int g = 7;

    /* Keep the original mixed-width sum and all alias spellings. */
    long long h = 8;
    long long int i = 9;
    int64_t j = 10;
    uint64_t k = 11;
    I64 m = 12;
    U64 n = 13;

    int total = a + b + c + d + e + f + g + h + i + j + k + m + n;
    print_int(total);
    print("\n");

    /* goto + label: parser must accept them. */
    int loop = 0;
again:
    loop = loop + 1;
    if (loop < 3)
        goto again;
    print_int(loop);
    print("\\n");

    U64 values[2];
    values[0] = add_wide(0xffffffffu, 2);
    values[1] = values[0] * 3ULL;
    I64 negative = -0x100000003LL;
    U64 old = values[0]++;
    U64 dividend = 0xfedcba9876543210ULL;
    U64 divisor = 0x100000003ULL;
    U64 remainder = dividend % divisor;
    dividend /= divisor;
    I64 signed_remainder = -0x100000004LL;
    signed_remainder %= 7;
    WideCounter counter;
    counter.value = values[0];
    U64 counted = counter.Add(0x200000001ULL);
    counter.Value()[0LL]++;

    U64 *(*writers[1])(WideCounter *) = {counter_value};
    int writer_index = 0;
    writers[writer_index++](&counter)[0ULL] += 2;

    float wide_float = (float)0x8000008000000001ULL;
    float first = 1.25, second = first + 0.5f;
    double large = 0x100000001ULL, sum = large + second;
    I64 from_double = -4294967297.75;
    double converted = loop == 3 ? counted : 0.0;
    U64 upper = 18446744073709549568.0;
    from_double += 1.75;

    g *= 1.5f;
    U32 word_values[2];
    word_values[0] = 2147483648U;
    word_values[1] = 73;
    word_values[0] -= 0.5;
    int signed_word = -24.75f;
    char byte;
    byte = 230.5;
    int view_value = 5;
    WideView view; view.data = &view_value;
    int (*const steps[1])(const WideView *) = {advance_view};
    int advanced = steps[0](&view);
    const int *(*const readers[1])(const WideView *) = {read_view};
    int observed = readers[0](&view)[0];
    int pinned_value = 5;
    int *const pinned = &pinned_value;
    const int *reader = &view_value;
    reader = pinned;
    *pinned += 2;

    static double rates[][2] = {{-1.25}, {3, 4.5}};
    U64 planes[][2][2] = {{{WideBase}, {counted}}, {{values[1]}}};
    char tags[][4] = {"low", "hi"};
    int skipped = 0;
    int truth = (planes[0][0][0] || ++skipped) && (rates[0][0] || ++skipped);
    U16 halfwords[4] = {81, 60000, 82};
    U16 *const halfword = halfwords + 2;
    I64 previous = -1;
    halfword[previous] += 5000;
    halfword[0]--;

    if (sizeof(h) == 8 && sizeof(n) == 8 && sizeof(values) == 16 &&
        old == 0x100000001ULL && values[0] == 0x100000002ULL &&
        values[1] == 0x300000003ULL && counted == 0x300000003ULL &&
        counter.value == 0x300000006ULL && writer_index == 1 &&
        dividend == 0xfedcba95ULL && remainder == 0x79be0251ULL &&
        signed_remainder == -1 && (negative >> 32) == -2LL && total == 91 && loop == 3 &&
        *(U32 *)&wide_float == 0x5f000001u && *(U32 *)&wide_float_initializer == 0x5f000001u &&
        from_double == -4294967295LL && converted == 12884901891.0 &&
        second == 1.75f && sum == 4294967298.75 && advanced == 8 && view_value == 8 &&
        reader[0] == 7 && pinned_value == 7 && observed == advanced &&
        upper == 0xfffffffffffff800ULL && wide_table[0] == 0x100000000ULL &&
        check_wide_switch(wide_table[1]) == 6 && check_wide_switch(1) == 1 &&
        g == 10 && word_values[0] == 2147483647U && word_values[1] == 73 &&
        signed_word == -24 && byte == 230 && narrow_table[0] == -32 && narrow_table[1] == 17 &&
        truth == 1 && skipped == 0 && sizeof(planes) == 64 &&
        planes[0][1][0] == counted && !planes[0][0][1] && !planes[1][1][1] &&
        rates[0][1] == 0.0 && rates[1][1] == 4.5 && sizeof(tags) == 8 &&
        tags[0][2] == 'w' && tags[1][1] == 'i' && tags[1][3] == 0 &&
        halfwords[0] == 81 && halfwords[1] == 65000 && halfwords[2] == 81 && halfwords[3] == 0) {
        serial_printf("PASS feature24_widetypes\n");
        println("PASS feature24_widetypes");
    } else {
        serial_printf("FAIL feature24_widetypes\n");
        println("FAIL feature24_widetypes");
    }
}

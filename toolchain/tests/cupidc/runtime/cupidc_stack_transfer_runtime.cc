/**
 * @file cupidc_stack_transfer_runtime.cc
 * @brief Check scalar stack transfers at runtime.
 *
 * Unary and binary expressions exercise operand order alongside packed call
 * arguments.
 */

unsigned int binary_words(unsigned int left, unsigned int right) {
    return left ^ right;
}

unsigned int unary_word(unsigned int value) {
    return ~value;
}

unsigned int literal_tail(unsigned int value) {
    return value ^ 0x50000000u;
}

unsigned int through_pointer(const volatile unsigned int *value, unsigned int other) {
    return *value ^ other;
}

unsigned long long full_width(unsigned long long left, unsigned long long right) {
    return left ^ right;
}

unsigned int loop_words(unsigned int value, unsigned int count) {
    while (count != 0u) {
        value ^= count;
        count--;
    }
    return value;
}

unsigned int right_binary_result(unsigned int left, unsigned int right, unsigned int third) {
    return left ^ (right + third);
}

unsigned int unary_binary_result(unsigned int left, unsigned int right) {
    return ~(left ^ right);
}

unsigned int right_unary_result(unsigned int left, unsigned int right) {
    return left ^ ~right;
}

unsigned int unary_unary_result(unsigned int value) {
    return ~(-value);
}

void stored_sum(volatile unsigned int *output, unsigned int left, unsigned int right) {
    *output = left + right;
}

void narrow_store(volatile unsigned char *output, unsigned int value) {
    *output = (unsigned char)value;
}

struct ForwardingTable {
    unsigned int (*combine)(unsigned int, unsigned int);
    void (*store)(volatile unsigned int *, unsigned int);
    unsigned char (*narrow)(unsigned char);
    unsigned char padding[128];
    unsigned int (*far_combine)(unsigned int, unsigned int);
    unsigned int (*no_arguments)(void);
    const char *(*label)(void);
};

static struct ForwardingTable *forwarding_table;

static unsigned int subtract_words(unsigned int left, unsigned int right) {
    return left - right;
}

static void store_word(volatile unsigned int *output, unsigned int value) {
    *output = value;
}

static unsigned char narrow_word(unsigned char value) {
    return value;
}

static unsigned int provide_word(void) {
    return 0x98765432u;
}

static const char *provide_label(void) {
    return "ready";
}

unsigned int forward_words(unsigned int left, unsigned int right) {
    return forwarding_table->combine(left, right);
}

void forward_store(volatile unsigned int *output, unsigned int value) {
    forwarding_table->store(output, value);
}

unsigned int forward_far(unsigned int left, unsigned int right) {
    return forwarding_table->far_combine(left, right);
}

unsigned int forward_no_arguments(void) {
    return forwarding_table->no_arguments();
}

const char *forward_label(void) {
    return forwarding_table->label();
}

unsigned int forward_reordered(unsigned int left, unsigned int right) {
    return forwarding_table->combine(right, left);
}

unsigned int forward_volatile(volatile unsigned int left, unsigned int right) {
    return forwarding_table->combine(left, right);
}

unsigned char forward_narrow(unsigned char value) {
    return forwarding_table->narrow(value);
}

static int check_forwarding(void) {
    struct ForwardingTable table;
    volatile unsigned int stored = 0u;
    table.combine = binary_words;
    table.store = store_word;
    table.narrow = narrow_word;
    table.far_combine = subtract_words;
    table.no_arguments = provide_word;
    table.label = provide_label;
    forwarding_table = &table;
    forward_store(&stored, 0xfedcba98u);
    if (stored != 0xfedcba98u || forward_words(0xf0000000u, 0x01234567u) != 0xf1234567u ||
        forward_far(0x80000000u, 1u) != 0x7fffffffu ||
        forward_no_arguments() != 0x98765432u || forward_label()[0] != 'r' ||
        forward_narrow(0xffu) != 0xffu)
        return 4;
    table.combine = subtract_words;
    if (forward_words(17u, 9u) != 8u || forward_reordered(9u, 17u) != 8u ||
        forward_volatile(17u, 9u) != 8u)
        return 5;
    return 0;
}

static unsigned int pack_one_target(unsigned int value) {
    return value ^ 0x11223344u;
}

static unsigned int pack_three_target(unsigned int first, unsigned int second, unsigned int third) {
    return first - second - second + third;
}

unsigned int pack_one(unsigned int value) {
    return pack_one_target(value);
}

unsigned int pack_two(unsigned int first, unsigned int second) {
    return subtract_words(first, second);
}

unsigned int pack_three(unsigned int first, unsigned int second, unsigned int third) {
    return pack_three_target(first, second, third);
}

unsigned int pack_indirect(unsigned int (*callback)(unsigned int, unsigned int),
                           unsigned int first, unsigned int second) {
    return 11u + callback(first, second);
}

unsigned int pack_unpadded_one(unsigned int value) {
    return 3u + pack_one_target(value);
}

static int check_call_packing(void) {
    if (pack_one(0xfedcba98u) != 0xeffe89dcu || pack_two(9999u, 97u) != 9902u ||
        pack_three(994u, 23u, 79u) != 1027u ||
        pack_indirect(subtract_words, 67u, 13u) != 65u ||
        pack_unpadded_one(0x11223344u) != 3u)
        return 6;
    return 0;
}

int main(void) {
    static const unsigned int values[6] = {0u,          1u,          0xffffffffu,
                                           0x80000000u, 0x01234567u, 0xa5a5a5a5u};
    unsigned int left;
    unsigned int right;
    for (left = 0u; left < 6u; left++) {
        volatile unsigned int observed = values[left];
        unsigned int expected = observed;
        unsigned int count;
        for (right = 0u; right < 6u; right++) {
            unsigned int other = values[right];
            volatile unsigned int sum = 0u;
            volatile unsigned char narrow = 0u;
            stored_sum(&sum, observed, other);
            narrow_store(&narrow, observed);
            if (sum != observed + other || narrow != (unsigned char)observed)
                return 3;
            unsigned long long wide_left = ((unsigned long long)observed << 32u) | other;
            unsigned long long wide_right = ((unsigned long long)other << 32u) | observed;
            if (binary_words(observed, other) != (observed ^ other) ||
                unary_word(observed) != ~observed ||
                literal_tail(observed) != (observed ^ 0x50000000u) ||
                through_pointer(&observed, other) != (observed ^ other) ||
                full_width(wide_left, wide_right) != (wide_left ^ wide_right) ||
                right_binary_result(observed, other, 0x80000001u) !=
                    (observed ^ (other + 0x80000001u)) ||
                unary_binary_result(observed, other) != ~(observed ^ other) ||
                right_unary_result(observed, other) != (observed ^ ~other) ||
                unary_unary_result(observed) != ~(-observed))
                return 1;
        }
        for (count = 31u; count != 0u; count--)
            expected ^= count;
        if (loop_words(observed, 31u) != expected)
            return 2;
    }
    int forwarding = check_forwarding();
    if (forwarding != 0)
        return forwarding;
    return check_call_packing();
}

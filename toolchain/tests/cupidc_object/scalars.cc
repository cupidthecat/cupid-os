/**
 * @file scalars.cc
 * @brief Compare floating data and exact literal encodings.
 *
 * Match encoded constants to the expected bits in data and executable code.
 */

#include "contract.h"
#include "modes.h"
#include "machine.h"
#include "floating.h"
#include "symbolic.h"
#include "tests/cupidc_exact_floating_literal_fixture.h"

static int validate_static_floating_object_data(const ctool_elf32_object_t *object) {
    static const ctool_u8 expected_rodata[] = {
        0xf3u, 0x04u, 0xb5u, 0x3eu, 0xc2u, 0xc5u, 0xc7u, 0xbdu, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
        0x00u, 0x00u, 0x80u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x24u, 0xc0u, 0xcdu, 0xccu,
        0xccu, 0x3du, 0x00u, 0x00u, 0x00u, 0xa0u, 0x99u, 0x99u, 0xb9u, 0x3fu, 0x00u, 0x00u, 0x80u,
        0x4bu, 0x0du, 0x22u, 0xffu, 0xffu, 0x00u, 0x80u, 0xffu, 0xffu, 0xf3u, 0xddu, 0x00u, 0x00u,
        0x00u, 0x80u, 0x00u, 0x00u, 0xcdu, 0x4cu, 0xffu, 0xffu, 0x33u, 0xb3u, 0x00u, 0x00u, 0x00u,
        0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x0eu, 0x40u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
        0x12u, 0x40u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x10u, 0x40u, 0x00u, 0x00u, 0x00u,
        0x00u, 0x00u, 0x00u, 0x0cu, 0x40u, 0x00u, 0x00u, 0x80u, 0x4bu, 0x02u, 0x00u, 0x80u, 0x4bu,
        0x04u, 0x00u, 0x00u, 0x00u, 0xfdu, 0xffu, 0xffu, 0xffu, 0xabu, 0xaau, 0xaau, 0x3eu, 0xeeu,
        0xe3u, 0x6cu, 0x00u, 0xf7u, 0x71u, 0x36u, 0x00u, 0x00u, 0x00u, 0x80u, 0x7fu, 0x00u, 0x00u,
        0x80u, 0x7fu, 0x00u, 0x00u, 0xc0u, 0x7fu, 0x00u, 0x00u, 0x00u, 0x80u, 0x00u, 0x00u, 0x00u,
        0x00u, 0x00u, 0x00u, 0x00u, 0x80u, 0xfeu, 0xffu, 0xffu, 0xffu, 0x00u, 0x00u, 0x80u, 0x4bu,
        0x00u, 0x00u, 0xc0u, 0xffu, 0xffu, 0xffu, 0xdfu, 0xc1u, 0x01u, 0x00u, 0x00u, 0x00u, 0x01u,
        0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x01u, 0x00u, 0x00u, 0x00u, 0x01u, 0x00u,
        0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x01u, 0x00u, 0x00u, 0x00u, 0x01u, 0x00u, 0x00u,
        0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x10u, 0x40u, 0x00u, 0x00u, 0x01u, 0x01u,
        0x01u, 0x01u, 0x01u, 0x00u, 0x01u, 0x00u, 0x00u, 0x00u, 0x01u, 0x00u, 0x00u, 0x00u, 0x00u,
        0x00u, 0x00u, 0x00u, 0x01u, 0x00u, 0x00u, 0x00u, 0x01u, 0x00u, 0x00u, 0x00u, 0x01u, 0x00u,
        0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x01u, 0x00u, 0x00u, 0x00u, 0x09u, 0x00u, 0x00u,
        0x00u, 0x0bu, 0x00u, 0x00u, 0x00u, 0xfeu, 0xffu, 0xffu, 0xffu, 0x03u, 0x00u, 0x00u, 0x00u,
        0x03u, 0x00u, 0x00u, 0x00u, 0x03u, 0x00u, 0x00u, 0x00u, 0x01u, 0x00u, 0x00u, 0x00u, 0x01u,
        0x00u, 0x00u, 0x00u, 0x01u, 0x00u, 0x00u, 0x00u, 0xffu, 0xffu, 0xffu, 0xffu, 0x00u, 0x00u,
        0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x80u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
        0x80u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x40u, 0x43u, 0x00u, 0x00u, 0x80u, 0x4fu,
        0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x40u, 0x43u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
        0x00u, 0x40u, 0x43u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x40u, 0x43u, 0x00u, 0x00u,
        0x00u, 0x00u, 0x00u, 0x00u, 0x0cu, 0x40u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x0cu,
        0x40u, 0x01u, 0x00u, 0x00u, 0x00u};
    static const ctool_u8 expected_data[] = {0x00u, 0x00u, 0x00u, 0x80u};
    const ctool_elf32_section_t *rodata = obj_test_find_section(object, ".rodata");
    const ctool_elf32_section_t *data = obj_test_find_section(object, ".data");
    const ctool_elf32_section_t *bss = obj_test_find_section(object, ".bss");
    const ctool_elf32_symbol_t *table = obj_test_find_symbol(object, "static_float_table");
    const ctool_elf32_symbol_t *double_value = obj_test_find_symbol(object, "static_double");
    const ctool_elf32_symbol_t *narrowed = obj_test_find_symbol(object, "static_narrowed");
    const ctool_elf32_symbol_t *widened = obj_test_find_symbol(object, "static_widened");
    const ctool_elf32_symbol_t *tie = obj_test_find_symbol(object, "static_tie");
    const ctool_elf32_symbol_t *zero = obj_test_find_symbol(object, "static_float_zero");
    const ctool_elf32_symbol_t *negative_zero =
        obj_test_find_symbol(object, "static_float_negative_zero");
    const ctool_elf32_symbol_t *fixed_values = obj_test_find_symbol(object, "static_doom_fixed");
    const ctool_elf32_symbol_t *arithmetic_values =
        obj_test_find_symbol(object, "static_arithmetic");
    const ctool_elf32_symbol_t *rounding_values = obj_test_find_symbol(object, "static_rounding");
    const ctool_elf32_symbol_t *truncation_values =
        obj_test_find_symbol(object, "static_truncations");
    const ctool_elf32_symbol_t *edge_values = obj_test_find_symbol(object, "static_edges");
    const ctool_elf32_symbol_t *assignment_value =
        obj_test_find_symbol(object, "static_assignment_truncation");
    const ctool_elf32_symbol_t *integer_float_value =
        obj_test_find_symbol(object, "static_integer_to_float");
    const ctool_elf32_symbol_t *integer_double_value =
        obj_test_find_symbol(object, "static_integer_to_double");
    const ctool_elf32_symbol_t *relation_values = obj_test_find_symbol(object, "static_relations");
    const ctool_elf32_symbol_t *chosen_value = obj_test_find_symbol(object, "static_chosen");
    const ctool_elf32_symbol_t *truth_values = obj_test_find_symbol(object, "static_truth");
    const ctool_elf32_symbol_t *logic_values = obj_test_find_symbol(object, "static_logic");
    const ctool_elf32_symbol_t *unsigned_value =
        obj_test_find_symbol(object, "static_unsigned_max");
    const ctool_elf32_symbol_t *unsigned_wide_value =
        obj_test_find_symbol(object, "static_unsigned_wide");
    const ctool_elf32_symbol_t *signed_min_value =
        obj_test_find_symbol(object, "static_signed_min");
    const ctool_elf32_symbol_t *wide_double_value =
        obj_test_find_symbol(object, "static_wide_to_double");
    const ctool_elf32_symbol_t *unsigned_float_value =
        obj_test_find_symbol(object, "static_unsigned_to_float");
    const ctool_elf32_symbol_t *wide_expression_values =
        obj_test_find_symbol(object, "static_wide_expressions");
    const ctool_elf32_symbol_t *enum_expression_values =
        obj_test_find_symbol(object, "static_enum_expressions");
    const ctool_elf32_symbol_t *enum_relation_value =
        obj_test_find_symbol(object, "static_enum_relation");
    if (rodata == NULL || data == NULL || bss == NULL ||
        rodata->contents.size != (ctool_u32)sizeof(expected_rodata) ||
        data->contents.size != (ctool_u32)sizeof(expected_data) || bss->size != 4u ||
        bss->contents.size != 0u ||
        memcmp(rodata->contents.data, expected_rodata, sizeof(expected_rodata)) != 0 ||
        memcmp(data->contents.data, expected_data, sizeof(expected_data)) != 0 ||
        !obj_test_symbol_matches(table, 1u, CTOOL_ELF32_BIND_LOCAL, CTOOL_ELF32_SYMBOL_OBJECT,
                                 CTOOL_ELF32_SYMBOL_DEFINED, rodata->file_index, 0u, 16u) ||
        !obj_test_symbol_matches(double_value, 2u, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 rodata->file_index, 16u, 8u) ||
        !obj_test_symbol_matches(narrowed, 3u, CTOOL_ELF32_BIND_LOCAL, CTOOL_ELF32_SYMBOL_OBJECT,
                                 CTOOL_ELF32_SYMBOL_DEFINED, rodata->file_index, 24u, 4u) ||
        !obj_test_symbol_matches(widened, 4u, CTOOL_ELF32_BIND_LOCAL, CTOOL_ELF32_SYMBOL_OBJECT,
                                 CTOOL_ELF32_SYMBOL_DEFINED, rodata->file_index, 28u, 8u) ||
        !obj_test_symbol_matches(tie, 5u, CTOOL_ELF32_BIND_LOCAL, CTOOL_ELF32_SYMBOL_OBJECT,
                                 CTOOL_ELF32_SYMBOL_DEFINED, rodata->file_index, 36u, 4u) ||
        !obj_test_symbol_matches(zero, 6u, CTOOL_ELF32_BIND_LOCAL, CTOOL_ELF32_SYMBOL_OBJECT,
                                 CTOOL_ELF32_SYMBOL_DEFINED, bss->file_index, 0u, 4u) ||
        !obj_test_symbol_matches(negative_zero, 7u, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 data->file_index, 0u, 4u) ||
        !obj_test_symbol_matches(fixed_values, 8u, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 rodata->file_index, 40u, 24u) ||
        !obj_test_symbol_matches(arithmetic_values, 9u, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 rodata->file_index, 64u, 32u) ||
        !obj_test_symbol_matches(rounding_values, 10u, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 rodata->file_index, 96u, 8u) ||
        !obj_test_symbol_matches(truncation_values, 11u, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 rodata->file_index, 104u, 8u) ||
        !obj_test_symbol_matches(edge_values, 12u, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 rodata->file_index, 112u, 36u) ||
        !obj_test_symbol_matches(assignment_value, 13u, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 rodata->file_index, 148u, 4u) ||
        !obj_test_symbol_matches(integer_float_value, 14u, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 rodata->file_index, 152u, 4u) ||
        !obj_test_symbol_matches(integer_double_value, 15u, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 rodata->file_index, 156u, 8u) ||
        !obj_test_symbol_matches(relation_values, 16u, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 rodata->file_index, 164u, 32u) ||
        !obj_test_symbol_matches(chosen_value, 17u, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 rodata->file_index, 196u, 8u) ||
        !obj_test_symbol_matches(truth_values, 18u, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 rodata->file_index, 204u, 8u) ||
        !obj_test_symbol_matches(logic_values, 19u, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 rodata->file_index, 212u, 68u) ||
        !obj_test_symbol_matches(unsigned_value, 20u, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 rodata->file_index, 280u, 4u) ||
        !obj_test_symbol_matches(unsigned_wide_value, 21u, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 rodata->file_index, 284u, 8u) ||
        !obj_test_symbol_matches(signed_min_value, 22u, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 rodata->file_index, 292u, 8u) ||
        !obj_test_symbol_matches(wide_double_value, 23u, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 rodata->file_index, 300u, 8u) ||
        !obj_test_symbol_matches(unsigned_float_value, 24u, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 rodata->file_index, 308u, 4u) ||
        !obj_test_symbol_matches(wide_expression_values, 25u, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 rodata->file_index, 312u, 24u) ||
        !obj_test_symbol_matches(enum_expression_values, 26u, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 rodata->file_index, 336u, 16u) ||
        !obj_test_symbol_matches(enum_relation_value, 27u, CTOOL_ELF32_BIND_LOCAL,
                                 CTOOL_ELF32_SYMBOL_OBJECT, CTOOL_ELF32_SYMBOL_DEFINED,
                                 rodata->file_index, 352u, 4u)) {
        (void)fprintf(stderr, "static floating object data differs\n");
        return 0;
    }
    return 1;
}

static int validate_block_static_floating_object(const ctool_c_translation_unit_t *unit,
                                                 const ctool_elf32_object_t *object) {
    static const ctool_u8 expected_rodata[] = {0xc2u, 0xc5u, 0xc7u, 0xbdu, 0xf3u, 0x04u,
                                               0xb5u, 0x3eu, 0x00u, 0x00u, 0x00u, 0x80u};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *rodata = obj_test_find_section(object, ".rodata");
    const ctool_elf32_symbol_t *scalar_symbol;
    const ctool_elf32_symbol_t *table_symbol;
    const ctool_elf32_symbol_t *scalar_reader = obj_test_find_symbol(object, "read_local_scalar");
    const ctool_elf32_symbol_t *table_reader = obj_test_find_symbol(object, "read_local_table");
    ctool_u32 scalar_binding = CTOOL_C_AST_NONE;
    ctool_u32 table_binding = CTOOL_C_AST_NONE;
    ctool_u32 scalar_relocations = 0u;
    ctool_u32 table_relocations = 0u;
    char scalar_name[48];
    char table_name[48];
    int scalar_name_size;
    int table_name_size;
    ctool_u32 index;
    if (unit == NULL || object == NULL) {
        return 0;
    }
    for (index = 0u; index < unit->block_binding_count; index++) {
        const ctool_c_block_binding_t *binding = &unit->block_bindings[index];
        if (obj_test_string_equal(binding->name, "local_scalar") != 0) {
            scalar_binding = index;
        } else if (obj_test_string_equal(binding->name, "local_table") != 0) {
            table_binding = index;
        }
    }
    scalar_name_size = snprintf(scalar_name, sizeof(scalar_name), ".LBS%u.local_scalar",
                                (unsigned int)scalar_binding);
    table_name_size =
        snprintf(table_name, sizeof(table_name), ".LBS%u.local_table", (unsigned int)table_binding);
    if (scalar_binding == CTOOL_C_AST_NONE || table_binding == CTOOL_C_AST_NONE ||
        scalar_name_size < 0 || (size_t)scalar_name_size >= sizeof(scalar_name) ||
        table_name_size < 0 || (size_t)table_name_size >= sizeof(table_name) ||
        unit->block_bindings[scalar_binding].kind != CTOOL_C_BINDING_OBJECT ||
        unit->block_bindings[scalar_binding].storage != CTOOL_C_STORAGE_STATIC ||
        unit->block_bindings[table_binding].kind != CTOOL_C_BINDING_OBJECT ||
        unit->block_bindings[table_binding].storage != CTOOL_C_STORAGE_STATIC) {
        return 0;
    }
    scalar_symbol = obj_test_find_symbol(object, scalar_name);
    table_symbol = obj_test_find_symbol(object, table_name);
    if (text == NULL || rodata == NULL ||
        rodata->contents.size != (ctool_u32)sizeof(expected_rodata) ||
        memcmp(rodata->contents.data, expected_rodata, sizeof(expected_rodata)) != 0 ||
        scalar_symbol == NULL || scalar_symbol->binding != CTOOL_ELF32_BIND_LOCAL ||
        scalar_symbol->type != CTOOL_ELF32_SYMBOL_OBJECT ||
        scalar_symbol->visibility != CTOOL_ELF32_VIS_DEFAULT ||
        scalar_symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        scalar_symbol->section_file_index != rodata->file_index || scalar_symbol->value != 0u ||
        scalar_symbol->size != 4u || table_symbol == NULL ||
        table_symbol->binding != CTOOL_ELF32_BIND_LOCAL ||
        table_symbol->type != CTOOL_ELF32_SYMBOL_OBJECT ||
        table_symbol->visibility != CTOOL_ELF32_VIS_DEFAULT ||
        table_symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        table_symbol->section_file_index != rodata->file_index || table_symbol->value != 4u ||
        table_symbol->size != 8u || scalar_reader == NULL ||
        scalar_reader->type != CTOOL_ELF32_SYMBOL_FUNCTION ||
        scalar_reader->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        scalar_reader->section_file_index != text->file_index || table_reader == NULL ||
        table_reader->type != CTOOL_ELF32_SYMBOL_FUNCTION ||
        table_reader->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        table_reader->section_file_index != text->file_index || text->relocation_count != 2u ||
        object->relocation_count != 2u) {
        (void)fprintf(stderr, "block static floating ELF inventory differs\n");
        return 0;
    }
    for (index = 0u; index < object->relocation_count; index++) {
        const ctool_elf32_relocation_t *relocation = &object->relocations[index];
        if (relocation->target_section_file_index != text->file_index ||
            relocation->type != CTOOL_ELF32_R_386_32 || relocation->addend_known != CTOOL_TRUE ||
            relocation->addend != 0) {
            return 0;
        }
        if (relocation->symbol_file_index == scalar_symbol->file_index) {
            scalar_relocations++;
        } else if (relocation->symbol_file_index == table_symbol->file_index) {
            table_relocations++;
        } else {
            return 0;
        }
    }
    if (scalar_relocations != 1u || table_relocations != 1u) {
        (void)fprintf(stderr, "block static floating references differ: scalar=%u table=%u\n",
                      (unsigned int)scalar_relocations, (unsigned int)table_relocations);
        return 0;
    }
    return 1;
}

static int validate_floating_scalar_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_symbol_t *wide_low_symbol =
        obj_test_find_symbol(object, "truncate_double_to_unsigned_wide_low");
    const ctool_elf32_symbol_t *wide_high_symbol =
        obj_test_find_symbol(object, "truncate_double_to_unsigned_wide_high");
    const ctool_u32 signed_negative[] = {0xffffffffu};
    const ctool_u32 signed_char_minimum[] = {0xffffff80u};
    const ctool_u32 signed_short_near_minimum[] = {0xffff8001u};
    const ctool_u32 unsigned_low[] = {0x7fffffffu};
    const ctool_u32 unsigned_boundary[] = {0x80000000u};
    const ctool_u32 unsigned_high[] = {0xffffffffu};
    const ctool_u32 unsigned_char_float[] = {0x437fc000u};
    const ctool_u32 unsigned_short_double[] = {0x00000000u, 0x40effff8u};
    const ctool_u32 positive_float[] = {0x422b0000u};
    const ctool_u32 negative_float[] = {0xc22b0000u};
    const ctool_u32 positive_double[] = {0x00000000u, 0x40456000u};
    const ctool_u32 negative_double[] = {0x00000000u, 0xc0456000u};
    const ctool_u32 wide_zero[] = {0x00000000u, 0x00000000u};
    const ctool_u32 wide_fraction[] = {0x00000000u, 0x40456000u};
    const ctool_u32 wide_negative_fraction[] = {0x00000000u, 0xbfe80000u};
    const ctool_u32 wide_low_boundary[] = {0xfff80000u, 0x41efffffu};
    const ctool_u32 wide_high_boundary[] = {0x00080000u, 0x41f00000u};
    const ctool_u32 wide_exact_limit[] = {0xffffffffu, 0x433fffffu};
    const ctool_u32 wide_signed_boundary[] = {0x00000000u, 0x43e00000u};
    const ctool_u32 wide_active_limit[] = {0x1438a100u, 0x43ef399bu};
    const ctool_u32 wide_maximum_defined[] = {0xffffffffu, 0x43efffffu};
    const ctool_u32 lexer_digit[] = {7u};
    static const char *const float_to_unsigned_functions[] = {"assign_float_to_u32",
                                                              "cast_float_to_u32"};

    static const struct {
        ctool_u32 bits;
        ctool_u32 expected;
        const char *name;
    } float_to_unsigned_cases[] = {
        {0xbf400000u, 0u, "negative float fraction to uint32"},
        {0x00000000u, 0u, "float zero to uint32"},
        {0x4f000000u, 0x80000000u, "float 2^31 to uint32"},
        {0x4f7fffffu, 0xffffff00u, "largest float below 2^32 to uint32"}};

    static const char *const double_to_unsigned_functions[] = {"assign_double_to_u32",
                                                               "cast_double_to_u32"};

    static const struct {
        ctool_u32 words[2];
        ctool_u32 expected;
        const char *name;
    } double_to_unsigned_cases[] = {
        {{0x00000000u, 0xbfe80000u}, 0u, "negative double fraction to uint32"},
        {{0x00000000u, 0x00000000u}, 0u, "double zero to uint32"},
        {{0x00000000u, 0x41e00000u}, 0x80000000u, "double 2^31 to uint32"},
        {{0xffffffffu, 0x41efffffu}, 0xffffffffu, "double immediately below 2^32 to uint32"}};

    ctool_u32 mnemonic_counts[CTOOL_X86_MN_COUNT];
    ctool_u32 cursor = 0u;
    ctool_u32 function_index;
    ctool_u32 case_index;
    if (job == NULL || object == NULL || text == NULL || text->contents.data == NULL ||
        text->contents.size == 0u || !validate_static_floating_object_data(object)) {
        return 0;
    }
    if (!wide_function_symbol_is_valid(object, text, wide_low_symbol) ||
        !wide_function_symbol_is_valid(object, text, wide_high_symbol) ||
        wide_low_symbol->size != 235u ||
        structure_text_fingerprint(ctool_bytes(text->contents.data + wide_low_symbol->value,
                                               wide_low_symbol->size)) != 0xd4d771c6u ||
        wide_high_symbol->size != 297u ||
        structure_text_fingerprint(ctool_bytes(text->contents.data + wide_high_symbol->value,
                                               wide_high_symbol->size)) != 0x70a5a944u) {
        (void)fprintf(stderr, "double to uint64 i386 shape differs\n");
        return 0;
    }
    (void)memset(mnemonic_counts, 0, sizeof(mnemonic_counts));
    while (cursor < text->contents.size) {
        ctool_x86_decoded_t decoded;
        ctool_bytes_t remaining =
            ctool_bytes(text->contents.data + cursor, text->contents.size - cursor);
        ctool_status_t status;
        (void)memset(&decoded, 0xa5, sizeof(decoded));
        status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
        if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
            decoded.consumed == 0u || decoded.instruction.mnemonic <= CTOOL_X86_MN_INVALID ||
            decoded.instruction.mnemonic >= CTOOL_X86_MN_COUNT) {
            return 0;
        }
        mnemonic_counts[decoded.instruction.mnemonic]++;
        cursor += decoded.consumed;
    }
    if (mnemonic_counts[CTOOL_X86_MN_CVTSI2SS] == 0u ||
        mnemonic_counts[CTOOL_X86_MN_CVTSI2SD] == 0u ||
        mnemonic_counts[CTOOL_X86_MN_CVTTSS2SI] == 0u ||
        mnemonic_counts[CTOOL_X86_MN_CVTTSD2SI] == 0u ||
        mnemonic_counts[CTOOL_X86_MN_CVTSS2SD] == 0u || mnemonic_counts[CTOOL_X86_MN_ADDSD] == 0u ||
        mnemonic_counts[CTOOL_X86_MN_CVTSD2SS] == 0u || mnemonic_counts[CTOOL_X86_MN_DIVSD] == 0u ||
        mnemonic_counts[CTOOL_X86_MN_MULSD] == 0u || mnemonic_counts[CTOOL_X86_MN_SUBSD] == 0u ||
        mnemonic_counts[CTOOL_X86_MN_UCOMISD] == 0u) {
        (void)fprintf(stderr,
                      "floating scalar SSE inventory differs: ss=%u sd=%u "
                      "ttss=%u ttsd=%u addsd=%u sd2ss=%u\n",
                      (unsigned int)mnemonic_counts[CTOOL_X86_MN_CVTSI2SS],
                      (unsigned int)mnemonic_counts[CTOOL_X86_MN_CVTSI2SD],
                      (unsigned int)mnemonic_counts[CTOOL_X86_MN_CVTTSS2SI],
                      (unsigned int)mnemonic_counts[CTOOL_X86_MN_CVTTSD2SI],
                      (unsigned int)mnemonic_counts[CTOOL_X86_MN_ADDSD],
                      (unsigned int)mnemonic_counts[CTOOL_X86_MN_CVTSD2SS]);
        return 0;
    }
    for (function_index = 0u; function_index < (ctool_u32)(sizeof(float_to_unsigned_functions) /
                                                           sizeof(float_to_unsigned_functions[0]));
         function_index++) {
        for (case_index = 0u; case_index < (ctool_u32)(sizeof(float_to_unsigned_cases) /
                                                       sizeof(float_to_unsigned_cases[0]));
             case_index++) {
            const ctool_u32 arguments[] = {float_to_unsigned_cases[case_index].bits};
            if (!expect_wide_oracle_low_result(
                    job, object, text, float_to_unsigned_functions[function_index], arguments,
                    (ctool_u32)(sizeof(arguments) / sizeof(arguments[0])),
                    float_to_unsigned_cases[case_index].expected,
                    float_to_unsigned_cases[case_index].name)) {
                return 0;
            }
        }
    }
    for (function_index = 0u; function_index < (ctool_u32)(sizeof(double_to_unsigned_functions) /
                                                           sizeof(double_to_unsigned_functions[0]));
         function_index++) {
        for (case_index = 0u; case_index < (ctool_u32)(sizeof(double_to_unsigned_cases) /
                                                       sizeof(double_to_unsigned_cases[0]));
             case_index++) {
            if (!expect_wide_oracle_low_result(
                    job, object, text, double_to_unsigned_functions[function_index],
                    double_to_unsigned_cases[case_index].words,
                    (ctool_u32)(sizeof(double_to_unsigned_cases[case_index].words) /
                                sizeof(double_to_unsigned_cases[case_index].words[0])),
                    double_to_unsigned_cases[case_index].expected,
                    double_to_unsigned_cases[case_index].name)) {
                return 0;
            }
        }
    }
    return expect_wide_oracle_low_result(job, object, text, "literal_zero_low", NULL, 0u, 0u,
                                         "literal 0.0") &&
           expect_wide_oracle_low_result(job, object, text, "literal_tenth_low", NULL, 0u,
                                         0x9999999au, "literal 0.1 low") &&
           expect_wide_oracle_low_result(job, object, text, "literal_tenth_high", NULL, 0u,
                                         0x3fb99999u, "literal 0.1 high") &&
           expect_wide_oracle_low_result(job, object, text, "literal_one_high", NULL, 0u,
                                         0x3ff00000u, "literal 1.0") &&
           expect_wide_oracle_low_result(job, object, text, "literal_ten_high", NULL, 0u,
                                         0x40240000u, "literal 10.0") &&
           expect_wide_oracle_low_result(job, object, text, "signed_double_high", signed_negative,
                                         1u, 0xbff00000u, "signed integer to double") &&
           expect_wide_oracle_low_result(job, object, text, "signed_char_float_bits",
                                         signed_char_minimum, 1u, 0xc3000000u,
                                         "signed char to float") &&
           expect_wide_oracle_low_result(job, object, text, "signed_short_double_high",
                                         signed_short_near_minimum, 1u, 0xc0dfffc0u,
                                         "signed short to double") &&
           expect_wide_oracle_low_result(job, object, text, "unsigned_double_low", unsigned_low, 1u,
                                         0xffc00000u, "uint32 0x7fffffff double low") &&
           expect_wide_oracle_low_result(job, object, text, "unsigned_double_high", unsigned_low,
                                         1u, 0x41dfffffu, "uint32 0x7fffffff double high") &&
           expect_wide_oracle_low_result(job, object, text, "unsigned_double_low",
                                         unsigned_boundary, 1u, 0x00000000u,
                                         "uint32 0x80000000 double low") &&
           expect_wide_oracle_low_result(job, object, text, "unsigned_double_high",
                                         unsigned_boundary, 1u, 0x41e00000u,
                                         "uint32 0x80000000 double high") &&
           expect_wide_oracle_low_result(job, object, text, "unsigned_double_low", unsigned_high,
                                         1u, 0xffe00000u, "uint32 0xffffffff double low") &&
           expect_wide_oracle_low_result(job, object, text, "unsigned_double_high", unsigned_high,
                                         1u, 0x41efffffu, "uint32 0xffffffff double high") &&
           expect_wide_oracle_low_result(job, object, text, "unsigned_float_bits", unsigned_low, 1u,
                                         0x4f000000u, "uint32 0x7fffffff float") &&
           expect_wide_oracle_low_result(job, object, text, "unsigned_float_bits",
                                         unsigned_boundary, 1u, 0x4f000000u,
                                         "uint32 0x80000000 float") &&
           expect_wide_oracle_low_result(job, object, text, "unsigned_float_bits", unsigned_high,
                                         1u, 0x4f800000u, "uint32 0xffffffff float") &&
           expect_wide_oracle_low_result(job, object, text, "truncate_float", positive_float, 1u,
                                         42u, "positive float truncation") &&
           expect_wide_oracle_low_result(job, object, text, "truncate_float", negative_float, 1u,
                                         0xffffffd6u, "negative float truncation") &&
           expect_wide_oracle_low_result(job, object, text, "truncate_double", positive_double, 2u,
                                         42u, "positive double truncation") &&
           expect_wide_oracle_low_result(job, object, text, "truncate_double", negative_double, 2u,
                                         0xffffffd6u, "negative double truncation") &&
           expect_wide_oracle_low_result(job, object, text, "truncate_unsigned_char",
                                         unsigned_char_float, 1u, 255u, "float to unsigned char") &&
           expect_wide_oracle_low_result(job, object, text, "truncate_unsigned_short",
                                         unsigned_short_double, 2u, 65535u,
                                         "double to unsigned short") &&
           expect_wide_oracle_low_result(job, object, text, "truncate_double_to_unsigned_wide_low",
                                         wide_zero, 2u, 0u, "double zero to uint64 low") &&
           expect_wide_oracle_low_result(job, object, text, "truncate_double_to_unsigned_wide_high",
                                         wide_zero, 2u, 0u, "double zero to uint64 high") &&
           expect_wide_oracle_low_result(job, object, text, "truncate_double_to_unsigned_wide_low",
                                         wide_fraction, 2u, 42u, "double fraction to uint64 low") &&
           expect_wide_oracle_low_result(job, object, text, "truncate_double_to_unsigned_wide_high",
                                         wide_fraction, 2u, 0u, "double fraction to uint64 high") &&
           expect_wide_oracle_low_result(job, object, text, "truncate_double_to_unsigned_wide_low",
                                         wide_negative_fraction, 2u, 0u,
                                         "negative double fraction to uint64 low") &&
           expect_wide_oracle_low_result(job, object, text, "truncate_double_to_unsigned_wide_high",
                                         wide_negative_fraction, 2u, 0u,
                                         "negative double fraction to uint64 high") &&
           expect_wide_oracle_low_result(job, object, text, "truncate_double_to_unsigned_wide_low",
                                         wide_low_boundary, 2u, 0xffffffffu,
                                         "double below 2^32 to uint64 low") &&
           expect_wide_oracle_low_result(job, object, text, "truncate_double_to_unsigned_wide_high",
                                         wide_low_boundary, 2u, 0u,
                                         "double below 2^32 to uint64 high") &&
           expect_wide_oracle_low_result(job, object, text, "truncate_double_to_unsigned_wide_low",
                                         wide_high_boundary, 2u, 0u,
                                         "double above 2^32 to uint64 low") &&
           expect_wide_oracle_low_result(job, object, text, "truncate_double_to_unsigned_wide_high",
                                         wide_high_boundary, 2u, 1u,
                                         "double above 2^32 to uint64 high") &&
           expect_wide_oracle_low_result(job, object, text, "truncate_double_to_unsigned_wide_low",
                                         wide_exact_limit, 2u, 0xffffffffu,
                                         "double 2^53 minus one to uint64 low") &&
           expect_wide_oracle_low_result(job, object, text, "truncate_double_to_unsigned_wide_high",
                                         wide_exact_limit, 2u, 0x001fffffu,
                                         "double 2^53 minus one to uint64 high") &&
           expect_wide_oracle_low_result(job, object, text, "truncate_double_to_unsigned_wide_low",
                                         wide_signed_boundary, 2u, 0u,
                                         "double 2^63 to uint64 low") &&
           expect_wide_oracle_low_result(job, object, text, "truncate_double_to_unsigned_wide_high",
                                         wide_signed_boundary, 2u, 0x80000000u,
                                         "double 2^63 to uint64 high") &&
           expect_wide_oracle_low_result(job, object, text, "truncate_double_to_unsigned_wide_low",
                                         wide_active_limit, 2u, 0xc5080000u,
                                         "active double limit to uint64 low") &&
           expect_wide_oracle_low_result(job, object, text, "truncate_double_to_unsigned_wide_high",
                                         wide_active_limit, 2u, 0xf9ccd8a1u,
                                         "active double limit to uint64 high") &&
           expect_wide_oracle_low_result(job, object, text, "truncate_double_to_unsigned_wide_low",
                                         wide_maximum_defined, 2u, 0xfffff800u,
                                         "largest defined double to uint64 low") &&
           expect_wide_oracle_low_result(job, object, text, "truncate_double_to_unsigned_wide_high",
                                         wide_maximum_defined, 2u, 0xffffffffu,
                                         "largest defined double to uint64 high") &&
           expect_wide_oracle_low_result(job, object, text, "lexer_number_low", lexer_digit, 1u,
                                         0x66666666u, "production lexer scalar shape");
}

static int little_u64_payload_matches(const ctool_elf32_section_t *section, ctool_u32 offset,
                                      ctool_u64 expected) {
    ctool_u32 index;
    if (section == NULL || offset > section->contents.size ||
        8u > section->contents.size - offset) {
        return 0;
    }
    for (index = 0u; index < 8u; index++) {
        if (section->contents.data[offset + index] != (ctool_u8)(expected >> (index * 8u))) {
            return 0;
        }
    }
    return 1;
}

static int exact_runtime_literal_object_matches(ctool_job_t *job,
                                                const ctool_elf32_object_t *object,
                                                const ctool_elf32_section_t *text, const char *name,
                                                const ctool_u32 *constant_words,
                                                ctool_u32 constant_word_count,
                                                ctool_u16 load_width) {
    const ctool_elf32_symbol_t *function = obj_test_find_symbol(object, name);
    ctool_u32 cursor = 0u;
    ctool_u32 constant_index = 0u;
    ctool_u32 load_count = 0u;
    ctool_u32 return_count = 0u;
    if (job == NULL || constant_words == NULL ||
        !wide_function_symbol_is_valid(object, text, function)) {
        return 0;
    }
    while (cursor < function->size) {
        ctool_x86_decoded_t decoded;
        const ctool_x86_instruction_t *instruction;
        ctool_bytes_t remaining =
            ctool_bytes(text->contents.data + function->value + cursor, function->size - cursor);
        ctool_status_t status;
        (void)memset(&decoded, 0xa5, sizeof(decoded));
        status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
        if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
            decoded.consumed == 0u) {
            (void)fprintf(stderr, "%s: decode failed at %u\n", name, (unsigned int)cursor);
            return 0;
        }
        instruction = &decoded.instruction;
        if (((instruction->mnemonic == CTOOL_X86_MN_MOV && instruction->operand_count == 2u &&
              instruction->operands[1].kind == CTOOL_X86_OPERAND_IMMEDIATE &&
              instruction->operands[1].as.value.kind == CTOOL_X86_VALUE_CONSTANT) ||
             (instruction->mnemonic == CTOOL_X86_MN_PUSH && instruction->operand_count == 1u &&
              instruction->operands[0].kind == CTOOL_X86_OPERAND_IMMEDIATE &&
              instruction->operands[0].as.value.kind == CTOOL_X86_VALUE_CONSTANT))) {
            const ctool_x86_value_t *constant = instruction->mnemonic == CTOOL_X86_MN_MOV
                                                    ? &instruction->operands[1].as.value
                                                    : &instruction->operands[0].as.value;
            if (constant_index >= constant_word_count ||
                constant->bits != constant_words[constant_index]) {
                (void)fprintf(stderr, "%s: constant word %u differs: got %08x\n", name,
                              (unsigned int)constant_index, (unsigned int)constant->bits);
                return 0;
            }
            constant_index++;
        } else if (instruction->mnemonic == CTOOL_X86_MN_FLD) {
            if (instruction->operand_count != 1u ||
                instruction->operands[0].kind != CTOOL_X86_OPERAND_MEMORY ||
                instruction->operands[0].width_bits != load_width) {
                (void)fprintf(stderr, "%s: floating load width differs\n", name);
                return 0;
            }
            load_count++;
        } else if (instruction->mnemonic == CTOOL_X86_MN_RET) {
            return_count++;
        } else if (instruction->mnemonic == CTOOL_X86_MN_CALL) {
            (void)fprintf(stderr, "%s: unexpected helper call\n", name);
            return 0;
        }
        cursor += decoded.consumed;
    }
    if (cursor != function->size || constant_index != constant_word_count || load_count != 1u ||
        return_count != 1u) {
        (void)fprintf(stderr,
                      "%s: runtime literal inventory differs: words=%u loads=%u "
                      "returns=%u\n",
                      name, (unsigned int)constant_index, (unsigned int)load_count,
                      (unsigned int)return_count);
        return 0;
    }
    return 1;
}

static int validate_exact_floating_literal_object(ctool_job_t *job,
                                                  const ctool_elf32_object_t *object) {
    static const ctool_u32 float_words[] = {0x3f800002u};
    static const ctool_u32 double_words[] = {0x00000001u, 0x00000000u};
    static const ctool_u32 long_double_words[] = {0x00000001u, 0x00000000u, 0x00000000u};
    const ctool_elf32_section_t *rodata = obj_test_find_section(object, ".rodata");
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_symbol_t *float_values = obj_test_find_symbol(object, "exact_decimal_float");
    const ctool_elf32_symbol_t *double_values =
        obj_test_find_symbol(object, "exact_decimal_double");
    const ctool_elf32_symbol_t *long_double_value =
        obj_test_find_symbol(object, "exact_decimal_long_double");
    const ctool_elf32_symbol_t *hex_float_values = obj_test_find_symbol(object, "exact_hex_float");
    const ctool_elf32_symbol_t *hex_double_values =
        obj_test_find_symbol(object, "exact_hex_double");
    const ctool_elf32_symbol_t *hex_long_double_values =
        obj_test_find_symbol(object, "exact_hex_long_double");
    ctool_u32 index;
    if (rodata == NULL || text == NULL || float_values == NULL || double_values == NULL ||
        long_double_value == NULL || hex_float_values == NULL || hex_double_values == NULL ||
        hex_long_double_values == NULL || float_values->binding != CTOOL_ELF32_BIND_LOCAL ||
        float_values->type != CTOOL_ELF32_SYMBOL_OBJECT ||
        float_values->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        float_values->section_file_index != rodata->file_index || float_values->size != 36u ||
        double_values->binding != CTOOL_ELF32_BIND_LOCAL ||
        double_values->type != CTOOL_ELF32_SYMBOL_OBJECT ||
        double_values->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        double_values->section_file_index != rodata->file_index || double_values->size != 80u ||
        long_double_value->binding != CTOOL_ELF32_BIND_LOCAL ||
        long_double_value->type != CTOOL_ELF32_SYMBOL_OBJECT ||
        !long_double_symbol_payload_matches(rodata, long_double_value, 0x8000000000000000ull,
                                            0x3fffu) ||
        hex_float_values->binding != CTOOL_ELF32_BIND_LOCAL ||
        hex_float_values->type != CTOOL_ELF32_SYMBOL_OBJECT ||
        hex_float_values->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        hex_float_values->section_file_index != rodata->file_index ||
        hex_float_values->size != 48u || hex_double_values->binding != CTOOL_ELF32_BIND_LOCAL ||
        hex_double_values->type != CTOOL_ELF32_SYMBOL_OBJECT ||
        hex_double_values->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        hex_double_values->section_file_index != rodata->file_index ||
        hex_double_values->size != 96u ||
        hex_long_double_values->binding != CTOOL_ELF32_BIND_LOCAL ||
        hex_long_double_values->type != CTOOL_ELF32_SYMBOL_OBJECT ||
        hex_long_double_values->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        hex_long_double_values->section_file_index != rodata->file_index ||
        hex_long_double_values->size != 144u ||
        !exact_runtime_literal_object_matches(
            job, object, text, "exact_hex_runtime_float", float_words,
            (ctool_u32)(sizeof(float_words) / sizeof(float_words[0])), 32u) ||
        !exact_runtime_literal_object_matches(
            job, object, text, "exact_hex_runtime_double", double_words,
            (ctool_u32)(sizeof(double_words) / sizeof(double_words[0])), 64u) ||
        !exact_runtime_literal_object_matches(
            job, object, text, "exact_hex_runtime_long_double", long_double_words,
            (ctool_u32)(sizeof(long_double_words) / sizeof(long_double_words[0])), 80u)) {
        return 0;
    }
    for (index = 0u; index < (ctool_u32)(sizeof(cupidc_exact_decimal_float_bits) /
                                         sizeof(cupidc_exact_decimal_float_bits[0]));
         index++) {
        if (!little_u32_payload_matches(rodata, float_values->value + index * 4u,
                                        (ctool_u32)cupidc_exact_decimal_float_bits[index])) {
            return 0;
        }
    }
    for (index = 0u; index < (ctool_u32)(sizeof(cupidc_exact_decimal_double_bits) /
                                         sizeof(cupidc_exact_decimal_double_bits[0]));
         index++) {
        if (!little_u64_payload_matches(rodata, double_values->value + index * 8u,
                                        cupidc_exact_decimal_double_bits[index])) {
            return 0;
        }
    }
    for (index = 0u; index < (ctool_u32)(sizeof(cupidc_exact_hex_float_bits) /
                                         sizeof(cupidc_exact_hex_float_bits[0]));
         index++) {
        if (!little_u32_payload_matches(rodata, hex_float_values->value + index * 4u,
                                        (ctool_u32)cupidc_exact_hex_float_bits[index])) {
            return 0;
        }
    }
    for (index = 0u; index < (ctool_u32)(sizeof(cupidc_exact_hex_double_bits) /
                                         sizeof(cupidc_exact_hex_double_bits[0]));
         index++) {
        if (!little_u64_payload_matches(rodata, hex_double_values->value + index * 8u,
                                        cupidc_exact_hex_double_bits[index])) {
            return 0;
        }
    }
    for (index = 0u; index < (ctool_u32)(sizeof(cupidc_exact_hex_long_double_bits) /
                                         sizeof(cupidc_exact_hex_long_double_bits[0]));
         index++) {
        if (!long_double_payload_matches(rodata, hex_long_double_values->value + index * 12u,
                                         cupidc_exact_hex_long_double_bits[index].significand,
                                         cupidc_exact_hex_long_double_bits[index].high_bits)) {
            return 0;
        }
    }
    return 1;
}

int run_floating_scalar_object(const char *host_root) {
    static const char source_prefix[] =
        "typedef unsigned int u32;\n"
        "typedef unsigned long long u64;\n"
        "typedef long double unsupported_long_double;\n"
        "typedef union { float value; u32 bits; } float_box;\n"
        "typedef union { double value; struct { u32 low; u32 high; } words; } double_box;\n"
        "static const float static_float_table[2][2] = "
        "{{(0.35355339f), -0.09754516f}, {+0.0f, -0.0f}};\n"
        "static const double static_double = -10.0;\n"
        "static const float static_narrowed = 0.1;\n"
        "static const double static_widened = 0.1f;\n"
        "static const float static_tie = 16777217.0;\n"
        "static float static_float_zero = 0.0f;\n"
        "static float static_float_negative_zero = -0.0f;\n"
        "typedef int fixed_t;\n"
        "typedef double static_double_t;\n"
        "#define R 65536\n"
        "static const fixed_t static_doom_fixed[6] = {\n"
        "  (fixed_t)(-.867 * R), (fixed_t)(-.5 * R),\n"
        "  (fixed_t)(.867 * R), (fixed_t)(.5 * R),\n"
        "  (fixed_t)(-.7 * R), (fixed_t)(.7 * R)};\n"
        "static const double static_arithmetic[4] = {\n"
        "  1.5 + 2.25, 7.0 - 2.5, .5 * 8.0, 7.0 / 2.0};\n"
        "static const float static_rounding[2] = {\n"
        "  16777216.0f + 1.0f, 16777216.0f + 3.0f};\n"
        "static const int static_truncations[2] = {\n"
        "  (int)(3.75 + .5), (int)-3.75};\n"
        "static const float static_edges[9] = {\n"
        "  1.0f / 3.0f,\n"
        "  1e-19f * 1e-19f,\n"
        "  (1e-19f * 1e-19f) * .5f,\n"
        "  (1e19f * 1e19f) * 4.0f,\n"
        "  1.0f / 0.0f,\n"
        "  0.0f / 0.0f,\n"
        "  -0.0f * 2.0f,\n"
        "  1.0f + -1.0f,\n"
        "  -0.0f + -0.0f};\n"
        "static const int static_assignment_truncation = -2.75;\n"
        "static const float static_integer_to_float = 16777217;\n"
        "static const double static_integer_to_double = -2147483647;\n"
        "static const int static_relations[8] = {\n"
        "  1.0 < 2.0,\n"
        "  2.0 <= 2.0,\n"
        "  3.0 > 4.0,\n"
        "  3.0 >= 3.0,\n"
        "  -0.0 == 0.0,\n"
        "  (0.0f / 0.0f) == (0.0f / 0.0f),\n"
        "  (0.0f / 0.0f) != (0.0f / 0.0f),\n"
        "  -2.0 < -1.0};\n"
        "static const double static_chosen =\n"
        "  (1.0 < 2.0) ? 3.0 + 1.0 : 9.0;\n"
        "static const _Bool static_truth[8] = {\n"
        "  0.0, -0.0, 1.0, -2.0, 0.0f / 0.0f,\n"
        "  (_Bool)0.5, (_Bool)(0.0f / 0.0f), (_Bool)-0.0};\n"
        "static const int static_logic[17] = {\n"
        "  !0.0,\n"
        "  !-0.0,\n"
        "  !1.0,\n"
        "  1.0 && -2.0,\n"
        "  0.0 || -3.0,\n"
        "  (0.0f / 0.0f) && 1.0f,\n"
        "  0.0 && (int)2147483648.0,\n"
        "  1.0 || (int)2147483648.0,\n"
        "  0.0 ? (int)2147483648.0 : 9,\n"
        "  (0.0f / 0.0f) ? 11 : (int)2147483648.0,\n"
        "  ~(int)1.75,\n"
        "  (int)(double)3,\n"
        "  (double)3,\n"
        "  (static_double_t)3,\n"
        "  (long long)1.0,\n"
        "  (unsigned int)1.0,\n"
        "  9007199254740993ull == 9007199254740992.0};\n"
        "static const unsigned int static_unsigned_max = 4294967295.0;\n"
        "static const unsigned long long static_unsigned_wide =\n"
        "  9.223372036854776e18;\n"
        "static const long long static_signed_min =\n"
        "  -9.223372036854776e18;\n"
        "static const double static_wide_to_double = 9007199254740993ull;\n"
        "static const float static_unsigned_to_float = 4294967295u;\n"
        "static const double static_wide_expressions[3] = {\n"
        "  (double)9007199254740993ull,\n"
        "  9007199254740993ull + 0.0,\n"
        "  1 ? 9007199254740993ull : 0.0};\n"
        "enum { STATIC_E = 3, STATIC_F = 5 };\n"
        "static const double static_enum_expressions[2] = {\n"
        "  STATIC_E + 0.5,\n"
        "  STATIC_E ? 3.5 : 1ull};\n"
        "static const int static_enum_relation = STATIC_F > 4.0;\n";
    static const char source_suffix[] =
        "u32 float_bits(float value) { float_box box; box.value = value; return box.bits; }\n"
        "float float_from_bits(u32 bits) { float_box box; box.bits = bits; return box.value; }\n"
        "u32 double_low(double value) { double_box box; box.value = value; return box.words.low; "
        "}\n"
        "u32 double_high(double value) { double_box box; box.value = value; return box.words.high; "
        "}\n"
        "double double_from_words(u32 low, u32 high) { double_box box; box.words.low = low; "
        "box.words.high = high; return box.value; }\n"
        "u32 literal_zero_low(void) { return double_low(0.0); }\n"
        "u32 literal_tenth_low(void) { return double_low(0.1); }\n"
        "u32 literal_tenth_high(void) { return double_high(0.1); }\n"
        "u32 literal_one_high(void) { return double_high(1.0); }\n"
        "u32 literal_ten_high(void) { return double_high(10.0); }\n"
        "u32 signed_double_high(int value) { return double_high(value); }\n"
        "u32 signed_char_float_bits(signed char value) { return float_bits(value); }\n"
        "u32 signed_short_double_high(signed short value) { return double_high(value); }\n"
        "u32 unsigned_double_low(u32 value) { return double_low(value); }\n"
        "u32 unsigned_double_high(u32 value) { return double_high(value); }\n"
        "u32 unsigned_float_bits(u32 value) { return float_bits((float)value); }\n"
        "int truncate_float(u32 bits) { return float_from_bits(bits); }\n"
        "int truncate_double(u32 low, u32 high) { return double_from_words(low, high); }\n"
        "unsigned char truncate_unsigned_char(u32 bits) { return float_from_bits(bits); }\n"
        "unsigned short truncate_unsigned_short(u32 low, u32 high) { return double_from_words(low, "
        "high); }\n"
        "u32 assign_float_to_u32(u32 bits) { return float_from_bits(bits); }\n"
        "u32 cast_float_to_u32(u32 bits) { return (u32)float_from_bits(bits); }\n"
        "u32 assign_double_to_u32(u32 low, u32 high) { return double_from_words(low, high); }\n"
        "u32 cast_double_to_u32(u32 low, u32 high) { return (u32)double_from_words(low, high); }\n"
        "u32 truncate_double_to_unsigned_wide_low(u32 low, u32 high) { return "
        "(u32)(u64)double_from_words(low, high); }\n"
        "u32 truncate_double_to_unsigned_wide_high(u32 low, u32 high) { return "
        "(u32)((u64)double_from_words(low, high) >> 32); }\n"
        "u32 lexer_number_low(int digit) { double value = 0.0; value = value * 10.0 + "
        "(double)digit; value += 0.1; value *= 1.0; return double_low(value); }\n";
    static const char block_static_source[] = "typedef unsigned int u32;\n"
                                              "float read_local_scalar(void) {\n"
                                              "  static const float local_scalar = -0.09754516f;\n"
                                              "  return local_scalar;\n"
                                              "}\n"
                                              "float read_local_table(u32 index) {\n"
                                              "  static const float local_table[1][2] = "
                                              "{{0.35355339f, -0.0f}};\n"
                                              "  return local_table[0][index];\n"
                                              "}\n";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = NULL;
    ctool_buffer_t *first = NULL;
    ctool_buffer_t *second = NULL;
    ctool_buffer_t *failure = NULL;
    ctool_buffer_t *block_first = NULL;
    ctool_buffer_t *block_second = NULL;
    ctool_buffer_t *exact_first = NULL;
    ctool_buffer_t *exact_second = NULL;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t block_unit;
    ctool_c_translation_unit_t exact_unit;
    ctool_c_translation_unit_t invalid_unit;
    ctool_c_expression_t *invalid_expressions = NULL;
    ctool_c_initializer_t *invalid_initializers = NULL;
    ctool_source_t object_source;
    ctool_source_t block_object_source;
    ctool_source_t exact_object_source;
    ctool_elf32_object_t object;
    ctool_elf32_object_t block_object;
    ctool_elf32_object_t exact_object;
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    ctool_bytes_t block_first_bytes;
    ctool_bytes_t block_second_bytes;
    ctool_bytes_t exact_first_bytes;
    ctool_bytes_t exact_second_bytes;
    ctool_u32 unsigned_int = CTOOL_C_TYPE_NONE;
    ctool_u32 signed_int = CTOOL_C_TYPE_NONE;
    ctool_u32 signed_wide = CTOOL_C_TYPE_NONE;
    ctool_u32 unsigned_wide = CTOOL_C_TYPE_NONE;
    ctool_u32 double_type = CTOOL_C_TYPE_NONE;
    ctool_u32 long_double_type = CTOOL_C_TYPE_NONE;
    ctool_u32 floating_constant = CTOOL_C_AST_NONE;
    ctool_u32 static_floating = CTOOL_C_AST_NONE;
    ctool_u32 integer_to_floating = CTOOL_C_AST_NONE;
    ctool_u32 floating_to_unsigned_wide = CTOOL_C_AST_NONE;
    ctool_u32 index;
    ctool_status_t status;
    char source[sizeof(source_prefix) + sizeof(source_suffix) - 1u];
    int passed = 0;

    (void)memcpy(source, source_prefix, sizeof(source_prefix) - 1u);
    (void)memcpy(source + sizeof(source_prefix) - 1u, source_suffix, sizeof(source_suffix));
    (void)memset(&unit, 0, sizeof(unit));
    (void)memset(&block_unit, 0, sizeof(block_unit));
    (void)memset(&exact_unit, 0, sizeof(exact_unit));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source_mode(job, "/floating-scalars.c", source, CTOOL_TRUE, &unit) ||
        !obj_test_parse_source_mode(job, "/block-static-floating.c", block_static_source,
                                    CTOOL_TRUE, &block_unit) ||
        !obj_test_parse_source_mode(job, "/exact-floating-literals.c",
                                    cupidc_exact_floating_literal_source, CTOOL_TRUE,
                                    &exact_unit) ||
        unit.expression_count == 0u ||
        sizeof(*invalid_expressions) > SIZE_MAX / (size_t)unit.expression_count ||
        unit.initializer_count == 0u ||
        sizeof(*invalid_initializers) > SIZE_MAX / (size_t)unit.initializer_count) {
        goto cleanup;
    }
    for (index = 0u; index < unit.initializer_count; index++) {
        if (unit.initializers[index].kind == CTOOL_C_INITIALIZER_FLOATING &&
            unit.initializers[index].type < unit.layout.type_count &&
            unit.layout.types[unit.initializers[index].type].size == 4u) {
            static_floating = index;
            break;
        }
    }
    for (index = 0u; index < unit.graph.type_count; index++) {
        if (unit.graph.types[index].kind == CTOOL_C_TYPE_UNSIGNED_INT &&
            unit.graph.types[index].qualifiers == 0u) {
            unsigned_int = index;
        } else if (unit.graph.types[index].kind == CTOOL_C_TYPE_SIGNED_INT &&
                   unit.graph.types[index].qualifiers == 0u) {
            signed_int = index;
        } else if (unit.graph.types[index].kind == CTOOL_C_TYPE_SIGNED_LONG_LONG &&
                   unit.graph.types[index].qualifiers == 0u) {
            signed_wide = index;
        } else if (unit.graph.types[index].kind == CTOOL_C_TYPE_UNSIGNED_LONG_LONG &&
                   unit.graph.types[index].qualifiers == 0u) {
            unsigned_wide = index;
        } else if (unit.graph.types[index].kind == CTOOL_C_TYPE_DOUBLE &&
                   unit.graph.types[index].qualifiers == 0u) {
            double_type = index;
        } else if (unit.graph.types[index].kind == CTOOL_C_TYPE_LONG_DOUBLE &&
                   unit.graph.types[index].qualifiers == 0u) {
            long_double_type = index;
        }
    }
    for (index = 0u; index < unit.expression_count; index++) {
        const ctool_c_expression_t *expression = &unit.expressions[index];
        ctool_u32 child = expression->child_count == 1u
                              ? unit.expression_children[expression->first_child]
                              : CTOOL_C_AST_NONE;
        if (unit.expressions[index].kind == CTOOL_C_EXPRESSION_FLOATING_CONSTANT &&
            floating_constant == CTOOL_C_AST_NONE) {
            floating_constant = index;
        }
        if (expression->kind == CTOOL_C_EXPRESSION_IMPLICIT_CONVERSION &&
            expression->conversion == CTOOL_C_CONVERSION_ASSIGNMENT &&
            expression->type == double_type && child < unit.expression_count &&
            unit.expressions[child].type == signed_int) {
            integer_to_floating = index;
        }
        if (expression->kind == CTOOL_C_EXPRESSION_CAST &&
            expression->conversion == CTOOL_C_CONVERSION_NONE &&
            expression->type == unsigned_wide && child < unit.expression_count &&
            unit.expressions[child].type == double_type) {
            floating_to_unsigned_wide = index;
        }
    }
    if (unsigned_int == CTOOL_C_TYPE_NONE || signed_int == CTOOL_C_TYPE_NONE ||
        signed_wide == CTOOL_C_TYPE_NONE || unsigned_wide == CTOOL_C_TYPE_NONE ||
        double_type == CTOOL_C_TYPE_NONE || long_double_type == CTOOL_C_TYPE_NONE ||
        floating_constant == CTOOL_C_AST_NONE || static_floating == CTOOL_C_AST_NONE ||
        integer_to_floating == CTOOL_C_AST_NONE || floating_to_unsigned_wide == CTOOL_C_AST_NONE) {
        goto cleanup;
    }
    invalid_expressions = (ctool_c_expression_t *)malloc((size_t)unit.expression_count *
                                                         sizeof(*invalid_expressions));
    invalid_initializers = (ctool_c_initializer_t *)malloc((size_t)unit.initializer_count *
                                                           sizeof(*invalid_initializers));
    if (invalid_expressions == NULL || invalid_initializers == NULL) {
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &second);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &failure);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &block_first);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &block_second);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &exact_first);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &exact_second);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "floating scalar buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "floating scalar object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat floating scalar object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0) {
        (void)fprintf(stderr, "floating scalar objects are not deterministic\n");
        goto cleanup;
    }
    (void)memcpy(invalid_expressions, unit.expressions,
                 (size_t)unit.expression_count * sizeof(*invalid_expressions));
    invalid_expressions[floating_constant].type = unsigned_int;
    invalid_unit = unit;
    invalid_unit.expressions = invalid_expressions;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &invalid_unit, failure, CTOOL_ERR_UNSUPPORTED, CTOOL_C_IR_DIAG_UNSUPPORTED_TYPE,
            "CupidC IR lowering does not yet support this value type",
            "floating constant with integer type at object boundary")) {
        goto cleanup;
    }
    (void)memcpy(invalid_expressions, unit.expressions,
                 (size_t)unit.expression_count * sizeof(*invalid_expressions));
    invalid_expressions[floating_constant].type = long_double_type;
    invalid_expressions[floating_constant].integer_bits = 1ull;
    invalid_expressions[floating_constant].floating_high_bits = 0x7fffu;
    if (ctool_buffer_rewind(failure, 0u) != CTOOL_OK ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &invalid_unit, failure, CTOOL_ERR_UNSUPPORTED, CTOOL_C_IR_DIAG_UNSUPPORTED_TYPE,
            "CupidC IR lowering does not yet support this value type",
            "floating constant with pseudo-special long double payload at "
            "object boundary")) {
        goto cleanup;
    }
    (void)memcpy(invalid_expressions, unit.expressions,
                 (size_t)unit.expression_count * sizeof(*invalid_expressions));
    invalid_expressions[floating_constant].type = long_double_type;
    invalid_expressions[floating_constant].integer_bits = 0x8000000000000000ull;
    invalid_expressions[floating_constant].floating_high_bits = 0x8000u;
    if (ctool_buffer_rewind(failure, 0u) != CTOOL_OK ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &invalid_unit, failure, CTOOL_ERR_UNSUPPORTED, CTOOL_C_IR_DIAG_UNSUPPORTED_TYPE,
            "CupidC IR lowering does not yet support this value type",
            "long double literal exponent metadata at object boundary")) {
        goto cleanup;
    }
    (void)memcpy(invalid_expressions, unit.expressions,
                 (size_t)unit.expression_count * sizeof(*invalid_expressions));
    invalid_expressions[integer_to_floating].type = long_double_type;
    invalid_expressions[integer_to_floating].conversion = CTOOL_C_CONVERSION_QUALIFICATION;
    if (ctool_buffer_rewind(failure, 0u) != CTOOL_OK ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &invalid_unit, failure, CTOOL_ERR_UNSUPPORTED,
            CTOOL_C_IR_DIAG_UNSUPPORTED_CONVERSION,
            "CupidC IR lowering does not yet support this conversion",
            "qualified integer to long double conversion at object boundary")) {
        goto cleanup;
    }
    (void)memcpy(invalid_expressions, unit.expressions,
                 (size_t)unit.expression_count * sizeof(*invalid_expressions));
    invalid_expressions[floating_to_unsigned_wide].type = signed_wide;
    if (ctool_buffer_rewind(failure, 0u) != CTOOL_OK ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &invalid_unit, failure, CTOOL_ERR_UNSUPPORTED, CTOOL_C_IR_DIAG_UNSUPPORTED_TYPE,
            "CupidC IR lowering does not yet support this value type",
            "double to signed wide conversion at object boundary")) {
        goto cleanup;
    }
    (void)memcpy(invalid_expressions, unit.expressions,
                 (size_t)unit.expression_count * sizeof(*invalid_expressions));
    invalid_expressions[floating_to_unsigned_wide].conversion = CTOOL_C_CONVERSION_ASSIGNMENT;
    if (ctool_buffer_rewind(failure, 0u) != CTOOL_OK ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &invalid_unit, failure, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "implicit double to unsigned wide conversion at object boundary") ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK ||
        !obj_test_expect_object_success_preserves_unit(
            job, &unit, failure, "double to unsigned wide conversion recovery")) {
        goto cleanup;
    }
    (void)memcpy(invalid_initializers, unit.initializers,
                 (size_t)unit.initializer_count * sizeof(*invalid_initializers));
    invalid_initializers[static_floating].type = unsigned_int;
    invalid_unit = unit;
    invalid_unit.initializers = invalid_initializers;
    if (ctool_buffer_rewind(failure, 0u) != CTOOL_OK ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &invalid_unit, failure, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "static floating initializer with integer type")) {
        goto cleanup;
    }
    (void)memcpy(invalid_initializers, unit.initializers,
                 (size_t)unit.initializer_count * sizeof(*invalid_initializers));
    invalid_initializers[static_floating].integer_bits |= 0x0000000100000000ull;
    if (ctool_buffer_rewind(failure, 0u) != CTOOL_OK ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &invalid_unit, failure, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "static float initializer with out-of-width bits")) {
        goto cleanup;
    }
    object_source.path.text = ctool_string("/floating-scalars.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read floating scalar object") ||
        !validate_floating_scalar_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    if (!obj_test_expect_object_success_preserves_unit(job, &block_unit, block_first,
                                                       "block static floating object") ||
        !obj_test_expect_object_success_preserves_unit(job, &block_unit, block_second,
                                                       "repeat block static floating object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    block_first_bytes = ctool_buffer_view(block_first);
    block_second_bytes = ctool_buffer_view(block_second);
    if (block_first_bytes.size != block_second_bytes.size ||
        memcmp(block_first_bytes.data, block_second_bytes.data, (size_t)block_first_bytes.size) !=
            0) {
        (void)fprintf(stderr, "block static floating objects are not deterministic\n");
        goto cleanup;
    }
    block_object_source.path.text = ctool_string("/block-static-floating.o");
    block_object_source.contents = block_second_bytes;
    (void)memset(&block_object, 0xa5, sizeof(block_object));
    status = ctool_elf32_read(job, &block_object_source, &block_object);
    if (!obj_test_check_status(status, CTOOL_OK, "read block static floating object") ||
        !validate_block_static_floating_object(&block_unit, &block_object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    if (!obj_test_expect_object_success_preserves_unit(job, &exact_unit, exact_first,
                                                       "exact floating literal object") ||
        !obj_test_expect_object_success_preserves_unit(job, &exact_unit, exact_second,
                                                       "repeat exact floating literal object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    exact_first_bytes = ctool_buffer_view(exact_first);
    exact_second_bytes = ctool_buffer_view(exact_second);
    if (exact_first_bytes.size != exact_second_bytes.size ||
        memcmp(exact_first_bytes.data, exact_second_bytes.data, (size_t)exact_first_bytes.size) !=
            0) {
        (void)fprintf(stderr, "exact floating literal objects are not deterministic\n");
        goto cleanup;
    }
    exact_object_source.path.text = ctool_string("/exact-floating-literals.o");
    exact_object_source.contents = exact_second_bytes;
    (void)memset(&exact_object, 0xa5, sizeof(exact_object));
    status = ctool_elf32_read(job, &exact_object_source, &exact_object);
    if (!obj_test_check_status(status, CTOOL_OK, "read exact floating literal object") ||
        !validate_exact_floating_literal_object(job, &exact_object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(invalid_initializers);
    free(invalid_expressions);
    if (failure != NULL) {
        ctool_buffer_close(failure);
    }
    if (exact_second != NULL) {
        ctool_buffer_close(exact_second);
    }
    if (exact_first != NULL) {
        ctool_buffer_close(exact_first);
    }
    if (block_second != NULL) {
        ctool_buffer_close(block_second);
    }
    if (block_first != NULL) {
        ctool_buffer_close(block_first);
    }
    if (second != NULL) {
        ctool_buffer_close(second);
    }
    if (first != NULL) {
        ctool_buffer_close(first);
    }
    if (job != NULL) {
        ctool_job_close(job);
    }
    if (passed != 0) {
        (void)puts("floating-scalars: ok");
        return 0;
    }
    return 1;
}

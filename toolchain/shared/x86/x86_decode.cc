/**
 * @file x86_decode.cc
 * @brief Decode supported x86 forms in 16- and 32-bit modes.
 *
 * Interprets instruction prefixes, ModR/M, addressing and immediates
 * using the shared catalogue and optional decoder index.
 */

#include "x86_internal.h"

typedef struct {
    ctool_u32 opcode_offset;
    ctool_bool has_66;
    ctool_bool has_67;
    ctool_bool has_lock;
    ctool_bool has_rep;
    ctool_bool has_repne;
    ctool_x86_reg_t segment;
    ctool_bool invalid;
} x86_decoded_prefixes_t;

typedef enum {
    X86_PARSE_OK = 0,
    X86_PARSE_NO_MATCH,
    X86_PARSE_TRUNCATED,
    X86_PARSE_INVALID
} x86_parse_result_t;

static ctool_u32 x86_read_value(const ctool_u8 *data, ctool_u8 byte_width) {
    ctool_u32 value = 0u;
    ctool_u8 index;
    for (index = 0u; index < byte_width; index++) {
        value |= (ctool_u32)data[index] << (8u * index);
    }
    return value;
}

static x86_decoded_prefixes_t x86_decode_prefixes(ctool_bytes_t bytes, ctool_u32 start) {
    x86_decoded_prefixes_t result;
    ctool_u32 offset = start;
    result.opcode_offset = start;
    result.has_66 = CTOOL_FALSE;
    result.has_67 = CTOOL_FALSE;
    result.has_lock = CTOOL_FALSE;
    result.has_rep = CTOOL_FALSE;
    result.has_repne = CTOOL_FALSE;
    result.segment.class_id = CTOOL_X86_REG_NONE;
    result.segment.index = 0u;
    result.invalid = CTOOL_FALSE;
    while (offset < bytes.size && offset - start < CTOOL_X86_MAX_INSTRUCTION_BYTES) {
        ctool_u8 byte = bytes.data[offset];
        ctool_bool recognized = CTOOL_TRUE;
        if (byte == 0x66u) {
            if (result.has_66 == CTOOL_TRUE) {
                result.invalid = CTOOL_TRUE;
            }
            result.has_66 = CTOOL_TRUE;
        } else if (byte == 0x67u) {
            if (result.has_67 == CTOOL_TRUE) {
                result.invalid = CTOOL_TRUE;
            }
            result.has_67 = CTOOL_TRUE;
        } else if (byte == 0xf0u) {
            if (result.has_lock == CTOOL_TRUE) {
                result.invalid = CTOOL_TRUE;
            }
            result.has_lock = CTOOL_TRUE;
        } else if (byte == 0xf3u) {
            if (result.has_rep == CTOOL_TRUE || result.has_repne == CTOOL_TRUE) {
                result.invalid = CTOOL_TRUE;
            }
            result.has_rep = CTOOL_TRUE;
        } else if (byte == 0xf2u) {
            if (result.has_rep == CTOOL_TRUE || result.has_repne == CTOOL_TRUE) {
                result.invalid = CTOOL_TRUE;
            }
            result.has_repne = CTOOL_TRUE;
        } else if (byte == 0x26u || byte == 0x2eu || byte == 0x36u || byte == 0x3eu ||
                   byte == 0x64u || byte == 0x65u) {
            static const ctool_u8 prefix_bytes[6] = {0x26u, 0x2eu, 0x36u, 0x3eu, 0x64u, 0x65u};
            ctool_u8 index;
            if (result.segment.class_id != CTOOL_X86_REG_NONE) {
                result.invalid = CTOOL_TRUE;
            }
            result.segment.class_id = CTOOL_X86_REG_SEGMENT;
            result.segment.index = 0u;
            for (index = 0u; index < 6u; index++) {
                if (prefix_bytes[index] == byte) {
                    result.segment.index = index;
                }
            }
        } else {
            recognized = CTOOL_FALSE;
        }
        if (recognized == CTOOL_FALSE) {
            break;
        }
        offset++;
    }
    if (offset - start >= CTOOL_X86_MAX_INSTRUCTION_BYTES) {
        result.invalid = CTOOL_TRUE;
    }
    result.opcode_offset = offset;
    return result;
}

static ctool_bool x86_prefixes_match(const x86_decoded_prefixes_t *prefixes, ctool_x86_mode_t mode,
                                     const x86_form_row_t *row) {
    ctool_bool mandatory_66 = row->mandatory_prefix == 0x66u ? CTOOL_TRUE : CTOOL_FALSE;
    ctool_bool mandatory_f2 = row->mandatory_prefix == 0xf2u ? CTOOL_TRUE : CTOOL_FALSE;
    ctool_bool mandatory_f3 = row->mandatory_prefix == 0xf3u ? CTOOL_TRUE : CTOOL_FALSE;
    ctool_bool operand_66 =
        row->operand_bits != 0u && row->operand_bits != 8u && row->operand_bits != (ctool_u16)mode
            ? CTOOL_TRUE
            : CTOOL_FALSE;
    if (prefixes->invalid == CTOOL_TRUE ||
        prefixes->has_66 !=
            (mandatory_66 == CTOOL_TRUE || operand_66 == CTOOL_TRUE ? CTOOL_TRUE : CTOOL_FALSE)) {
        return CTOOL_FALSE;
    }
    if (mandatory_f2 == CTOOL_TRUE) {
        if (prefixes->has_repne == CTOOL_FALSE || prefixes->has_rep == CTOOL_TRUE) {
            return CTOOL_FALSE;
        }
    } else if (mandatory_f3 == CTOOL_TRUE) {
        if (prefixes->has_rep == CTOOL_FALSE || prefixes->has_repne == CTOOL_TRUE) {
            return CTOOL_FALSE;
        }
    } else if ((prefixes->has_rep == CTOOL_TRUE || prefixes->has_repne == CTOOL_TRUE) &&
               (row->flags & X86_FORM_REP_ALLOWED) == 0u) {
        return CTOOL_FALSE;
    }
    return CTOOL_TRUE;
}

static ctool_x86_reg_t x86_register_for_class(x86_operand_class_t class_id, ctool_u8 index) {
    ctool_x86_reg_t result;
    result.class_id = CTOOL_X86_REG_NONE;
    result.index = 0u;
    switch (class_id) {
        case X86_OC_GPR8:
        case X86_OC_RM8:
            result.class_id = CTOOL_X86_REG_GPR8;
            break;
        case X86_OC_GPR16:
        case X86_OC_RM16:
            result.class_id = CTOOL_X86_REG_GPR16;
            break;
        case X86_OC_GPR32:
        case X86_OC_RM32:
            result.class_id = CTOOL_X86_REG_GPR32;
            break;
        case X86_OC_SEGMENT:
            result.class_id = CTOOL_X86_REG_SEGMENT;
            break;
        case X86_OC_CONTROL:
            result.class_id = CTOOL_X86_REG_CONTROL;
            break;
        case X86_OC_X87:
            result.class_id = CTOOL_X86_REG_X87;
            break;
        case X86_OC_MMX:
        case X86_OC_MMX_RM32:
        case X86_OC_MMX_RM64:
            result.class_id = CTOOL_X86_REG_MMX;
            break;
        case X86_OC_XMM:
        case X86_OC_XMM_RM32:
        case X86_OC_XMM_RM64:
        case X86_OC_XMM_RM128:
            result.class_id = CTOOL_X86_REG_XMM;
            break;
        default:
            break;
    }
    result.index = index;
    return result;
}

static void x86_set_memory_width(ctool_x86_operand_t *operand, x86_operand_class_t class_id) {
    operand->width_bits = x86_class_width(class_id);
    if (operand->width_bits == 0u && class_id == X86_OC_MEM) {
        operand->width_bits = 0u;
    }
}

static ctool_bool x86_class_allows_memory(x86_operand_class_t class_id) {
    switch (class_id) {
        case X86_OC_RM8:
        case X86_OC_RM16:
        case X86_OC_RM32:
        case X86_OC_MEM:
        case X86_OC_MEM8:
        case X86_OC_MEM16:
        case X86_OC_MEM32:
        case X86_OC_MEM48:
        case X86_OC_MEM64:
        case X86_OC_MEM80:
        case X86_OC_MEM128:
        case X86_OC_MMX_RM32:
        case X86_OC_MMX_RM64:
        case X86_OC_XMM_RM32:
        case X86_OC_XMM_RM64:
        case X86_OC_XMM_RM128:
            return CTOOL_TRUE;
        default:
            return CTOOL_FALSE;
    }
}

static ctool_bool x86_class_allows_register(x86_operand_class_t class_id) {
    switch (class_id) {
        case X86_OC_GPR8:
        case X86_OC_GPR16:
        case X86_OC_GPR32:
        case X86_OC_RM8:
        case X86_OC_RM16:
        case X86_OC_RM32:
        case X86_OC_SEGMENT:
        case X86_OC_CONTROL:
        case X86_OC_X87:
        case X86_OC_MMX:
        case X86_OC_MMX_RM32:
        case X86_OC_MMX_RM64:
        case X86_OC_XMM:
        case X86_OC_XMM_RM32:
        case X86_OC_XMM_RM64:
        case X86_OC_XMM_RM128:
            return CTOOL_TRUE;
        default:
            return CTOOL_FALSE;
    }
}

static void x86_decode_fixed_register(const x86_form_row_t *row, ctool_u32 operand_index,
                                      ctool_u8 register_index, ctool_x86_decoded_t *decoded) {
    ctool_x86_operand_t *operand = &decoded->instruction.operands[operand_index];
    x86_operand_class_t class_id = (x86_operand_class_t)row->operand_classes[operand_index];
    operand->kind = CTOOL_X86_OPERAND_REGISTER;
    operand->as.reg = x86_register_for_class(class_id, register_index);
    operand->width_bits = x86_class_width(class_id);
}

static void x86_decode_fixed_operands(const x86_form_row_t *row, ctool_x86_decoded_t *decoded) {
    if ((row->flags & X86_FORM_FIXED_REG0) != 0u) {
        x86_decode_fixed_register(row, 0u, 0u, decoded);
    }
    if ((row->flags & X86_FORM_FIXED_REG1) != 0u) {
        x86_decode_fixed_register(row, 1u, 0u, decoded);
    }
    if ((row->flags & X86_FORM_FIXED_DX0) != 0u) {
        x86_decode_fixed_register(row, 0u, 2u, decoded);
    }
    if ((row->flags & X86_FORM_FIXED_DX1) != 0u) {
        x86_decode_fixed_register(row, 1u, 2u, decoded);
    }
    if ((row->flags & X86_FORM_FIXED_CL1) != 0u) {
        x86_decode_fixed_register(row, 1u, 1u, decoded);
    }
    if ((row->flags & X86_FORM_FIXED_CL2) != 0u) {
        x86_decode_fixed_register(row, 2u, 1u, decoded);
    }
    if ((row->flags & X86_FORM_FIXED_SEG_ES) != 0u) {
        x86_decode_fixed_register(row, 0u, 0u, decoded);
    } else if ((row->flags & X86_FORM_FIXED_SEG_CS) != 0u) {
        x86_decode_fixed_register(row, 0u, 1u, decoded);
    } else if ((row->flags & X86_FORM_FIXED_SEG_SS) != 0u) {
        x86_decode_fixed_register(row, 0u, 2u, decoded);
    } else if ((row->flags & X86_FORM_FIXED_SEG_DS) != 0u) {
        x86_decode_fixed_register(row, 0u, 3u, decoded);
    } else if ((row->flags & X86_FORM_FIXED_SEG_FS) != 0u) {
        x86_decode_fixed_register(row, 0u, 4u, decoded);
    } else if ((row->flags & X86_FORM_FIXED_SEG_GS) != 0u) {
        x86_decode_fixed_register(row, 0u, 5u, decoded);
    }
}

static x86_parse_result_t x86_decode_moffs(ctool_bytes_t bytes, ctool_u32 start, ctool_u32 *offset,
                                           ctool_u16 address_bits, ctool_x86_reg_t segment,
                                           const x86_form_row_t *row,
                                           ctool_x86_decoded_t *decoded) {
    ctool_u32 operand_index;
    ctool_u8 byte_width = (ctool_u8)(address_bits / 8u);
    ctool_u32 value;
    ctool_u8 field_offset;
    for (operand_index = 0u; operand_index < (ctool_u32)row->operand_count; operand_index++) {
        x86_operand_class_t class_id = (x86_operand_class_t)row->operand_classes[operand_index];
        if (class_id == X86_OC_MEM8 || class_id == X86_OC_MEM16 || class_id == X86_OC_MEM32) {
            ctool_x86_operand_t *operand = &decoded->instruction.operands[operand_index];
            if (*offset > bytes.size || bytes.size - *offset < byte_width) {
                return X86_PARSE_TRUNCATED;
            }
            field_offset = (ctool_u8)(*offset - start);
            value = x86_read_value(bytes.data + *offset, byte_width);
            operand->kind = CTOOL_X86_OPERAND_MEMORY;
            operand->width_bits = x86_class_width(class_id);
            operand->as.memory.address_bits = address_bits;
            operand->as.memory.segment = segment;
            operand->as.memory.base.class_id = CTOOL_X86_REG_NONE;
            operand->as.memory.base.index = 0u;
            operand->as.memory.index.class_id = CTOOL_X86_REG_NONE;
            operand->as.memory.index.index = 0u;
            operand->as.memory.scale = 1u;
            operand->as.memory.displacement.kind = CTOOL_X86_VALUE_CONSTANT;
            operand->as.memory.displacement.bits = value;
            operand->as.memory.displacement.addend = 0;
            operand->as.memory.displacement.reference = 0u;
            operand->as.memory.displacement_bits = address_bits;
            *offset += byte_width;
            if (x86_add_field(&decoded->encoding, CTOOL_X86_FIELD_DISPLACEMENT,
                              CTOOL_X86_RELOC_NONE, (ctool_u8)operand_index, field_offset,
                              byte_width, 0u, 0u, (ctool_i32)value) != CTOOL_OK) {
                return X86_PARSE_INVALID;
            }
            return X86_PARSE_OK;
        }
    }
    return X86_PARSE_INVALID;
}

static x86_parse_result_t x86_decode_rm32(ctool_bytes_t bytes, ctool_u32 start, ctool_u32 *offset,
                                          ctool_u8 mod, ctool_u8 rm, ctool_x86_reg_t segment,
                                          ctool_x86_operand_t *operand,
                                          ctool_x86_encoding_t *encoding, ctool_u8 operand_index) {
    ctool_u8 displacement_bytes = 0u;
    ctool_bool has_base = CTOOL_TRUE;
    ctool_u8 base = rm;
    operand->kind = CTOOL_X86_OPERAND_MEMORY;
    operand->as.memory.address_bits = 32u;
    operand->as.memory.segment = segment;
    operand->as.memory.base.class_id = CTOOL_X86_REG_GPR32;
    operand->as.memory.base.index = rm;
    operand->as.memory.index.class_id = CTOOL_X86_REG_NONE;
    operand->as.memory.index.index = 0u;
    operand->as.memory.scale = 1u;
    operand->as.memory.displacement.kind = CTOOL_X86_VALUE_CONSTANT;
    operand->as.memory.displacement.bits = 0u;
    operand->as.memory.displacement.addend = 0;
    operand->as.memory.displacement.reference = 0u;
    operand->as.memory.displacement_bits = 0u;
    if (rm == 4u) {
        ctool_u8 sib;
        ctool_u8 scale;
        ctool_u8 index;
        if (*offset >= bytes.size) {
            return X86_PARSE_TRUNCATED;
        }
        sib = bytes.data[*offset];
        *offset += 1u;
        scale = (ctool_u8)((sib >> 6u) & 3u);
        index = (ctool_u8)((sib >> 3u) & 7u);
        base = (ctool_u8)(sib & 7u);
        operand->as.memory.scale = (ctool_u8)(1u << scale);
        if (index != 4u) {
            operand->as.memory.index.class_id = CTOOL_X86_REG_GPR32;
            operand->as.memory.index.index = index;
        }
        if (mod == 0u && base == 5u) {
            has_base = CTOOL_FALSE;
        }
    } else if (mod == 0u && rm == 5u) {
        has_base = CTOOL_FALSE;
    }
    if (has_base == CTOOL_TRUE) {
        operand->as.memory.base.class_id = CTOOL_X86_REG_GPR32;
        operand->as.memory.base.index = base;
    } else {
        operand->as.memory.base.class_id = CTOOL_X86_REG_NONE;
        operand->as.memory.base.index = 0u;
    }
    if (mod == 1u) {
        displacement_bytes = 1u;
    } else if (mod == 2u || has_base == CTOOL_FALSE) {
        displacement_bytes = 4u;
    }
    if (displacement_bytes != 0u) {
        ctool_u32 value;
        ctool_u8 field_offset;
        if (*offset > bytes.size || bytes.size - *offset < displacement_bytes) {
            return X86_PARSE_TRUNCATED;
        }
        field_offset = (ctool_u8)(*offset - start);
        value = x86_read_value(bytes.data + *offset, displacement_bytes);
        if (displacement_bytes == 1u && (value & 0x80u) != 0u) {
            value |= 0xffffff00u;
        }
        operand->as.memory.displacement.bits = value;
        operand->as.memory.displacement_bits = (ctool_u16)(displacement_bytes * 8u);
        *offset += displacement_bytes;
        if (x86_add_field(encoding, CTOOL_X86_FIELD_DISPLACEMENT, CTOOL_X86_RELOC_NONE,
                          operand_index, field_offset, displacement_bytes, 0u, 0u,
                          (ctool_i32)value) != CTOOL_OK) {
            return X86_PARSE_INVALID;
        }
    }
    return X86_PARSE_OK;
}

static x86_parse_result_t x86_decode_rm16(ctool_bytes_t bytes, ctool_u32 start, ctool_u32 *offset,
                                          ctool_u8 mod, ctool_u8 rm, ctool_x86_reg_t segment,
                                          ctool_x86_operand_t *operand,
                                          ctool_x86_encoding_t *encoding, ctool_u8 operand_index) {
    static const ctool_u8 bases[8] = {3u, 3u, 5u, 5u, 6u, 7u, 5u, 3u};
    static const ctool_u8 indexes[8] = {6u, 7u, 6u, 7u, 0xffu, 0xffu, 0xffu, 0xffu};
    ctool_u8 displacement_bytes = 0u;
    ctool_bool direct = mod == 0u && rm == 6u ? CTOOL_TRUE : CTOOL_FALSE;
    operand->kind = CTOOL_X86_OPERAND_MEMORY;
    operand->as.memory.address_bits = 16u;
    operand->as.memory.segment = segment;
    operand->as.memory.scale = 1u;
    operand->as.memory.displacement.kind = CTOOL_X86_VALUE_CONSTANT;
    operand->as.memory.displacement.bits = 0u;
    operand->as.memory.displacement.addend = 0;
    operand->as.memory.displacement.reference = 0u;
    operand->as.memory.displacement_bits = 0u;
    if (direct == CTOOL_TRUE) {
        operand->as.memory.base.class_id = CTOOL_X86_REG_NONE;
        operand->as.memory.base.index = 0u;
        operand->as.memory.index.class_id = CTOOL_X86_REG_NONE;
        operand->as.memory.index.index = 0u;
        displacement_bytes = 2u;
    } else {
        operand->as.memory.base.class_id = CTOOL_X86_REG_GPR16;
        operand->as.memory.base.index = bases[rm];
        if (indexes[rm] != 0xffu) {
            operand->as.memory.index.class_id = CTOOL_X86_REG_GPR16;
            operand->as.memory.index.index = indexes[rm];
        } else {
            operand->as.memory.index.class_id = CTOOL_X86_REG_NONE;
            operand->as.memory.index.index = 0u;
        }
        if (mod == 1u) {
            displacement_bytes = 1u;
        } else if (mod == 2u) {
            displacement_bytes = 2u;
        }
    }
    if (displacement_bytes != 0u) {
        ctool_u32 value;
        ctool_u8 field_offset;
        if (*offset > bytes.size || bytes.size - *offset < displacement_bytes) {
            return X86_PARSE_TRUNCATED;
        }
        field_offset = (ctool_u8)(*offset - start);
        value = x86_read_value(bytes.data + *offset, displacement_bytes);
        if ((displacement_bytes == 1u && (value & 0x80u) != 0u) ||
            (displacement_bytes == 2u && direct == CTOOL_FALSE && (value & 0x8000u) != 0u)) {
            value |= displacement_bytes == 2u ? 0xffff0000u : 0xffffff00u;
        }
        operand->as.memory.displacement.bits = value;
        operand->as.memory.displacement_bits = (ctool_u16)(displacement_bytes * 8u);
        *offset += displacement_bytes;
        if (x86_add_field(encoding, CTOOL_X86_FIELD_DISPLACEMENT, CTOOL_X86_RELOC_NONE,
                          operand_index, field_offset, displacement_bytes, 0u, 0u,
                          (ctool_i32)value) != CTOOL_OK) {
            return X86_PARSE_INVALID;
        }
    }
    return X86_PARSE_OK;
}

static x86_parse_result_t x86_decode_far_pointer(ctool_bytes_t bytes, ctool_u32 start,
                                                 ctool_u32 *offset, ctool_u8 offset_width,
                                                 ctool_x86_operand_t *operand,
                                                 ctool_x86_encoding_t *encoding) {
    ctool_u8 field_offset;
    ctool_u32 offset_value;
    ctool_u32 segment_value;
    if (*offset > bytes.size || bytes.size - *offset < offset_width + 2u) {
        return X86_PARSE_TRUNCATED;
    }
    field_offset = (ctool_u8)(*offset - start);
    offset_value = x86_read_value(bytes.data + *offset, offset_width);
    operand->kind = CTOOL_X86_OPERAND_FAR_POINTER;
    operand->width_bits = (ctool_u16)(offset_width * 8u);
    operand->encoding_bits = (ctool_u16)(offset_width * 8u);
    operand->as.far_pointer.offset.kind = CTOOL_X86_VALUE_CONSTANT;
    operand->as.far_pointer.offset.bits = offset_value;
    operand->as.far_pointer.offset.addend = 0;
    operand->as.far_pointer.offset.reference = 0u;
    *offset += offset_width;
    if (x86_add_field(encoding, CTOOL_X86_FIELD_FAR_OFFSET, CTOOL_X86_RELOC_NONE, 0u, field_offset,
                      offset_width, 0u, 0u, (ctool_i32)offset_value) != CTOOL_OK) {
        return X86_PARSE_INVALID;
    }
    field_offset = (ctool_u8)(*offset - start);
    segment_value = x86_read_value(bytes.data + *offset, 2u);
    operand->as.far_pointer.segment.kind = CTOOL_X86_VALUE_CONSTANT;
    operand->as.far_pointer.segment.bits = segment_value;
    operand->as.far_pointer.segment.addend = 0;
    operand->as.far_pointer.segment.reference = 0u;
    *offset += 2u;
    if (x86_add_field(encoding, CTOOL_X86_FIELD_FAR_SEGMENT, CTOOL_X86_RELOC_NONE, 0u, field_offset,
                      2u, 0u, 0u, (ctool_i32)segment_value) != CTOOL_OK) {
        return X86_PARSE_INVALID;
    }
    return X86_PARSE_OK;
}

static void x86_zero_decoded(ctool_x86_decoded_t *decoded) {
    ctool_u8 *bytes = (ctool_u8 *)decoded;
    ctool_u32 index;
    for (index = 0u; index < (ctool_u32)sizeof(*decoded); index++) {
        bytes[index] = 0u;
    }
}

static x86_parse_result_t x86_decode_row(ctool_bytes_t bytes, ctool_u32 start,
                                         ctool_x86_mode_t mode,
                                         const x86_decoded_prefixes_t *prefixes,
                                         const x86_form_row_t *row, ctool_x86_form_t form,
                                         ctool_x86_decoded_t *decoded) {
    ctool_u32 offset = prefixes->opcode_offset;
    ctool_u32 opcode_index;
    ctool_u8 opcode_reg = 0u;
    ctool_u8 mod = 0u;
    ctool_u8 reg_field = 0u;
    ctool_u8 rm = 0u;
    ctool_u16 address_bits =
        prefixes->has_67 == CTOOL_TRUE ? (mode == CTOOL_X86_MODE_16 ? 32u : 16u) : (ctool_u16)mode;
    ctool_u32 operand_index;
    for (opcode_index = 0u; opcode_index < (ctool_u32)row->opcode_length; opcode_index++) {
        ctool_u8 expected = row->opcode[opcode_index];
        ctool_u8 actual;
        if (offset >= bytes.size) {
            return X86_PARSE_TRUNCATED;
        }
        actual = bytes.data[offset];
        if (opcode_index + 1u == (ctool_u32)row->opcode_length && row->opcode_reg_operand >= 0) {
            if ((actual & row->final_opcode_mask) != expected) {
                return X86_PARSE_NO_MATCH;
            }
            opcode_reg = (ctool_u8)(actual & (ctool_u8)~row->final_opcode_mask);
        } else if (actual != expected) {
            return X86_PARSE_NO_MATCH;
        }
        offset++;
    }
    if (x86_prefixes_match(prefixes, mode, row) == CTOOL_FALSE) {
        return X86_PARSE_NO_MATCH;
    }
    if (prefixes->has_lock == CTOOL_TRUE && (row->flags & X86_FORM_LOCKABLE) == 0u) {
        return X86_PARSE_INVALID;
    }
    if ((row->flags & X86_FORM_INVALID_ENCODING) != 0u && row->modrm_rm_operand < 0) {
        return X86_PARSE_INVALID;
    }
    /* Rejected opcodes and prefixes never expose a candidate. */
    x86_zero_decoded(decoded);
    decoded->instruction.mnemonic = row->mnemonic;
    decoded->instruction.operand_bits =
        row->operand_bits == 0u ? (ctool_u16)mode : row->operand_bits;
    decoded->instruction.address_bits = address_bits;
    decoded->instruction.prefixes = 0u;
    if (prefixes->has_lock == CTOOL_TRUE) {
        decoded->instruction.prefixes |= CTOOL_X86_PREFIX_LOCK;
    }
    if (row->mandatory_prefix != 0xf3u && prefixes->has_rep == CTOOL_TRUE) {
        decoded->instruction.prefixes |= CTOOL_X86_PREFIX_REP;
    }
    if (row->mandatory_prefix != 0xf2u && prefixes->has_repne == CTOOL_TRUE) {
        decoded->instruction.prefixes |= CTOOL_X86_PREFIX_REPNE;
    }
    decoded->instruction.operand_count = row->operand_count;
    for (operand_index = 0u; operand_index < CTOOL_X86_MAX_OPERANDS; operand_index++) {
        decoded->instruction.operands[operand_index].kind = CTOOL_X86_OPERAND_NONE;
        decoded->instruction.operands[operand_index].width_bits = 0u;
        decoded->instruction.operands[operand_index].encoding_bits = 0u;
    }
    x86_decode_fixed_operands(row, decoded);
    if ((row->flags & X86_FORM_MOFFS) != 0u) {
        x86_parse_result_t moffs_result =
            x86_decode_moffs(bytes, start, &offset, address_bits, prefixes->segment, row, decoded);
        if (moffs_result != X86_PARSE_OK) {
            return moffs_result;
        }
    }
    if (row->opcode_reg_operand >= 0) {
        ctool_x86_operand_t *operand =
            &decoded->instruction.operands[(ctool_u32)row->opcode_reg_operand];
        operand->kind = CTOOL_X86_OPERAND_REGISTER;
        operand->as.reg = x86_register_for_class(
            (x86_operand_class_t)row->operand_classes[(ctool_u32)row->opcode_reg_operand],
            opcode_reg);
        operand->width_bits = x86_class_width(
            (x86_operand_class_t)row->operand_classes[(ctool_u32)row->opcode_reg_operand]);
        if (x86_form_reg_allowed(row, (ctool_u32)row->opcode_reg_operand, operand->as.reg) ==
            CTOOL_FALSE) {
            return X86_PARSE_INVALID;
        }
    }
    if (row->modrm_rm_operand >= 0) {
        ctool_x86_operand_t *rm_operand;
        x86_operand_class_t rm_class =
            (x86_operand_class_t)row->operand_classes[(ctool_u32)row->modrm_rm_operand];
        x86_parse_result_t parse_result;
        ctool_u8 modrm;
        if (offset >= bytes.size) {
            return X86_PARSE_TRUNCATED;
        }
        modrm = bytes.data[offset];
        offset++;
        mod = (ctool_u8)((modrm >> 6u) & 3u);
        reg_field = (ctool_u8)((modrm >> 3u) & 7u);
        rm = (ctool_u8)(modrm & 7u);
        if (row->modrm_digit != X86_NO_DIGIT && reg_field != row->modrm_digit) {
            return X86_PARSE_NO_MATCH;
        }
        if ((row->flags & X86_FORM_INVALID_ENCODING) != 0u) {
            return X86_PARSE_INVALID;
        }
        rm_operand = &decoded->instruction.operands[(ctool_u32)row->modrm_rm_operand];
        if (mod == 3u) {
            if (x86_class_allows_register(rm_class) == CTOOL_FALSE ||
                (row->flags & X86_FORM_MEMORY_ONLY) != 0u) {
                return X86_PARSE_NO_MATCH;
            }
            rm_operand->kind = CTOOL_X86_OPERAND_REGISTER;
            rm_operand->as.reg = x86_register_for_class(rm_class, rm);
            rm_operand->width_bits = x86_class_width(rm_class);
            if (x86_form_reg_allowed(row, (ctool_u32)row->modrm_rm_operand, rm_operand->as.reg) ==
                    CTOOL_FALSE ||
                prefixes->has_lock == CTOOL_TRUE) {
                return X86_PARSE_INVALID;
            }
        } else {
            if (x86_class_allows_memory(rm_class) == CTOOL_FALSE ||
                (row->flags & X86_FORM_REGISTER_ONLY) != 0u) {
                return X86_PARSE_INVALID;
            }
            x86_set_memory_width(rm_operand, rm_class);
            parse_result =
                address_bits == 16u
                    ? x86_decode_rm16(bytes, start, &offset, mod, rm, prefixes->segment, rm_operand,
                                      &decoded->encoding, (ctool_u8)row->modrm_rm_operand)
                    : x86_decode_rm32(bytes, start, &offset, mod, rm, prefixes->segment, rm_operand,
                                      &decoded->encoding, (ctool_u8)row->modrm_rm_operand);
            if (parse_result != X86_PARSE_OK) {
                return parse_result;
            }
        }
        if (row->modrm_reg_operand >= 0) {
            ctool_x86_operand_t *reg_operand =
                &decoded->instruction.operands[(ctool_u32)row->modrm_reg_operand];
            x86_operand_class_t reg_class =
                (x86_operand_class_t)row->operand_classes[(ctool_u32)row->modrm_reg_operand];
            reg_operand->kind = CTOOL_X86_OPERAND_REGISTER;
            reg_operand->as.reg = x86_register_for_class(reg_class, reg_field);
            reg_operand->width_bits = x86_class_width(reg_class);
            if (x86_form_reg_allowed(row, (ctool_u32)row->modrm_reg_operand, reg_operand->as.reg) ==
                CTOOL_FALSE) {
                return X86_PARSE_INVALID;
            }
        }
    }
    if (row->value_operand >= 0) {
        ctool_u8 byte_width = (ctool_u8)(row->value_bits / 8u);
        ctool_x86_operand_t *operand =
            &decoded->instruction.operands[(ctool_u32)row->value_operand];
        ctool_u32 value;
        ctool_u8 field_offset;
        if (offset > bytes.size || bytes.size - offset < byte_width) {
            return X86_PARSE_TRUNCATED;
        }
        field_offset = (ctool_u8)(offset - start);
        value = x86_read_value(bytes.data + offset, byte_width);
        if (byte_width == 1u &&
            ((row->flags & X86_FORM_SIGN_EXTENDED) != 0u ||
             row->value_kind == CTOOL_X86_FIELD_RELATIVE) &&
            (value & 0x80u) != 0u) {
            value |= 0xffffff00u;
        } else if (byte_width == 2u && row->value_kind == CTOOL_X86_FIELD_RELATIVE &&
                   (value & 0x8000u) != 0u) {
            value |= 0xffff0000u;
        }
        operand->kind = row->value_kind == CTOOL_X86_FIELD_RELATIVE ? CTOOL_X86_OPERAND_RELATIVE
                                                                    : CTOOL_X86_OPERAND_IMMEDIATE;
        operand->width_bits = row->operand_bits == 0u ? row->value_bits : row->operand_bits;
        operand->encoding_bits = row->value_bits;
        operand->as.value.kind = CTOOL_X86_VALUE_CONSTANT;
        operand->as.value.bits = value;
        operand->as.value.addend = 0;
        operand->as.value.reference = 0u;
        offset += byte_width;
        if (x86_add_field(&decoded->encoding, row->value_kind, CTOOL_X86_RELOC_NONE,
                          (ctool_u8)row->value_operand, field_offset, byte_width,
                          row->value_kind == CTOOL_X86_FIELD_RELATIVE ? byte_width : 0u, 0u,
                          (ctool_i32)value) != CTOOL_OK) {
            return X86_PARSE_INVALID;
        }
    }
    if (row->operand_count == 1u && (row->operand_classes[0] == X86_OC_FAR16_16 ||
                                     row->operand_classes[0] == X86_OC_FAR16_32)) {
        x86_parse_result_t far_result = x86_decode_far_pointer(
            bytes, start, &offset, row->operand_classes[0] == X86_OC_FAR16_16 ? 2u : 4u,
            &decoded->instruction.operands[0], &decoded->encoding);
        if (far_result != X86_PARSE_OK) {
            return far_result;
        }
    }
    if (offset - start > CTOOL_X86_MAX_INSTRUCTION_BYTES) {
        return X86_PARSE_INVALID;
    }
    decoded->encoding.form = form;
    decoded->encoding.size = (ctool_u8)(offset - start);
    for (operand_index = 0u; operand_index < (ctool_u32)decoded->encoding.size; operand_index++) {
        decoded->encoding.bytes[operand_index] = bytes.data[start + operand_index];
    }
    decoded->consumed = decoded->encoding.size;
    decoded->kind = CTOOL_X86_DECODE_KNOWN;
    return X86_PARSE_OK;
}

static void x86_copy_available(ctool_bytes_t bytes, ctool_u32 start,
                               ctool_x86_encoding_t *encoding) {
    ctool_u32 available = bytes.size - start;
    ctool_u32 index;
    if (available > CTOOL_X86_MAX_INSTRUCTION_BYTES) {
        available = CTOOL_X86_MAX_INSTRUCTION_BYTES;
    }
    encoding->size = (ctool_u8)available;
    for (index = 0u; index < available; index++) {
        encoding->bytes[index] = bytes.data[start + index];
    }
}

static ctool_bool x86_decode_clang_padding_nop(ctool_x86_mode_t mode, ctool_bytes_t bytes,
                                               ctool_u32 start, ctool_x86_decoded_t *decoded) {
    static const ctool_u8 tail[] = {0x2eu, 0x0fu, 0x1fu, 0x84u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u};
    ctool_u32 available;
    ctool_u32 prefix_count = 0u;
    ctool_u32 size;
    ctool_u32 index;
    ctool_x86_operand_t *operand;
    ctool_x86_field_t *field;
    if (mode != CTOOL_X86_MODE_32) {
        return CTOOL_FALSE;
    }
    available = bytes.size - start;
    while (prefix_count < available && prefix_count <= 6u &&
           bytes.data[start + prefix_count] == 0x66u) {
        prefix_count++;
    }
    if (prefix_count < 2u || prefix_count > 6u) {
        return CTOOL_FALSE;
    }
    size = prefix_count + (ctool_u32)sizeof(tail);
    if (available < size) {
        return CTOOL_FALSE;
    }
    for (index = 0u; index < (ctool_u32)sizeof(tail); index++) {
        if (bytes.data[start + prefix_count + index] != tail[index]) {
            return CTOOL_FALSE;
        }
    }

    decoded->kind = CTOOL_X86_DECODE_KNOWN;
    decoded->instruction.mnemonic = CTOOL_X86_MN_NOP;
    decoded->instruction.operand_bits = 16u;
    decoded->instruction.address_bits = 32u;
    decoded->instruction.operand_count = 1u;
    operand = &decoded->instruction.operands[0];
    operand->kind = CTOOL_X86_OPERAND_MEMORY;
    operand->width_bits = 16u;
    operand->as.memory.address_bits = 32u;
    operand->as.memory.segment.class_id = CTOOL_X86_REG_SEGMENT;
    operand->as.memory.segment.index = 1u;
    operand->as.memory.base.class_id = CTOOL_X86_REG_GPR32;
    operand->as.memory.base.index = 0u;
    operand->as.memory.index.class_id = CTOOL_X86_REG_GPR32;
    operand->as.memory.index.index = 0u;
    operand->as.memory.scale = 1u;
    operand->as.memory.displacement.kind = CTOOL_X86_VALUE_CONSTANT;
    operand->as.memory.displacement.bits = 0u;
    operand->as.memory.displacement.addend = 0;
    operand->as.memory.displacement.reference = 0u;
    operand->as.memory.displacement_bits = 32u;

    decoded->encoding.size = (ctool_u8)size;
    decoded->encoding.form = CTOOL_X86_FORM_AUTO;
    decoded->encoding.field_count = 1u;
    for (index = 0u; index < size; index++) {
        decoded->encoding.bytes[index] = bytes.data[start + index];
    }
    field = &decoded->encoding.fields[0];
    field->kind = CTOOL_X86_FIELD_DISPLACEMENT;
    field->relocation = CTOOL_X86_RELOC_NONE;
    field->operand_index = 0u;
    field->byte_offset = (ctool_u8)(prefix_count + 5u);
    field->byte_width = 4u;
    field->pc_bias = 0u;
    field->reference = 0u;
    field->encoded_addend = 0;
    decoded->consumed = (ctool_u8)size;
    return CTOOL_TRUE;
}

static ctool_status_t x86_decode_impl(ctool_job_t *job, const ctool_x86_decoder_t *decoder,
                                      ctool_x86_mode_t mode, ctool_bytes_t bytes, ctool_u32 address,
                                      ctool_x86_decoded_t *decoded_out) {
    x86_decoded_prefixes_t prefixes;
    ctool_u32 first = 0u;
    ctool_u32 end = x86_array_count_forms();
    ctool_u32 index;
    ctool_bool saw_truncated = CTOOL_FALSE;
    ctool_bool saw_invalid = CTOOL_FALSE;
    ctool_bool has_best = CTOOL_FALSE;
    ctool_bool best_is_alias = CTOOL_FALSE;
    ctool_x86_decoded_t best;
    if (decoded_out == (ctool_x86_decoded_t *)0) {
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    x86_zero_decoded(decoded_out);
    if (job == (ctool_job_t *)0 || x86_mode_mask(mode) == 0u ||
        (bytes.data == (const ctool_u8 *)0 && bytes.size != 0u) || address >= bytes.size) {
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    if (decoder != (const ctool_x86_decoder_t *)0 &&
        (decoder->magic != X86_DECODER_MAGIC || decoder->form_count != x86_array_count_forms() ||
         decoder->bucket_offsets == (const ctool_u32 *)0 ||
         decoder->forms == (const ctool_x86_form_t *)0 ||
         decoder->bucket_offsets[256] != decoder->entry_count)) {
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    if (x86_decode_clang_padding_nop(mode, bytes, address, decoded_out) == CTOOL_TRUE) {
        return CTOOL_OK;
    }
    prefixes = x86_decode_prefixes(bytes, address);
    if (prefixes.invalid == CTOOL_TRUE) {
        decoded_out->kind = CTOOL_X86_DECODE_INVALID;
        decoded_out->consumed = 1u;
        decoded_out->encoding.size = 1u;
        decoded_out->encoding.bytes[0] = bytes.data[address];
        return CTOOL_OK;
    }
    if (prefixes.opcode_offset >= bytes.size) {
        decoded_out->kind = CTOOL_X86_DECODE_TRUNCATED;
        decoded_out->consumed = 0u;
        x86_copy_available(bytes, address, &decoded_out->encoding);
        return CTOOL_OK;
    }
    if (decoder != (const ctool_x86_decoder_t *)0) {
        ctool_u8 opcode = bytes.data[prefixes.opcode_offset];
        first = decoder->bucket_offsets[opcode];
        end = decoder->bucket_offsets[(ctool_u32)opcode + 1u];
    }
    for (index = first; index < end; index++) {
        ctool_x86_decoded_t candidate;
        x86_parse_result_t result;
        ctool_u32 form_index =
            decoder == (const ctool_x86_decoder_t *)0 ? index : decoder->forms[index] - 1u;
        if ((x86_forms[form_index].modes & x86_mode_mask(mode)) == 0u) {
            continue;
        }
        result = x86_decode_row(bytes, address, mode, &prefixes, &x86_forms[form_index],
                                form_index + 1u, &candidate);
        if (result == X86_PARSE_OK) {
            ctool_bool candidate_is_alias =
                (x86_forms[form_index].flags & X86_FORM_DECODE_ALIAS) != 0u ? CTOOL_TRUE
                                                                            : CTOOL_FALSE;
            if (has_best == CTOOL_FALSE || candidate.encoding.size > best.encoding.size ||
                (candidate.encoding.size == best.encoding.size && best_is_alias == CTOOL_TRUE &&
                 candidate_is_alias == CTOOL_FALSE)) {
                best = candidate;
                best_is_alias = candidate_is_alias;
                has_best = CTOOL_TRUE;
            }
        }
        if (result == X86_PARSE_TRUNCATED) {
            saw_truncated = CTOOL_TRUE;
        } else if (result == X86_PARSE_INVALID) {
            saw_invalid = CTOOL_TRUE;
        }
    }
    if (has_best == CTOOL_TRUE) {
        *decoded_out = best;
        return CTOOL_OK;
    }
    if (saw_truncated == CTOOL_TRUE) {
        decoded_out->kind = CTOOL_X86_DECODE_TRUNCATED;
        decoded_out->consumed = 0u;
        x86_copy_available(bytes, address, &decoded_out->encoding);
        return CTOOL_OK;
    }
    if (saw_invalid == CTOOL_TRUE) {
        decoded_out->kind = CTOOL_X86_DECODE_INVALID;
        decoded_out->consumed = 1u;
        decoded_out->encoding.size = 1u;
        decoded_out->encoding.bytes[0] = bytes.data[address];
        return CTOOL_OK;
    }
    decoded_out->kind = CTOOL_X86_DECODE_UNKNOWN;
    decoded_out->consumed = 1u;
    decoded_out->encoding.size = 1u;
    decoded_out->encoding.bytes[0] = bytes.data[address];
    return CTOOL_OK;
}

ctool_status_t ctool_x86_decode(ctool_job_t *job, ctool_x86_mode_t mode, ctool_bytes_t bytes,
                                ctool_u32 address, ctool_x86_decoded_t *decoded_out) {
    return x86_decode_impl(job, (const ctool_x86_decoder_t *)0, mode, bytes, address, decoded_out);
}

ctool_status_t ctool_x86_decode_indexed(ctool_job_t *job, const ctool_x86_decoder_t *decoder,
                                        ctool_x86_mode_t mode, ctool_bytes_t bytes,
                                        ctool_u32 address, ctool_x86_decoded_t *decoded_out) {
    if (decoder == (const ctool_x86_decoder_t *)0) {
        if (decoded_out != (ctool_x86_decoded_t *)0) {
            x86_zero_decoded(decoded_out);
        }
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    return x86_decode_impl(job, decoder, mode, bytes, address, decoded_out);
}

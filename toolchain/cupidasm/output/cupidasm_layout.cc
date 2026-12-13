/**
 * @file cupidasm_layout.cc
 * @brief Lay out CupidASM sections and encode their instructions.
 *
 * Resolves addresses and operand widths and shrinks branches when the
 * resolved target fits the short encoding.
 */

#include "cupidasm_internal.h"

static ctool_u16 asm_register_width(ctool_x86_reg_t reg) {
    if (reg.class_id == CTOOL_X86_REG_GPR8) {
        return 8u;
    }
    if (reg.class_id == CTOOL_X86_REG_GPR16 || reg.class_id == CTOOL_X86_REG_SEGMENT) {
        return 16u;
    }
    if (reg.class_id == CTOOL_X86_REG_GPR32 || reg.class_id == CTOOL_X86_REG_CONTROL ||
        reg.class_id == CTOOL_X86_REG_DEBUG) {
        return 32u;
    }
    if (reg.class_id == CTOOL_X86_REG_X87) {
        return 80u;
    }
    if (reg.class_id == CTOOL_X86_REG_MMX) {
        return 64u;
    }
    if (reg.class_id == CTOOL_X86_REG_XMM) {
        return 128u;
    }
    return 0u;
}

static ctool_u16 asm_default_memory_width(ctool_x86_mnemonic_t mnemonic, ctool_x86_mode_t mode) {
    switch (mnemonic) {
        case CTOOL_X86_MN_LDMXCSR:
        case CTOOL_X86_MN_STMXCSR:
        case CTOOL_X86_MN_MOVSS:
        case CTOOL_X86_MN_ADDSS:
        case CTOOL_X86_MN_SUBSS:
        case CTOOL_X86_MN_MULSS:
        case CTOOL_X86_MN_DIVSS:
        case CTOOL_X86_MN_MINSS:
        case CTOOL_X86_MN_MAXSS:
        case CTOOL_X86_MN_SQRTSS:
        case CTOOL_X86_MN_UCOMISS:
        case CTOOL_X86_MN_FLD:
        case CTOOL_X86_MN_FST:
        case CTOOL_X86_MN_FSTP:
            return 32u;
        case CTOOL_X86_MN_MOVUPS:
        case CTOOL_X86_MN_MOVAPS:
        case CTOOL_X86_MN_MOVUPD:
        case CTOOL_X86_MN_MOVAPD:
        case CTOOL_X86_MN_ADDPS:
        case CTOOL_X86_MN_ADDPD:
        case CTOOL_X86_MN_SUBPS:
        case CTOOL_X86_MN_SUBPD:
        case CTOOL_X86_MN_MULPS:
        case CTOOL_X86_MN_MULPD:
        case CTOOL_X86_MN_DIVPS:
        case CTOOL_X86_MN_DIVPD:
        case CTOOL_X86_MN_MINPS:
        case CTOOL_X86_MN_MINPD:
        case CTOOL_X86_MN_MAXPS:
        case CTOOL_X86_MN_MAXPD:
            return 128u;
        case CTOOL_X86_MN_ADC:
        case CTOOL_X86_MN_ADD:
        case CTOOL_X86_MN_AND:
        case CTOOL_X86_MN_CMP:
        case CTOOL_X86_MN_DEC:
        case CTOOL_X86_MN_INC:
        case CTOOL_X86_MN_MOV:
        case CTOOL_X86_MN_NEG:
        case CTOOL_X86_MN_NOP:
        case CTOOL_X86_MN_NOT:
        case CTOOL_X86_MN_OR:
        case CTOOL_X86_MN_POP:
        case CTOOL_X86_MN_PUSH:
        case CTOOL_X86_MN_RCL:
        case CTOOL_X86_MN_RCR:
        case CTOOL_X86_MN_ROL:
        case CTOOL_X86_MN_ROR:
        case CTOOL_X86_MN_SAR:
        case CTOOL_X86_MN_SBB:
        case CTOOL_X86_MN_SHL:
        case CTOOL_X86_MN_SHR:
        case CTOOL_X86_MN_SUB:
        case CTOOL_X86_MN_TEST:
        case CTOOL_X86_MN_XOR:
            return (ctool_u16)mode;
        default:
            return 0u;
    }
}

ctool_bool asm_mnemonic_is_direct_branch(ctool_x86_mnemonic_t mnemonic) {
    switch (mnemonic) {
        case CTOOL_X86_MN_CALL:
        case CTOOL_X86_MN_JA:
        case CTOOL_X86_MN_JAE:
        case CTOOL_X86_MN_JB:
        case CTOOL_X86_MN_JBE:
        case CTOOL_X86_MN_JE:
        case CTOOL_X86_MN_JG:
        case CTOOL_X86_MN_JGE:
        case CTOOL_X86_MN_JL:
        case CTOOL_X86_MN_JLE:
        case CTOOL_X86_MN_JMP:
        case CTOOL_X86_MN_JNE:
        case CTOOL_X86_MN_JNO:
        case CTOOL_X86_MN_JNP:
        case CTOOL_X86_MN_JNS:
        case CTOOL_X86_MN_JO:
        case CTOOL_X86_MN_JP:
        case CTOOL_X86_MN_JS:
            return CTOOL_TRUE;
        default:
            return CTOOL_FALSE;
    }
}

ctool_status_t asm_expression_raw_value(asm_context_t *context, const asm_expr_t *expression,
                                               ctool_u32 current_offset, ctool_u32 *value_out) {
    ctool_u64 value;
    ctool_status_t status =
        asm_evaluate_expression(context, expression, current_offset, CTOOL_TRUE, &value);
    if (status == CTOOL_OK) {
        *value_out = (ctool_u32)value;
    }
    return status;
}

static ctool_status_t asm_linear_merge(asm_context_t *context, asm_linear_expression_t *left,
                                       asm_linear_expression_t right, ctool_bool subtract,
                                       const asm_expr_t *expression) {
    asm_symbol_t *positive = subtract == CTOOL_TRUE ? right.negative : right.positive;
    asm_symbol_t *negative = subtract == CTOOL_TRUE ? right.positive : right.negative;
    if (positive != (asm_symbol_t *)0) {
        if (left->positive != (asm_symbol_t *)0) {
            asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_NON_RELOCATABLE_EXPRESSION,
                     expression->line, expression->column,
                     "expression contains more than one positive symbol");
            return CTOOL_ERR_INPUT;
        }
        left->positive = positive;
    }
    if (negative != (asm_symbol_t *)0) {
        if (left->negative != (asm_symbol_t *)0) {
            asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_NON_RELOCATABLE_EXPRESSION,
                     expression->line, expression->column,
                     "expression contains more than one negative symbol");
            return CTOOL_ERR_INPUT;
        }
        left->negative = negative;
    }
    if (subtract == CTOOL_TRUE) {
        left->constant -= right.constant;
    } else {
        if (left->constant > ASM_U64_MAX - right.constant) {
            asm_fail(context, CTOOL_ERR_OVERFLOW, CTOOL_ASM_DIAG_EXPRESSION_OVERFLOW,
                     expression->line, expression->column, "expression addition overflows");
            return CTOOL_ERR_OVERFLOW;
        }
        left->constant += right.constant;
    }
    return CTOOL_OK;
}

ctool_status_t asm_linearize_expression(asm_context_t *context, const asm_expr_t *expression,
                                               ctool_u32 current_offset,
                                               asm_linear_expression_t *linear_out) {
    asm_linear_expression_t result;
    ctool_status_t status = CTOOL_OK;
    result.positive = (asm_symbol_t *)0;
    result.negative = (asm_symbol_t *)0;
    result.constant = 0ull;
    if (expression->kind == ASM_EXPR_LITERAL) {
        result.constant = expression->as.literal;
    } else if (expression->kind == ASM_EXPR_CURRENT) {
        result.constant = (ctool_u64)current_offset;
    } else if (expression->kind == ASM_EXPR_SECTION_BASE) {
        result.constant = 0ull;
    } else if (expression->kind == ASM_EXPR_SYMBOL) {
        asm_symbol_t *symbol = expression->as.symbol;
        if (symbol->declared == CTOOL_TRUE &&
            (symbol->kind == ASM_SYMBOL_CONSTANT ||
             (symbol->kind == ASM_SYMBOL_ABSOLUTE &&
              context->request->artifact != CTOOL_ASM_ARTIFACT_ELF32_REL))) {
            status = asm_evaluate_symbol(context, expression, current_offset, CTOOL_TRUE,
                                         &result.constant);
        } else {
            if (symbol->declared == CTOOL_FALSE && symbol->external == CTOOL_FALSE &&
                context->request->allow_implicit_externs == CTOOL_FALSE) {
                asm_fail(context, CTOOL_ERR_NOT_FOUND, CTOOL_ASM_DIAG_UNDEFINED_SYMBOL,
                         expression->line, expression->column, "undefined Cupid ASM symbol");
                return CTOOL_ERR_NOT_FOUND;
            }
            result.positive = symbol;
        }
    } else if (expression->kind == ASM_EXPR_UNARY) {
        status = asm_linearize_expression(context, expression->as.unary.operand, current_offset,
                                          &result);
        if (status == CTOOL_OK && expression->as.unary.op == ASM_EXPR_OP_NEGATIVE) {
            asm_symbol_t *swap = result.positive;
            result.positive = result.negative;
            result.negative = swap;
            result.constant = 0ull - result.constant;
        } else if (status == CTOOL_OK && expression->as.unary.op == ASM_EXPR_OP_COMPLEMENT) {
            if (result.positive != (asm_symbol_t *)0 || result.negative != (asm_symbol_t *)0) {
                asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_NON_RELOCATABLE_EXPRESSION,
                         expression->line, expression->column,
                         "cannot complement a relocatable expression");
                return CTOOL_ERR_INPUT;
            }
            result.constant = ~result.constant;
        }
    } else {
        asm_linear_expression_t right;
        status =
            asm_linearize_expression(context, expression->as.binary.left, current_offset, &result);
        if (status == CTOOL_OK) {
            status = asm_linearize_expression(context, expression->as.binary.right, current_offset,
                                              &right);
        }
        if (status == CTOOL_OK && (expression->as.binary.op == ASM_EXPR_OP_ADD ||
                                   expression->as.binary.op == ASM_EXPR_OP_SUBTRACT)) {
            status = asm_linear_merge(context, &result, right,
                                      expression->as.binary.op == ASM_EXPR_OP_SUBTRACT, expression);
        } else if (status == CTOOL_OK) {
            if (result.positive != (asm_symbol_t *)0 || result.negative != (asm_symbol_t *)0 ||
                right.positive != (asm_symbol_t *)0 || right.negative != (asm_symbol_t *)0) {
                asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_NON_RELOCATABLE_EXPRESSION,
                         expression->line, expression->column,
                         "operator cannot be applied to relocatable symbols");
                return CTOOL_ERR_INPUT;
            }
            if (expression->as.binary.op == ASM_EXPR_OP_MULTIPLY) {
                if (right.constant != 0ull && result.constant > ASM_U64_MAX / right.constant) {
                    status = CTOOL_ERR_OVERFLOW;
                } else {
                    result.constant *= right.constant;
                }
            } else if (expression->as.binary.op == ASM_EXPR_OP_SHIFT_LEFT) {
                if (right.constant >= 64ull ||
                    result.constant > (ASM_U64_MAX >> (ctool_u32)right.constant)) {
                    status = CTOOL_ERR_OVERFLOW;
                } else {
                    result.constant <<= (ctool_u32)right.constant;
                }
            } else if (expression->as.binary.op == ASM_EXPR_OP_SHIFT_RIGHT) {
                if (right.constant >= 64ull) {
                    status = CTOOL_ERR_OVERFLOW;
                } else {
                    result.constant >>= (ctool_u32)right.constant;
                }
            }
            if (status == CTOOL_ERR_OVERFLOW) {
                asm_fail(context, status, CTOOL_ASM_DIAG_EXPRESSION_OVERFLOW, expression->line,
                         expression->column, "Cupid ASM expression arithmetic overflows");
            }
        }
    }
    if (status != CTOOL_OK) {
        return status;
    }
    if (result.positive != (asm_symbol_t *)0 && result.negative != (asm_symbol_t *)0 &&
        result.positive->declared == CTOOL_TRUE && result.negative->declared == CTOOL_TRUE &&
        result.positive->kind == ASM_SYMBOL_LABEL && result.negative->kind == ASM_SYMBOL_LABEL &&
        result.positive->section == result.negative->section) {
        ctool_u64 difference = result.positive->value - result.negative->value;
        if (result.constant > ASM_U64_MAX - difference) {
            asm_fail(context, CTOOL_ERR_OVERFLOW, CTOOL_ASM_DIAG_EXPRESSION_OVERFLOW,
                     expression->line, expression->column, "label-difference expression overflows");
            return CTOOL_ERR_OVERFLOW;
        }
        result.constant += difference;
        result.positive = (asm_symbol_t *)0;
        result.negative = (asm_symbol_t *)0;
    }
    *linear_out = result;
    return CTOOL_OK;
}

ctool_i32 asm_i32_from_bits(ctool_u32 bits) {
    if (bits <= 0x7fffffffu) {
        return (ctool_i32)bits;
    }
    return -1 - (ctool_i32)(0xffffffffu - bits);
}

static ctool_status_t asm_object_value(asm_context_t *context, const asm_expr_t *expression,
                                       const asm_statement_t *statement, ctool_bool pc_relative,
                                       ctool_x86_value_t *value_out) {
    asm_linear_expression_t linear;
    ctool_status_t status =
        asm_linearize_expression(context, expression, statement->offset, &linear);
    if (status != CTOOL_OK) {
        return status;
    }
    if (linear.negative != (asm_symbol_t *)0) {
        asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_NON_RELOCATABLE_EXPRESSION,
                 expression->line, expression->column,
                 "expression has an unresolved negative symbol");
        return CTOOL_ERR_INPUT;
    }
    if (linear.positive != (asm_symbol_t *)0 && pc_relative == CTOOL_TRUE &&
        linear.positive->declared == CTOOL_TRUE && linear.positive->kind == ASM_SYMBOL_LABEL &&
        linear.positive->section == statement->section) {
        ctool_u32 place = statement->offset + statement->size;
        value_out->kind = CTOOL_X86_VALUE_CONSTANT;
        value_out->bits = (ctool_u32)(linear.positive->value + linear.constant - (ctool_u64)place);
        value_out->addend = 0;
        value_out->reference = 0u;
        return CTOOL_OK;
    }
    if (linear.positive == (asm_symbol_t *)0) {
        value_out->kind = CTOOL_X86_VALUE_CONSTANT;
        value_out->bits = (ctool_u32)linear.constant;
        value_out->addend = 0;
        value_out->reference = 0u;
    } else {
        value_out->kind = CTOOL_X86_VALUE_REFERENCE;
        value_out->bits = 0u;
        value_out->addend = asm_i32_from_bits((ctool_u32)linear.constant);
        value_out->reference = linear.positive->object_index;
    }
    return CTOOL_OK;
}

static ctool_status_t asm_fixed_value(asm_context_t *context, const asm_expr_t *expression,
                                      const asm_statement_t *statement, ctool_bool pc_relative,
                                      ctool_x86_value_t *value_out) {
    asm_linear_expression_t linear;
    ctool_u64 value;
    ctool_status_t status =
        asm_linearize_expression(context, expression, statement->offset, &linear);
    if (status != CTOOL_OK) {
        return status;
    }
    if (linear.negative != (asm_symbol_t *)0) {
        asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_NON_RELOCATABLE_EXPRESSION,
                 expression->line, expression->column,
                 "fixed image expression has an unresolved negative symbol");
        return CTOOL_ERR_INPUT;
    }
    value = linear.constant;
    if (linear.positive != (asm_symbol_t *)0) {
        if (linear.positive->declared == CTOOL_FALSE || linear.positive->kind != ASM_SYMBOL_LABEL ||
            linear.positive->section == (asm_section_t *)0) {
            asm_fail(context, CTOOL_ERR_NOT_FOUND, CTOOL_ASM_DIAG_UNDEFINED_SYMBOL,
                     expression->line, expression->column,
                     "fixed image contains an unresolved symbol");
            return CTOOL_ERR_NOT_FOUND;
        }
        if (linear.constant > ASM_U64_MAX - (ctool_u64)linear.positive->section->load_address ||
            linear.constant + (ctool_u64)linear.positive->section->load_address >
                ASM_U64_MAX - linear.positive->value) {
            asm_fail(context, CTOOL_ERR_OVERFLOW, CTOOL_ASM_DIAG_EXPRESSION_OVERFLOW,
                     expression->line, expression->column, "fixed image expression overflows");
            return CTOOL_ERR_OVERFLOW;
        }
        value += (ctool_u64)linear.positive->section->load_address + linear.positive->value;
    }
    if (pc_relative == CTOOL_TRUE) {
        ctool_u64 place = (ctool_u64)statement->section->load_address +
                          (ctool_u64)statement->offset + (ctool_u64)statement->size;
        value -= place;
    }
    value_out->kind = CTOOL_X86_VALUE_CONSTANT;
    value_out->bits = (ctool_u32)value;
    value_out->addend = 0;
    value_out->reference = 0u;
    return CTOOL_OK;
}

ctool_status_t asm_encode_statement(asm_context_t *context, asm_statement_t *statement,
                                           ctool_bool final, ctool_x86_encoding_t *encoding) {
    ctool_x86_instruction_t instruction;
    ctool_u32 operand_index;
    ctool_u16 operand_bits = 0u;
    instruction.mnemonic = statement->as.instruction.mnemonic;
    instruction.operand_bits = 0u;
    instruction.address_bits = statement->as.instruction.address_bits != 0u
                                   ? statement->as.instruction.address_bits
                                   : (ctool_u16)statement->mode;
    instruction.prefixes = statement->as.instruction.prefixes;
    instruction.operand_count = statement->as.instruction.operand_count;
    for (operand_index = 0u; operand_index < CTOOL_X86_MAX_OPERANDS; operand_index++) {
        ctool_x86_operand_t *target = &instruction.operands[operand_index];
        target->kind = CTOOL_X86_OPERAND_NONE;
        target->width_bits = 0u;
        target->encoding_bits = 0u;
        target->as.value.kind = CTOOL_X86_VALUE_CONSTANT;
        target->as.value.bits = 0u;
        target->as.value.addend = 0;
        target->as.value.reference = 0u;
    }
    for (operand_index = 0u; operand_index < (ctool_u32)instruction.operand_count;
         operand_index++) {
        const asm_operand_t *source = &statement->as.instruction.operands[operand_index];
        ctool_x86_operand_t *target = &instruction.operands[operand_index];
        if (source->kind == ASM_OPERAND_REGISTER) {
            target->kind = CTOOL_X86_OPERAND_REGISTER;
            target->width_bits = asm_register_width(source->reg);
            target->as.reg = source->reg;
            if (target->width_bits > operand_bits && target->width_bits <= 32u) {
                operand_bits = target->width_bits;
            }
        } else if (source->kind == ASM_OPERAND_MEMORY) {
            ctool_u64 wide_value = 0ull;
            ctool_status_t status = CTOOL_OK;
            target->kind = CTOOL_X86_OPERAND_MEMORY;
            target->width_bits = source->width_bits != 0u ? source->width_bits : operand_bits;
            if (target->width_bits > operand_bits && target->width_bits <= 32u) {
                operand_bits = target->width_bits;
            }
            target->as.memory.address_bits =
                source->address_bits != 0u ? source->address_bits : instruction.address_bits;
            target->as.memory.segment = source->segment;
            target->as.memory.base = source->base;
            target->as.memory.index = source->index;
            target->as.memory.scale = source->scale;
            target->as.memory.displacement.kind = CTOOL_X86_VALUE_CONSTANT;
            target->as.memory.displacement.bits = 0u;
            target->as.memory.displacement.addend = 0;
            target->as.memory.displacement.reference = 0u;
            target->as.memory.displacement_bits =
                source->base.class_id == CTOOL_X86_REG_NONE &&
                        source->index.class_id == CTOOL_X86_REG_NONE
                    ? target->as.memory.address_bits
                    : 0u;
            if (source->expression == (asm_expr_t *)0) {
                status = CTOOL_OK;
            } else if (final == CTOOL_TRUE &&
                       context->request->artifact == CTOOL_ASM_ARTIFACT_ELF32_REL) {
                status = asm_object_value(context, source->expression, statement, CTOOL_FALSE,
                                          &target->as.memory.displacement);
            } else if (final == CTOOL_TRUE &&
                       context->request->artifact == CTOOL_ASM_ARTIFACT_FIXED_IMAGE) {
                status = asm_fixed_value(context, source->expression, statement, CTOOL_FALSE,
                                         &target->as.memory.displacement);
            } else {
                status = asm_evaluate_expression(context, source->expression, statement->offset,
                                                 final, &wide_value);
                if (status == CTOOL_OK) {
                    target->as.memory.displacement.bits = (ctool_u32)wide_value;
                } else if (final == CTOOL_FALSE && status == CTOOL_ERR_NOT_FOUND) {
                    if (context->request->artifact == CTOOL_ASM_ARTIFACT_ELF32_REL) {
                        target->as.memory.displacement.kind = CTOOL_X86_VALUE_REFERENCE;
                        target->as.memory.displacement.reference = 1u;
                        target->as.memory.displacement_bits = 32u;
                    }
                    status = CTOOL_OK;
                }
            }
            if (status != CTOOL_OK) {
                return status;
            }
        } else if (source->kind == ASM_OPERAND_FAR_POINTER) {
            ctool_status_t status = CTOOL_OK;
            ctool_u64 offset = 0ull;
            ctool_u64 segment = 0ull;
            target->kind = CTOOL_X86_OPERAND_FAR_POINTER;
            target->width_bits =
                source->width_bits != 0u ? source->width_bits : (ctool_u16)statement->mode;
            if (target->width_bits <= 32u) {
                operand_bits = target->width_bits;
            }
            target->as.far_pointer.offset.kind = CTOOL_X86_VALUE_CONSTANT;
            target->as.far_pointer.offset.bits = 0u;
            target->as.far_pointer.offset.addend = 0;
            target->as.far_pointer.offset.reference = 0u;
            target->as.far_pointer.segment.kind = CTOOL_X86_VALUE_CONSTANT;
            target->as.far_pointer.segment.bits = 0u;
            target->as.far_pointer.segment.addend = 0;
            target->as.far_pointer.segment.reference = 0u;
            if (final == CTOOL_TRUE && context->request->artifact == CTOOL_ASM_ARTIFACT_ELF32_REL) {
                status = asm_object_value(context, source->second_expression, statement,
                                          CTOOL_FALSE, &target->as.far_pointer.offset);
                if (status == CTOOL_OK) {
                    status = asm_object_value(context, source->expression, statement, CTOOL_FALSE,
                                              &target->as.far_pointer.segment);
                }
            } else if (final == CTOOL_TRUE &&
                       context->request->artifact == CTOOL_ASM_ARTIFACT_FIXED_IMAGE) {
                status = asm_fixed_value(context, source->second_expression, statement, CTOOL_FALSE,
                                         &target->as.far_pointer.offset);
                if (status == CTOOL_OK) {
                    status = asm_fixed_value(context, source->expression, statement, CTOOL_FALSE,
                                             &target->as.far_pointer.segment);
                }
            } else {
                status = asm_evaluate_expression(context, source->second_expression,
                                                 statement->offset, final, &offset);
                if (status == CTOOL_OK) {
                    status = asm_evaluate_expression(context, source->expression, statement->offset,
                                                     final, &segment);
                }
                if (status == CTOOL_OK) {
                    target->as.far_pointer.offset.bits = (ctool_u32)offset;
                    target->as.far_pointer.segment.bits = (ctool_u32)segment;
                } else if (final == CTOOL_FALSE && status == CTOOL_ERR_NOT_FOUND) {
                    target->as.far_pointer.offset.kind = CTOOL_X86_VALUE_REFERENCE;
                    target->as.far_pointer.offset.reference = 1u;
                    target->as.far_pointer.segment.bits = (ctool_u32)segment;
                    status = CTOOL_OK;
                }
            }
            if (status != CTOOL_OK) {
                return status;
            }
        } else {
            ctool_u32 value = 0u;
            ctool_bool branch = operand_index == 0u &&
                                asm_mnemonic_is_direct_branch(instruction.mnemonic) == CTOOL_TRUE;
            target->kind =
                branch == CTOOL_TRUE ? CTOOL_X86_OPERAND_RELATIVE : CTOOL_X86_OPERAND_IMMEDIATE;
            target->width_bits = operand_bits;
            if (source->width_bits != 0u) {
                target->encoding_bits = source->width_bits;
            }
            target->as.value.kind = CTOOL_X86_VALUE_CONSTANT;
            if (branch == CTOOL_TRUE) {
                if (instruction.mnemonic != CTOOL_X86_MN_CALL) {
                    target->encoding_bits = statement->as.instruction.branch_bits != 0u
                                                ? statement->as.instruction.branch_bits
                                                : 8u;
                } else {
                    target->encoding_bits = (ctool_u16)statement->mode;
                }
                if (final == CTOOL_TRUE &&
                    context->request->artifact == CTOOL_ASM_ARTIFACT_ELF32_REL) {
                    ctool_status_t status = asm_object_value(context, source->expression, statement,
                                                             CTOOL_TRUE, &target->as.value);
                    if (status != CTOOL_OK) {
                        return status;
                    }
                } else if (final == CTOOL_TRUE &&
                           context->request->artifact == CTOOL_ASM_ARTIFACT_FIXED_IMAGE) {
                    ctool_status_t status = asm_fixed_value(context, source->expression, statement,
                                                            CTOOL_TRUE, &target->as.value);
                    if (status != CTOOL_OK) {
                        return status;
                    }
                } else if (final == CTOOL_TRUE) {
                    ctool_status_t status = asm_expression_raw_value(context, source->expression,
                                                                     statement->offset, &value);
                    ctool_u32 place;
                    if (status != CTOOL_OK) {
                        return status;
                    }
                    if (context->origin > ASM_U32_MAX - statement->offset ||
                        context->origin + statement->offset > ASM_U32_MAX - statement->size) {
                        return CTOOL_ERR_OVERFLOW;
                    }
                    place = context->origin + statement->offset + statement->size;
                    value -= place;
                    target->as.value.bits = value;
                } else if (instruction.mnemonic == CTOOL_X86_MN_CALL) {
                    target->as.value.kind = CTOOL_X86_VALUE_REFERENCE;
                    target->as.value.reference = 1u;
                }
            } else {
                if (final == CTOOL_TRUE &&
                    context->request->artifact == CTOOL_ASM_ARTIFACT_ELF32_REL) {
                    ctool_status_t status = asm_object_value(context, source->expression, statement,
                                                             CTOOL_FALSE, &target->as.value);
                    if (status != CTOOL_OK) {
                        return status;
                    }
                } else if (final == CTOOL_TRUE &&
                           context->request->artifact == CTOOL_ASM_ARTIFACT_FIXED_IMAGE) {
                    ctool_status_t status = asm_fixed_value(context, source->expression, statement,
                                                            CTOOL_FALSE, &target->as.value);
                    if (status != CTOOL_OK) {
                        return status;
                    }
                } else if (final == CTOOL_FALSE &&
                           context->request->artifact != CTOOL_ASM_ARTIFACT_RAW) {
                    asm_linear_expression_t linear;
                    ctool_status_t status = asm_linearize_expression(context, source->expression,
                                                                     statement->offset, &linear);
                    if (status != CTOOL_OK) {
                        return status;
                    }
                    if (linear.negative != (asm_symbol_t *)0) {
                        return CTOOL_ERR_INPUT;
                    }
                    if (linear.positive != (asm_symbol_t *)0) {
                        target->as.value.kind = CTOOL_X86_VALUE_REFERENCE;
                        target->as.value.reference = 1u;
                        target->as.value.addend = asm_i32_from_bits((ctool_u32)linear.constant);
                        target->encoding_bits =
                            operand_bits != 0u ? operand_bits : (ctool_u16)statement->mode;
                    } else {
                        target->as.value.bits = (ctool_u32)linear.constant;
                    }
                } else {
                    ctool_u64 wide_value;
                    ctool_status_t status = asm_evaluate_expression(
                        context, source->expression, statement->offset, final, &wide_value);
                    if (status == CTOOL_OK) {
                        value = (ctool_u32)wide_value;
                        target->as.value.bits = value;
                    } else if (final == CTOOL_FALSE && status == CTOOL_ERR_NOT_FOUND) {
                        if (context->request->artifact == CTOOL_ASM_ARTIFACT_ELF32_REL) {
                            target->as.value.kind = CTOOL_X86_VALUE_REFERENCE;
                            target->as.value.reference = 1u;
                            target->encoding_bits =
                                operand_bits != 0u ? operand_bits : (ctool_u16)statement->mode;
                        }
                        status = CTOOL_OK;
                    } else {
                        return status;
                    }
                }
            }
        }
    }
    instruction.operand_bits = operand_bits;
    for (operand_index = 0u; operand_index < (ctool_u32)instruction.operand_count;
         operand_index++) {
        ctool_x86_operand_t *operand = &instruction.operands[operand_index];
        if (operand->kind == CTOOL_X86_OPERAND_MEMORY && operand->width_bits == 0u) {
            ctool_u16 default_width =
                asm_default_memory_width(instruction.mnemonic, statement->mode);
            if (instruction.mnemonic == CTOOL_X86_MN_LGDT ||
                instruction.mnemonic == CTOOL_X86_MN_LIDT ||
                instruction.mnemonic == CTOOL_X86_MN_SGDT ||
                instruction.mnemonic == CTOOL_X86_MN_SIDT) {
                operand->width_bits = 48u;
            } else if (operand_bits != 0u) {
                operand->width_bits = operand_bits;
            } else if (default_width != 0u) {
                operand->width_bits = default_width;
                if (operand_bits == 0u && default_width <= 32u) {
                    operand_bits = default_width;
                }
            }
        }
    }
    instruction.operand_bits = operand_bits;
    return ctool_x86_encode(context->job, statement->mode, &instruction, CTOOL_X86_FORM_AUTO,
                            encoding);
}

static ctool_status_t asm_layout_pass(asm_context_t *context) {
    asm_statement_t *statement = context->statements;
    asm_section_t *section = context->sections;
    asm_symbol_t *symbol = context->symbols;
    while (symbol != (asm_symbol_t *)0) {
        if (symbol->kind == ASM_SYMBOL_LABEL ||
            (symbol->kind == ASM_SYMBOL_ABSOLUTE && symbol->definition != (asm_expr_t *)0)) {
            symbol->resolved = CTOOL_FALSE;
        }
        symbol = symbol->next;
    }
    while (section != (asm_section_t *)0) {
        section->size = 0u;
        section = section->next;
    }
    while (statement != (asm_statement_t *)0) {
        ctool_u32 offset = statement->section->size;
        context->active_path = statement->path;
        statement->offset = offset;
        if (statement->kind == ASM_STATEMENT_LABEL) {
            statement->as.label->value = (ctool_u64)offset;
            statement->as.label->resolved = CTOOL_TRUE;
            statement->size = 0u;
        } else if (statement->kind == ASM_STATEMENT_EQU) {
            statement->as.equ->definition_offset = offset;
            statement->size = 0u;
        } else if (statement->kind == ASM_STATEMENT_DATA) {
            ctool_u64 repeat = 1ull;
            ctool_u64 size;
            ctool_status_t status = CTOOL_OK;
            if (statement->as.data.repeat != (asm_expr_t *)0) {
                status = asm_evaluate_expression(context, statement->as.data.repeat, offset,
                                                 CTOOL_TRUE, &repeat);
            }
            if (status != CTOOL_OK || repeat > (ctool_u64)ASM_U32_MAX) {
                if (status == CTOOL_OK) {
                    asm_fail(context, CTOOL_ERR_OVERFLOW, CTOOL_ASM_DIAG_LAYOUT, statement->line,
                             statement->column, "TIMES repeat count exceeds 32-bit range");
                }
                return status == CTOOL_OK ? CTOOL_ERR_OVERFLOW : status;
            }
            size = repeat * (ctool_u64)statement->as.data.value_count;
            if (statement->as.data.value_count != 0u &&
                size / (ctool_u64)statement->as.data.value_count != repeat) {
                asm_fail(context, CTOOL_ERR_OVERFLOW, CTOOL_ASM_DIAG_LAYOUT, statement->line,
                         statement->column, "repeated data count overflows");
                return CTOOL_ERR_OVERFLOW;
            }
            if (size > (ctool_u64)ASM_U32_MAX / (ctool_u64)statement->as.data.width) {
                asm_fail(context, CTOOL_ERR_OVERFLOW, CTOOL_ASM_DIAG_LAYOUT, statement->line,
                         statement->column, "repeated data exceeds 32-bit layout range");
                return CTOOL_ERR_OVERFLOW;
            }
            statement->as.data.repeat_count = (ctool_u32)repeat;
            statement->size = (ctool_u32)(size * (ctool_u64)statement->as.data.width);
        } else if (statement->kind == ASM_STATEMENT_ALIGNMENT) {
            ctool_u64 boundary;
            ctool_u64 fill = 0ull;
            ctool_u32 current = offset;
            ctool_u32 aligned;
            ctool_status_t status = asm_evaluate_expression(
                context, statement->as.alignment.boundary, offset, CTOOL_TRUE, &boundary);
            if (status != CTOOL_OK) {
                return status;
            }
            if (boundary > (ctool_u64)ASM_U32_MAX) {
                asm_fail(context, CTOOL_ERR_OVERFLOW, CTOOL_ASM_DIAG_LAYOUT, statement->line,
                         statement->column, "ALIGN boundary exceeds the 32-bit layout range");
                return CTOOL_ERR_OVERFLOW;
            }
            if (boundary == 0ull || (((ctool_u32)boundary & ((ctool_u32)boundary - 1u)) != 0u)) {
                asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_LAYOUT, statement->line,
                         statement->column, "ALIGN boundary must be a nonzero power of two");
                return CTOOL_ERR_INPUT;
            }
            if (statement->as.alignment.fill != (asm_expr_t *)0) {
                status = asm_evaluate_expression(context, statement->as.alignment.fill, offset,
                                                 CTOOL_TRUE, &fill);
                if (status != CTOOL_OK) {
                    return status;
                }
            }
            if (fill > 0xffull) {
                asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_LAYOUT, statement->line,
                         statement->column, "ALIGN fill must fit in one byte");
                return CTOOL_ERR_INPUT;
            }
            if (statement->section->type == CTOOL_ELF32_SHT_NOBITS && fill != 0ull) {
                asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_INVALID_SECTION, statement->line,
                         statement->column, "NOBITS alignment cannot use a nonzero fill byte");
                return CTOOL_ERR_INPUT;
            }
            statement->as.alignment.fill_value = (ctool_u8)fill;
            if (statement->section->alignment < (ctool_u32)boundary) {
                statement->section->alignment = (ctool_u32)boundary;
            }
            if (context->request->artifact == CTOOL_ASM_ARTIFACT_RAW) {
                if (context->origin > ASM_U32_MAX - offset) {
                    asm_fail(context, CTOOL_ERR_OVERFLOW, CTOOL_ASM_DIAG_LAYOUT, statement->line,
                             statement->column,
                             "raw ALIGN address exceeds the 32-bit layout range");
                    return CTOOL_ERR_OVERFLOW;
                }
                current = context->origin + offset;
            }
            status = asm_align_u32(current, (ctool_u32)boundary, &aligned);
            if (status != CTOOL_OK) {
                asm_fail(context, status, CTOOL_ASM_DIAG_LAYOUT, statement->line, statement->column,
                         "ALIGN padding exceeds the 32-bit layout range");
                return status;
            }
            statement->size = aligned - current;
        } else if (statement->kind == ASM_STATEMENT_RESERVE) {
            ctool_u64 count;
            ctool_status_t status = asm_evaluate_expression(context, statement->as.reserve.count,
                                                            offset, CTOOL_TRUE, &count);
            if (status != CTOOL_OK ||
                count > (ctool_u64)ASM_U32_MAX / (ctool_u64)statement->as.reserve.width) {
                if (status == CTOOL_OK) {
                    asm_fail(context, CTOOL_ERR_OVERFLOW, CTOOL_ASM_DIAG_LAYOUT, statement->line,
                             statement->column, "reserve directive exceeds 32-bit layout range");
                    status = CTOOL_ERR_OVERFLOW;
                }
                return status;
            }
            statement->as.reserve.element_count = (ctool_u32)count;
            statement->size = (ctool_u32)(count * (ctool_u64)statement->as.reserve.width);
        } else {
            ctool_x86_encoding_t encoding;
            ctool_status_t status =
                asm_encode_statement(context, statement, CTOOL_FALSE, &encoding);
            if (status != CTOOL_OK) {
                asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_ENCODING, statement->line,
                         statement->column, "instruction has no supported x86 encoding");
                return status;
            }
            statement->size = (ctool_u32)encoding.size;
        }
        if (offset > ASM_U32_MAX - statement->size) {
            asm_fail(context, CTOOL_ERR_OVERFLOW, CTOOL_ASM_DIAG_LAYOUT, statement->line,
                     statement->column, "raw assembly layout exceeds 32-bit range");
            return CTOOL_ERR_OVERFLOW;
        }
        statement->section->size = offset + statement->size;
        statement = statement->next;
    }
    return CTOOL_OK;
}

static ctool_bool asm_branch_fits_i8(ctool_u32 bits) {
    return bits <= 0x7fu || bits >= 0xffffff80u ? CTOOL_TRUE : CTOOL_FALSE;
}

static ctool_status_t asm_relax_branches(asm_context_t *context, ctool_bool *changed_out) {
    asm_statement_t *statement = context->statements;
    *changed_out = CTOOL_FALSE;
    while (statement != (asm_statement_t *)0) {
        context->active_path = statement->path;
        if (statement->kind == ASM_STATEMENT_INSTRUCTION &&
            statement->as.instruction.mnemonic != CTOOL_X86_MN_CALL &&
            asm_mnemonic_is_direct_branch(statement->as.instruction.mnemonic) == CTOOL_TRUE &&
            statement->as.instruction.operand_count != 0u &&
            statement->as.instruction.operands[0].kind == ASM_OPERAND_EXPRESSION &&
            statement->as.instruction.branch_bits == 0u) {
            const asm_expr_t *expression = statement->as.instruction.operands[0].expression;
            ctool_bool needs_near = CTOOL_FALSE;
            ctool_u32 displacement = 0u;
            ctool_status_t status = CTOOL_OK;
            if (context->request->artifact == CTOOL_ASM_ARTIFACT_ELF32_REL) {
                asm_linear_expression_t linear;
                status = asm_linearize_expression(context, expression, statement->offset, &linear);
                if (status == CTOOL_OK && linear.negative != (asm_symbol_t *)0) {
                    status = CTOOL_ERR_INPUT;
                }
                if (status == CTOOL_OK && linear.positive != (asm_symbol_t *)0 &&
                    (linear.positive->declared == CTOOL_FALSE ||
                     linear.positive->kind != ASM_SYMBOL_LABEL ||
                     linear.positive->section != statement->section)) {
                    needs_near = CTOOL_TRUE;
                } else if (status == CTOOL_OK) {
                    ctool_u64 target = linear.constant;
                    ctool_u32 place = statement->offset + statement->size;
                    if (linear.positive != (asm_symbol_t *)0) {
                        target += linear.positive->value;
                    }
                    displacement = (ctool_u32)(target - (ctool_u64)place);
                }
            } else {
                ctool_u64 target;
                status = asm_evaluate_expression(context, expression, statement->offset, CTOOL_TRUE,
                                                 &target);
                if (status == CTOOL_OK) {
                    ctool_u64 place = (context->request->artifact == CTOOL_ASM_ARTIFACT_FIXED_IMAGE
                                           ? (ctool_u64)statement->section->load_address
                                           : (ctool_u64)context->origin) +
                                      (ctool_u64)statement->offset + (ctool_u64)statement->size;
                    displacement = (ctool_u32)(target - place);
                }
            }
            if (status != CTOOL_OK) {
                if (context->failure_status == CTOOL_OK) {
                    asm_fail(context, status, CTOOL_ASM_DIAG_LAYOUT, statement->line,
                             statement->column, "branch target could not be laid out");
                }
                return status;
            }
            if (needs_near == CTOOL_TRUE || asm_branch_fits_i8(displacement) == CTOOL_FALSE) {
                statement->as.instruction.branch_bits = (ctool_u16)statement->mode;
                *changed_out = CTOOL_TRUE;
            }
        }
        statement = statement->next;
    }
    return CTOOL_OK;
}

ctool_status_t asm_layout(asm_context_t *context) {
    ctool_bool changed = CTOOL_TRUE;
    ctool_u32 passes = 0u;
    ctool_status_t status = CTOOL_OK;
    while (status == CTOOL_OK && changed == CTOOL_TRUE) {
        status = asm_layout_pass(context);
        if (status == CTOOL_OK && context->request->artifact == CTOOL_ASM_ARTIFACT_FIXED_IMAGE) {
            ctool_u32 code_file;
            ctool_u32 code_memory;
            ctool_u32 data_file;
            ctool_u32 data_memory;
            status = asm_fixed_layout_sections(context, &code_file, &code_memory, &data_file,
                                               &data_memory);
        }
        if (status == CTOOL_OK) {
            status = asm_relax_branches(context, &changed);
        }
        passes++;
        if (status == CTOOL_OK && changed == CTOOL_TRUE && passes == 65535u) {
            asm_fail(context, CTOOL_ERR_LIMIT, CTOOL_ASM_DIAG_LAYOUT, 0u, 0u,
                     "CupidASM branch relaxation did not converge");
            status = CTOOL_ERR_LIMIT;
        }
    }
    return status;
}

ctool_status_t asm_emit_raw(asm_context_t *context, ctool_buffer_t *output) {
    asm_statement_t *statement = context->statements;
    while (statement != (asm_statement_t *)0) {
        ctool_status_t status = CTOOL_OK;
        context->active_path = statement->path;
        if (ctool_buffer_view(output).size != statement->offset) {
            asm_fail(context, CTOOL_ERR_INTERNAL, CTOOL_ASM_DIAG_LAYOUT, statement->line,
                     statement->column, "raw statement offset does not match output layout");
            return CTOOL_ERR_INTERNAL;
        }
        if (statement->kind == ASM_STATEMENT_INSTRUCTION) {
            ctool_x86_encoding_t encoding;
            status = asm_encode_statement(context, statement, CTOOL_TRUE, &encoding);
            if (status == CTOOL_OK && (ctool_u32)encoding.size != statement->size) {
                asm_fail(context, CTOOL_ERR_INTERNAL, CTOOL_ASM_DIAG_LAYOUT, statement->line,
                         statement->column, "raw instruction changed size after layout");
                status = CTOOL_ERR_INTERNAL;
            }
            if (status == CTOOL_OK) {
                status = ctool_buffer_append(output,
                                             ctool_bytes(encoding.bytes, (ctool_u32)encoding.size));
            }
        } else if (statement->kind == ASM_STATEMENT_DATA) {
            ctool_u32 repeat_index;
            for (repeat_index = 0u;
                 status == CTOOL_OK && repeat_index < statement->as.data.repeat_count;
                 repeat_index++) {
                asm_data_value_t *value = statement->as.data.values;
                while (status == CTOOL_OK && value != (asm_data_value_t *)0) {
                    if (value->is_string == CTOOL_TRUE) {
                        ctool_u32 string_index = 0u;
                        while (status == CTOOL_OK && string_index < value->string.size) {
                            ctool_u8 byte;
                            status = asm_string_byte(value->string, &string_index, &byte);
                            if (status == CTOOL_OK) {
                                status = ctool_buffer_put_u8(output, byte);
                            }
                        }
                    } else {
                        ctool_u64 evaluated;
                        ctool_u32 current_offset = ctool_buffer_view(output).size;
                        status = asm_evaluate_expression(context, value->expression, current_offset,
                                                         CTOOL_TRUE, &evaluated);
                        if (status == CTOOL_OK && statement->as.data.width == 1u) {
                            status = ctool_buffer_put_u8(output, (ctool_u8)evaluated);
                        } else if (status == CTOOL_OK && statement->as.data.width == 2u) {
                            status = ctool_buffer_put_le16(output, (ctool_u16)evaluated);
                        } else if (status == CTOOL_OK && statement->as.data.width == 4u) {
                            status = ctool_buffer_put_le32(output, (ctool_u32)evaluated);
                        } else if (status == CTOOL_OK && statement->as.data.width == 8u) {
                            status = ctool_buffer_put_le64(output, evaluated);
                        }
                    }
                    value = value->next;
                }
            }
        } else if (statement->kind == ASM_STATEMENT_ALIGNMENT) {
            status = ctool_buffer_fill(output, statement->as.alignment.fill_value, statement->size);
        } else if (statement->kind == ASM_STATEMENT_RESERVE) {
            status = ctool_buffer_fill(output, 0u, statement->size);
        }
        if (status != CTOOL_OK) {
            asm_fail(context, status,
                     statement->kind == ASM_STATEMENT_INSTRUCTION ? CTOOL_ASM_DIAG_ENCODING
                                                                  : CTOOL_ASM_DIAG_OUTPUT,
                     statement->line, statement->column,
                     statement->kind == ASM_STATEMENT_INSTRUCTION
                         ? "instruction could not be encoded"
                         : "raw data could not be emitted");
            return status;
        }
        statement = statement->next;
    }
    return CTOOL_OK;
}

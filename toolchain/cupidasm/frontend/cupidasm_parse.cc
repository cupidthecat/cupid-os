/**
 * @file cupidasm_parse.cc
 * @brief Parse CupidASM source lines and directives.
 *
 * Handles data, sections, labels, operands, instructions, includes,
 * and definition conditionals.
 */

#include "cupidasm_internal.h"

ctool_u8 asm_data_width(ctool_string_t directive) {
    if (asm_string_equal_case(directive, "db") == CTOOL_TRUE) {
        return 1u;
    }
    if (asm_string_equal_case(directive, "dw") == CTOOL_TRUE) {
        return 2u;
    }
    if (asm_string_equal_case(directive, "dd") == CTOOL_TRUE) {
        return 4u;
    }
    if (asm_string_equal_case(directive, "dq") == CTOOL_TRUE) {
        return 8u;
    }
    return 0u;
}

ctool_u8 asm_reserve_width(ctool_string_t directive) {
    if (asm_string_equal_case(directive, "resb") == CTOOL_TRUE ||
        asm_string_equal_case(directive, "rb") == CTOOL_TRUE ||
        asm_string_equal_case(directive, "reserve") == CTOOL_TRUE) {
        return 1u;
    }
    if (asm_string_equal_case(directive, "resw") == CTOOL_TRUE ||
        asm_string_equal_case(directive, "rw") == CTOOL_TRUE) {
        return 2u;
    }
    if (asm_string_equal_case(directive, "resd") == CTOOL_TRUE ||
        asm_string_equal_case(directive, "rd") == CTOOL_TRUE) {
        return 4u;
    }
    return 0u;
}

ctool_status_t asm_string_byte(ctool_string_t string, ctool_u32 *index,
                                      ctool_u8 *value_out) {
    char character;
    if (*index >= string.size) {
        return CTOOL_ERR_NOT_FOUND;
    }
    character = string.data[*index];
    (*index)++;
    if (character != '\\') {
        *value_out = (ctool_u8)character;
        return CTOOL_OK;
    }
    if (*index >= string.size) {
        return CTOOL_ERR_INPUT;
    }
    character = string.data[*index];
    (*index)++;
    switch (character) {
        case '0':
            *value_out = 0u;
            break;
        case 'n':
            *value_out = 10u;
            break;
        case 'r':
            *value_out = 13u;
            break;
        case 't':
            *value_out = 9u;
            break;
        case '\\':
            *value_out = 92u;
            break;
        case '\'':
            *value_out = 39u;
            break;
        case '"':
            *value_out = 34u;
            break;
        default:
            return CTOOL_ERR_UNSUPPORTED;
    }
    return CTOOL_OK;
}

static ctool_status_t asm_string_size(ctool_string_t string, ctool_u32 *size_out) {
    ctool_u32 index = 0u;
    ctool_u32 size = 0u;
    while (index < string.size) {
        ctool_u8 value;
        ctool_status_t status = asm_string_byte(string, &index, &value);
        (void)value;
        if (status != CTOOL_OK) {
            return status;
        }
        if (size == ASM_U32_MAX) {
            return CTOOL_ERR_OVERFLOW;
        }
        size++;
    }
    *size_out = size;
    return CTOOL_OK;
}

ctool_status_t asm_parse_data(asm_context_t *context, const asm_token_t *tokens,
                                     ctool_u32 count, ctool_u32 directive_index,
                                     asm_expr_t *repeat) {
    asm_statement_t *statement;
    asm_data_value_t *tail = (asm_data_value_t *)0;
    ctool_u32 index = directive_index + 1u;
    ctool_u8 width = asm_data_width(tokens[directive_index].text);
    if (width == 0u || index == count) {
        asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_SYNTAX, tokens[directive_index].line,
                 tokens[directive_index].column, "data directive requires at least one expression");
        return CTOOL_ERR_INPUT;
    }
    statement = asm_append_statement(context, ASM_STATEMENT_DATA, tokens[directive_index].line,
                                     tokens[directive_index].column);
    if (statement == (asm_statement_t *)0) {
        return context->failure_status;
    }
    statement->as.data.width = width;
    statement->as.data.repeat = repeat;
    while (index < count) {
        asm_data_value_t *value;
        ctool_status_t status =
            ctool_arena_alloc_zero(ctool_job_arena(context->job), 1u, (ctool_u32)sizeof(*value),
                                   (ctool_u32)sizeof(void *), (void **)&value);
        if (status != CTOOL_OK) {
            asm_fail(context, status, CTOOL_ASM_DIAG_LIMIT, tokens[index].line,
                     tokens[index].column, "CupidASM data storage limit exceeded");
            return status;
        }
        if (tokens[index].kind == ASM_TOKEN_STRING) {
            if (width != 1u) {
                asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_SYNTAX, tokens[index].line,
                         tokens[index].column, "quoted data strings require DB width");
                return CTOOL_ERR_INPUT;
            }
            value->is_string = CTOOL_TRUE;
            value->string = tokens[index].text;
            status = asm_string_size(value->string, &value->element_count);
            if (status != CTOOL_OK) {
                asm_fail(context, status, CTOOL_ASM_DIAG_LEXICAL, tokens[index].line,
                         tokens[index].column, "unsupported escape in Cupid ASM string");
                return status;
            }
            index++;
        } else {
            status = asm_parse_expression(context, tokens, count, &index, &value->expression);
            if (status != CTOOL_OK) {
                return status;
            }
            value->element_count = 1u;
        }
        if (tail == (asm_data_value_t *)0) {
            statement->as.data.values = value;
        } else {
            tail->next = value;
        }
        tail = value;
        if (statement->as.data.value_count > ASM_U32_MAX - value->element_count) {
            asm_fail(context, CTOOL_ERR_OVERFLOW, CTOOL_ASM_DIAG_LAYOUT,
                     tokens[directive_index].line, tokens[directive_index].column,
                     "data element count overflows");
            return CTOOL_ERR_OVERFLOW;
        }
        statement->as.data.value_count += value->element_count;
        if (index == count) {
            break;
        }
        if (tokens[index].kind != ASM_TOKEN_COMMA) {
            asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_SYNTAX, tokens[index].line,
                     tokens[index].column, "expected comma between data expressions");
            return CTOOL_ERR_INPUT;
        }
        index++;
        if (index == count) {
            asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_SYNTAX, tokens[index - 1u].line,
                     tokens[index - 1u].column, "expected data expression after comma");
            return CTOOL_ERR_INPUT;
        }
    }
    return CTOOL_OK;
}

ctool_status_t asm_parse_reserve(asm_context_t *context, const asm_token_t *tokens,
                                        ctool_u32 count, ctool_u32 directive_index) {
    asm_statement_t *statement;
    ctool_u32 index = directive_index + 1u;
    ctool_u8 width = asm_reserve_width(tokens[directive_index].text);
    ctool_status_t status;
    if (width == 0u || index == count) {
        asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_SYNTAX, tokens[directive_index].line,
                 tokens[directive_index].column, "reserve directive requires one count expression");
        return CTOOL_ERR_INPUT;
    }
    statement = asm_append_statement(context, ASM_STATEMENT_RESERVE, tokens[directive_index].line,
                                     tokens[directive_index].column);
    if (statement == (asm_statement_t *)0) {
        return context->failure_status;
    }
    statement->as.reserve.width = width;
    status = asm_parse_expression(context, tokens, count, &index, &statement->as.reserve.count);
    if (status != CTOOL_OK) {
        return status;
    }
    if (index != count) {
        asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_SYNTAX, tokens[index].line,
                 tokens[index].column, "reserve directive accepts one count expression");
        return CTOOL_ERR_INPUT;
    }
    return CTOOL_OK;
}

ctool_status_t asm_parse_alignment(asm_context_t *context, const asm_token_t *tokens,
                                          ctool_u32 count, ctool_u32 directive_index) {
    asm_statement_t *statement;
    ctool_u32 index = directive_index + 1u;
    ctool_status_t status;
    if (index == count) {
        asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_SYNTAX, tokens[directive_index].line,
                 tokens[directive_index].column, "ALIGN requires a boundary expression");
        return CTOOL_ERR_INPUT;
    }
    statement = asm_append_statement(context, ASM_STATEMENT_ALIGNMENT, tokens[directive_index].line,
                                     tokens[directive_index].column);
    if (statement == (asm_statement_t *)0) {
        return context->failure_status;
    }
    status =
        asm_parse_expression(context, tokens, count, &index, &statement->as.alignment.boundary);
    if (status != CTOOL_OK) {
        return status;
    }
    if (index < count) {
        if (tokens[index].kind != ASM_TOKEN_COMMA) {
            asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_SYNTAX, tokens[index].line,
                     tokens[index].column, "expected a comma before the ALIGN fill expression");
            return CTOOL_ERR_INPUT;
        }
        index++;
        if (index == count) {
            asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_SYNTAX, tokens[index - 1u].line,
                     tokens[index - 1u].column, "ALIGN fill expression is missing");
            return CTOOL_ERR_INPUT;
        }
        status =
            asm_parse_expression(context, tokens, count, &index, &statement->as.alignment.fill);
        if (status != CTOOL_OK) {
            return status;
        }
    }
    if (index != count) {
        asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_SYNTAX, tokens[index].line,
                 tokens[index].column,
                 "ALIGN accepts one boundary and one optional fill expression");
        return CTOOL_ERR_INPUT;
    }
    return CTOOL_OK;
}

static ctool_status_t asm_parse_add(asm_context_t *context, const asm_token_t *tokens,
                                    ctool_u32 count, ctool_u32 *index,
                                    asm_expr_t **expression_out) {
    asm_expr_t *left;
    ctool_status_t status = asm_parse_multiply(context, tokens, count, index, &left);
    while (status == CTOOL_OK && *index < count &&
           (tokens[*index].kind == ASM_TOKEN_PLUS || tokens[*index].kind == ASM_TOKEN_MINUS)) {
        const asm_token_t *operator_token = &tokens[*index];
        asm_expr_op_t op =
            tokens[*index].kind == ASM_TOKEN_PLUS ? ASM_EXPR_OP_ADD : ASM_EXPR_OP_SUBTRACT;
        asm_expr_t *right;
        (*index)++;
        status = asm_parse_multiply(context, tokens, count, index, &right);
        if (status == CTOOL_OK) {
            status = asm_make_binary(context, operator_token, op, left, right, &left);
        }
    }
    if (status == CTOOL_OK) {
        *expression_out = left;
    }
    return status;
}

ctool_status_t asm_parse_expression(asm_context_t *context, const asm_token_t *tokens,
                                           ctool_u32 count, ctool_u32 *index,
                                           asm_expr_t **expression_out) {
    asm_expr_t *left;
    ctool_status_t status = asm_parse_add(context, tokens, count, index, &left);
    while (status == CTOOL_OK && *index < count &&
           (tokens[*index].kind == ASM_TOKEN_SHIFT_LEFT ||
            tokens[*index].kind == ASM_TOKEN_SHIFT_RIGHT)) {
        const asm_token_t *operator_token = &tokens[*index];
        asm_expr_op_t op = tokens[*index].kind == ASM_TOKEN_SHIFT_LEFT ? ASM_EXPR_OP_SHIFT_LEFT
                                                                       : ASM_EXPR_OP_SHIFT_RIGHT;
        asm_expr_t *right;
        (*index)++;
        status = asm_parse_add(context, tokens, count, index, &right);
        if (status == CTOOL_OK) {
            status = asm_make_binary(context, operator_token, op, left, right, &left);
        }
    }
    if (status == CTOOL_OK) {
        *expression_out = left;
    }
    return status;
}

static ctool_u16 asm_size_qualifier(ctool_string_t spelling) {
    if (asm_string_equal_case(spelling, "byte") == CTOOL_TRUE) {
        return 8u;
    }
    if (asm_string_equal_case(spelling, "word") == CTOOL_TRUE) {
        return 16u;
    }
    if (asm_string_equal_case(spelling, "dword") == CTOOL_TRUE) {
        return 32u;
    }
    if (asm_string_equal_case(spelling, "qword") == CTOOL_TRUE) {
        return 64u;
    }
    return 0u;
}

static ctool_status_t asm_parse_memory_operand(asm_context_t *context, const asm_token_t *tokens,
                                               ctool_u32 count, ctool_u32 *index,
                                               asm_operand_t *operand) {
    asm_expr_t *displacement = (asm_expr_t *)0;
    ctool_u16 address_bits = 0u;
    ctool_u32 cursor = *index + 1u;
    ctool_bool first = CTOOL_TRUE;
    operand->kind = ASM_OPERAND_MEMORY;
    operand->segment.class_id = CTOOL_X86_REG_NONE;
    operand->segment.index = 0u;
    operand->base.class_id = CTOOL_X86_REG_NONE;
    operand->base.index = 0u;
    operand->index.class_id = CTOOL_X86_REG_NONE;
    operand->index.index = 0u;
    operand->scale = 1u;
    if (cursor + 1u < count && tokens[cursor].kind == ASM_TOKEN_IDENT &&
        tokens[cursor + 1u].kind == ASM_TOKEN_COLON) {
        ctool_x86_reg_t segment;
        ctool_status_t status = ctool_x86_register_from_name(tokens[cursor].text, &segment);
        if (status != CTOOL_OK || segment.class_id != CTOOL_X86_REG_SEGMENT) {
            asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_SYNTAX, tokens[cursor].line,
                     tokens[cursor].column, "memory segment override requires a segment register");
            return CTOOL_ERR_INPUT;
        }
        operand->segment = segment;
        cursor += 2u;
    }
    while (cursor < count && tokens[cursor].kind != ASM_TOKEN_RIGHT_BRACKET) {
        ctool_bool negative = CTOOL_FALSE;
        const asm_token_t *operator_token = &tokens[cursor];
        ctool_x86_reg_t reg;
        ctool_status_t register_status;
        if (tokens[cursor].kind == ASM_TOKEN_PLUS || tokens[cursor].kind == ASM_TOKEN_MINUS) {
            negative = tokens[cursor].kind == ASM_TOKEN_MINUS;
            cursor++;
            if (cursor >= count || tokens[cursor].kind == ASM_TOKEN_RIGHT_BRACKET) {
                asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_SYNTAX, operator_token->line,
                         operator_token->column, "memory operator has no following term");
                return CTOOL_ERR_INPUT;
            }
        } else if (first == CTOOL_FALSE) {
            asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_SYNTAX, tokens[cursor].line,
                     tokens[cursor].column, "expected plus or minus in memory address");
            return CTOOL_ERR_INPUT;
        }
        register_status = tokens[cursor].kind == ASM_TOKEN_IDENT
                              ? ctool_x86_register_from_name(tokens[cursor].text, &reg)
                              : CTOOL_ERR_NOT_FOUND;
        if (register_status == CTOOL_OK &&
            (reg.class_id == CTOOL_X86_REG_GPR16 || reg.class_id == CTOOL_X86_REG_GPR32)) {
            ctool_u8 scale = 1u;
            ctool_u16 reg_bits = reg.class_id == CTOOL_X86_REG_GPR16 ? 16u : 32u;
            if (negative == CTOOL_TRUE) {
                asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_SYNTAX, tokens[cursor].line,
                         tokens[cursor].column, "memory registers cannot be subtracted");
                return CTOOL_ERR_INPUT;
            }
            cursor++;
            if (cursor + 1u < count && tokens[cursor].kind == ASM_TOKEN_STAR &&
                tokens[cursor + 1u].kind == ASM_TOKEN_NUMBER) {
                ctool_u64 scale_value = tokens[cursor + 1u].number;
                if (scale_value != 1ull && scale_value != 2ull && scale_value != 4ull &&
                    scale_value != 8ull) {
                    asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_SYNTAX,
                             tokens[cursor + 1u].line, tokens[cursor + 1u].column,
                             "memory index scale must be 1, 2, 4, or 8");
                    return CTOOL_ERR_INPUT;
                }
                scale = (ctool_u8)scale_value;
                cursor += 2u;
            }
            if (address_bits != 0u && address_bits != reg_bits) {
                asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_SYNTAX, tokens[cursor - 1u].line,
                         tokens[cursor - 1u].column,
                         "memory address mixes 16-bit and 32-bit registers");
                return CTOOL_ERR_INPUT;
            }
            address_bits = reg_bits;
            if (scale != 1u || operand->base.class_id != CTOOL_X86_REG_NONE) {
                if (operand->index.class_id != CTOOL_X86_REG_NONE) {
                    asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_SYNTAX,
                             tokens[cursor - 1u].line, tokens[cursor - 1u].column,
                             "memory address contains too many index registers");
                    return CTOOL_ERR_INPUT;
                }
                operand->index = reg;
                operand->scale = scale;
            } else {
                operand->base = reg;
            }
        } else {
            asm_expr_t *term;
            ctool_status_t status = asm_parse_unary(context, tokens, count, &cursor, &term);
            if (status != CTOOL_OK) {
                return status;
            }
            if (negative == CTOOL_TRUE) {
                asm_expr_t *negated = asm_new_expression(context, ASM_EXPR_UNARY, operator_token);
                if (negated == (asm_expr_t *)0) {
                    return context->failure_status;
                }
                negated->as.unary.op = ASM_EXPR_OP_NEGATIVE;
                negated->as.unary.operand = term;
                term = negated;
            }
            if (displacement == (asm_expr_t *)0) {
                displacement = term;
            } else {
                status = asm_make_binary(context, operator_token, ASM_EXPR_OP_ADD, displacement,
                                         term, &displacement);
                if (status != CTOOL_OK) {
                    return status;
                }
            }
        }
        first = CTOOL_FALSE;
    }
    if (cursor >= count || tokens[cursor].kind != ASM_TOKEN_RIGHT_BRACKET || first == CTOOL_TRUE) {
        const asm_token_t *token = &tokens[*index];
        asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_SYNTAX, token->line, token->column,
                 "memory operand has no address or closing bracket");
        return CTOOL_ERR_INPUT;
    }
    operand->expression = displacement;
    if (operand->base.class_id == CTOOL_X86_REG_NONE &&
        operand->index.class_id == CTOOL_X86_REG_GPR32 && operand->scale == 2u) {
        operand->base = operand->index;
        operand->scale = 1u;
    }
    operand->address_bits = address_bits;
    *index = cursor + 1u;
    return CTOOL_OK;
}

ctool_status_t asm_parse_instruction(asm_context_t *context, const asm_token_t *tokens,
                                            ctool_u32 count, ctool_u32 start) {
    asm_statement_t *statement;
    ctool_x86_mnemonic_t mnemonic;
    ctool_u32 mnemonic_index = start;
    ctool_u32 index;
    ctool_u8 prefixes = 0u;
    ctool_u16 address_bits = 0u;
    ctool_status_t status;
    while (mnemonic_index < count && tokens[mnemonic_index].kind == ASM_TOKEN_IDENT) {
        if (asm_string_equal_case(tokens[mnemonic_index].text, "a16") == CTOOL_TRUE) {
            address_bits = 16u;
        } else if (asm_string_equal_case(tokens[mnemonic_index].text, "a32") == CTOOL_TRUE) {
            address_bits = 32u;
        } else if (asm_string_equal_case(tokens[mnemonic_index].text, "lock") == CTOOL_TRUE) {
            prefixes |= CTOOL_X86_PREFIX_LOCK;
        } else if (asm_string_equal_case(tokens[mnemonic_index].text, "rep") == CTOOL_TRUE ||
                   asm_string_equal_case(tokens[mnemonic_index].text, "repe") == CTOOL_TRUE ||
                   asm_string_equal_case(tokens[mnemonic_index].text, "repz") == CTOOL_TRUE) {
            prefixes |= CTOOL_X86_PREFIX_REP;
        } else if (asm_string_equal_case(tokens[mnemonic_index].text, "repne") == CTOOL_TRUE ||
                   asm_string_equal_case(tokens[mnemonic_index].text, "repnz") == CTOOL_TRUE) {
            prefixes |= CTOOL_X86_PREFIX_REPNE;
        } else {
            break;
        }
        mnemonic_index++;
    }
    if (mnemonic_index == count) {
        asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_SYNTAX, tokens[start].line,
                 tokens[start].column, "instruction prefix has no mnemonic");
        return CTOOL_ERR_INPUT;
    }
    status = ctool_x86_mnemonic_from_name(tokens[mnemonic_index].text, &mnemonic);
    if (status != CTOOL_OK) {
        asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_SYNTAX, tokens[mnemonic_index].line,
                 tokens[mnemonic_index].column, "unknown Cupid ASM instruction mnemonic");
        return CTOOL_ERR_INPUT;
    }
    statement = asm_append_statement(context, ASM_STATEMENT_INSTRUCTION,
                                     tokens[mnemonic_index].line, tokens[mnemonic_index].column);
    if (statement == (asm_statement_t *)0) {
        return context->failure_status;
    }
    statement->as.instruction.mnemonic = mnemonic;
    statement->as.instruction.prefixes = prefixes;
    statement->as.instruction.address_bits = address_bits;
    index = mnemonic_index + 1u;
    while (index < count) {
        asm_operand_t *operand;
        ctool_u16 width_bits = 0u;
        if (statement->as.instruction.operand_count == CTOOL_X86_MAX_OPERANDS) {
            asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_SYNTAX, tokens[index].line,
                     tokens[index].column, "too many instruction operands");
            return CTOOL_ERR_INPUT;
        }
        operand = &statement->as.instruction.operands[statement->as.instruction.operand_count];
        if (tokens[index].kind == ASM_TOKEN_IDENT) {
            width_bits = asm_size_qualifier(tokens[index].text);
            if (width_bits != 0u) {
                index++;
                if (index == count) {
                    asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_SYNTAX,
                             tokens[index - 1u].line, tokens[index - 1u].column,
                             "operand size has no following operand");
                    return CTOOL_ERR_INPUT;
                }
            }
        }
        operand->width_bits = width_bits;
        if (tokens[index].kind == ASM_TOKEN_LEFT_BRACKET) {
            status = asm_parse_memory_operand(context, tokens, count, &index, operand);
            if (status != CTOOL_OK) {
                return status;
            }
        } else {
            status = ctool_x86_register_from_name(tokens[index].text, &operand->reg);
            if (tokens[index].kind == ASM_TOKEN_IDENT && status == CTOOL_OK &&
                (index + 1u == count || tokens[index + 1u].kind == ASM_TOKEN_COMMA)) {
                operand->kind = ASM_OPERAND_REGISTER;
                index++;
            } else {
                operand->kind = ASM_OPERAND_EXPRESSION;
                status = asm_parse_expression(context, tokens, count, &index, &operand->expression);
                if (status != CTOOL_OK) {
                    return status;
                }
                if (index < count && tokens[index].kind == ASM_TOKEN_COLON) {
                    operand->kind = ASM_OPERAND_FAR_POINTER;
                    index++;
                    status = asm_parse_expression(context, tokens, count, &index,
                                                  &operand->second_expression);
                    if (status != CTOOL_OK) {
                        return status;
                    }
                }
            }
        }
        statement->as.instruction.operand_count++;
        if (index == count) {
            break;
        }
        if (tokens[index].kind != ASM_TOKEN_COMMA) {
            asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_SYNTAX, tokens[index].line,
                     tokens[index].column, "expected comma between instruction operands");
            return CTOOL_ERR_INPUT;
        }
        index++;
        if (index == count) {
            asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_SYNTAX, tokens[index - 1u].line,
                     tokens[index - 1u].column, "expected operand after comma");
            return CTOOL_ERR_INPUT;
        }
    }
    return CTOOL_OK;
}

static ctool_status_t asm_parse_label(asm_context_t *context, const asm_token_t *token) {
    asm_symbol_t *symbol = asm_intern_symbol(context, token->text, token->line, token->column);
    asm_statement_t *label;
    if (symbol == (asm_symbol_t *)0) {
        return context->failure_status;
    }
    if (symbol->declared == CTOOL_TRUE || symbol->external == CTOOL_TRUE) {
        asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_DUPLICATE_SYMBOL, token->line,
                 token->column, "duplicate Cupid ASM symbol definition");
        return CTOOL_ERR_INPUT;
    }
    symbol->declared = CTOOL_TRUE;
    symbol->kind = ASM_SYMBOL_LABEL;
    symbol->section = context->current_section;
    if (token->text.data[0] != '.') {
        context->current_global = symbol->name;
    }
    label = asm_append_statement(context, ASM_STATEMENT_LABEL, token->line, token->column);
    if (label == (asm_statement_t *)0) {
        return context->failure_status;
    }
    label->as.label = symbol;
    return CTOOL_OK;
}

static ctool_status_t asm_decode_string(asm_context_t *context, ctool_string_t encoded,
                                        ctool_string_t *decoded_out) {
    ctool_u32 size;
    ctool_u32 input = 0u;
    ctool_u32 output = 0u;
    char *storage;
    ctool_status_t status = asm_string_size(encoded, &size);
    if (status != CTOOL_OK) {
        return status;
    }
    status = ctool_arena_alloc(ctool_job_arena(context->job), size + 1u, 1u, (void **)&storage);
    if (status != CTOOL_OK) {
        return status;
    }
    while (input < encoded.size) {
        ctool_u8 byte;
        status = asm_string_byte(encoded, &input, &byte);
        if (status != CTOOL_OK || byte == 0u) {
            return status == CTOOL_OK ? CTOOL_ERR_INPUT : status;
        }
        storage[output++] = (char)byte;
    }
    storage[output] = '\0';
    decoded_out->data = storage;
    decoded_out->size = output;
    return CTOOL_OK;
}

static ctool_bool asm_include_is_active(asm_context_t *context, const ctool_path_t *path) {
    ctool_u32 index;
    for (index = 0u; index < context->include_depth; index++) {
        if (ctool_path_equal(&context->include_stack[index], path) == CTOOL_TRUE) {
            return CTOOL_TRUE;
        }
    }
    return CTOOL_FALSE;
}

static ctool_status_t asm_try_include_path(asm_context_t *context, const ctool_path_t *base,
                                           ctool_string_t spelling, ctool_source_t *source_out) {
    ctool_path_t path;
    ctool_status_t status = ctool_path_resolve(ctool_job_arena(context->job), base, spelling,
                                               ctool_default_limits().path_bytes, &path);
    if (status != CTOOL_OK) {
        return status;
    }
    if (asm_include_is_active(context, &path) == CTOOL_TRUE) {
        return CTOOL_ERR_PATH;
    }
    return ctool_job_load_source(context->job, &path, source_out);
}

static ctool_status_t asm_parse_include(asm_context_t *context, const asm_token_t *token) {
    ctool_string_t spelling;
    ctool_path_t parent;
    ctool_source_t included;
    ctool_status_t status = asm_decode_string(context, token->text, &spelling);
    ctool_u32 root_index = 0u;
    if (status == CTOOL_OK) {
        status = ctool_path_parent(&context->source->path, &parent);
    }
    if (status == CTOOL_OK) {
        status = asm_try_include_path(context, &parent, spelling, &included);
    }
    while (status == CTOOL_ERR_NOT_FOUND && root_index < context->request->include_root_count) {
        status = asm_try_include_path(context, &context->request->include_roots[root_index],
                                      spelling, &included);
        root_index++;
    }
    if (status == CTOOL_ERR_PATH) {
        asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_INCLUDE_CYCLE, token->line, token->column,
                 "Cupid ASM include cycle detected");
        return CTOOL_ERR_INPUT;
    }
    if (status == CTOOL_ERR_NOT_FOUND) {
        asm_fail(context, status, CTOOL_ASM_DIAG_INCLUDE_NOT_FOUND, token->line, token->column,
                 "Cupid ASM include file was not found");
        return status;
    }
    if (status != CTOOL_OK) {
        asm_fail(context, status, CTOOL_ASM_DIAG_INCLUDE_PATH, token->line, token->column,
                 "Cupid ASM include path could not be resolved");
        return status;
    }
    return asm_parse_source_file(context, &included);
}

ctool_bool asm_condition_active(const asm_context_t *context) {
    const asm_conditional_t *top;
    if (context->conditional_depth == 0u)
        return CTOOL_TRUE;
    top = &context->conditionals[context->conditional_depth - 1u];
    return top->parent_active && top->selected ? CTOOL_TRUE : CTOOL_FALSE;
}

ctool_bool asm_conditional_line(const char *line, ctool_u32 size) {
    ctool_u32 index = 0u;
    ctool_u32 start;
    ctool_string_t name;
    while (index < size && (line[index] == ' ' || line[index] == '\t' || line[index] == '\r'))
        index++;
    if (index == size || line[index++] != '%')
        return CTOOL_FALSE;
    start = index;
    while (index < size && asm_character_is_alnum(line[index]))
        index++;
    name.data = line + start;
    name.size = index - start;
    return asm_string_equal_case(name, "ifdef") || asm_string_equal_case(name, "ifndef") ||
                   asm_string_equal_case(name, "else") || asm_string_equal_case(name, "endif")
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_status_t asm_parse_conditional(asm_context_t *context, const asm_token_t *tokens,
                                            ctool_u32 count, ctool_bool *handled) {
    ctool_bool positive = asm_string_equal_case(tokens[0].text, "ifdef");
    ctool_bool negative = asm_string_equal_case(tokens[0].text, "ifndef");
    ctool_bool otherwise = asm_string_equal_case(tokens[0].text, "else");
    ctool_bool end = asm_string_equal_case(tokens[0].text, "endif");
    asm_conditional_t *top;
    *handled = positive || negative || otherwise || end ? CTOOL_TRUE : CTOOL_FALSE;
    if (!*handled)
        return CTOOL_OK;
    if (positive || negative) {
        asm_symbol_t *symbol;
        ctool_bool defined;
        ctool_string_t qualified;
        ctool_status_t qualification;
        ctool_bool active = asm_condition_active(context);
        if (count != 2u || tokens[1].kind != ASM_TOKEN_IDENT) {
            asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_SYNTAX, tokens[0].line,
                     tokens[0].column, "conditional requires one definition name");
            return CTOOL_ERR_INPUT;
        }
        if (context->conditional_depth == 64u) {
            asm_fail(context, CTOOL_ERR_LIMIT, CTOOL_ASM_DIAG_SYNTAX, tokens[0].line,
                     tokens[0].column, "conditional nesting exceeds 64 levels");
            return CTOOL_ERR_LIMIT;
        }
        defined = CTOOL_FALSE;
        if (active) {
            qualification = asm_qualified_name(context, tokens[1].text, &qualified);
            if (qualification != CTOOL_OK) {
                asm_fail(context, qualification, CTOOL_ASM_DIAG_SYNTAX, tokens[1].line,
                         tokens[1].column, "conditional definition name cannot be resolved");
                return qualification;
            }
            symbol = asm_find_symbol(context, qualified);
            defined = symbol != (asm_symbol_t *)0 && symbol->declared &&
                              symbol->kind == ASM_SYMBOL_CONSTANT
                          ? CTOOL_TRUE
                          : CTOOL_FALSE;
        }
        top = &context->conditionals[context->conditional_depth++];
        top->parent_active = active;
        top->selected = negative ? !defined : defined;
        top->has_else = CTOOL_FALSE;
        return CTOOL_OK;
    }
    if (count != 1u || context->conditional_depth == context->conditional_base) {
        asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_SYNTAX, tokens[0].line, tokens[0].column,
                 "unmatched or malformed conditional terminator");
        return CTOOL_ERR_INPUT;
    }
    top = &context->conditionals[context->conditional_depth - 1u];
    if (otherwise) {
        if (top->has_else) {
            asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_SYNTAX, tokens[0].line,
                     tokens[0].column, "conditional has more than one else");
            return CTOOL_ERR_INPUT;
        }
        top->has_else = CTOOL_TRUE;
        top->selected = !top->selected;
    } else
        context->conditional_depth--;
    return CTOOL_OK;
}

ctool_status_t asm_parse_line(asm_context_t *context, const asm_token_t *tokens,
                                     ctool_u32 count) {
    ctool_u32 start = 0u;
    ctool_u32 end = count;
    if (count == 0u) {
        return CTOOL_OK;
    }
    if (tokens[0].kind == ASM_TOKEN_PREPROCESSOR) {
        ctool_bool handled;
        ctool_status_t conditional_status = asm_parse_conditional(context, tokens, count, &handled);
        if (handled)
            return conditional_status;
    }
    if (!asm_condition_active(context))
        return CTOOL_OK;
    if (tokens[0].kind == ASM_TOKEN_PREPROCESSOR) {
        asm_expr_t *definition;
        asm_symbol_t *symbol;
        ctool_u32 index = 2u;
        ctool_status_t status;
        if (asm_string_equal_case(tokens[0].text, "include") == CTOOL_TRUE) {
            if (count != 2u || tokens[1].kind != ASM_TOKEN_STRING) {
                asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_UNKNOWN_DIRECTIVE, tokens[0].line,
                         tokens[0].column, "%include requires one quoted logical path");
                return CTOOL_ERR_INPUT;
            }
            return asm_parse_include(context, &tokens[1]);
        }
        if (asm_string_equal_case(tokens[0].text, "define") == CTOOL_FALSE || count < 3u ||
            tokens[1].kind != ASM_TOKEN_IDENT) {
            asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_UNKNOWN_DIRECTIVE, tokens[0].line,
                     tokens[0].column, "unsupported Cupid ASM preprocessor directive");
            return CTOOL_ERR_INPUT;
        }
        status = asm_parse_expression(context, tokens, count, &index, &definition);
        if (status != CTOOL_OK) {
            return status;
        }
        if (index != count) {
            asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_INVALID_EXPRESSION,
                     tokens[index].line, tokens[index].column,
                     "%define requires one object expression");
            return CTOOL_ERR_INPUT;
        }
        return asm_define_symbol(context, &tokens[1], ASM_SYMBOL_CONSTANT, definition, &symbol);
    }
    if (tokens[0].kind == ASM_TOKEN_LEFT_BRACKET) {
        if (count < 3u || tokens[count - 1u].kind != ASM_TOKEN_RIGHT_BRACKET) {
            asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_SYNTAX, tokens[0].line,
                     tokens[0].column, "bracketed directive has no closing bracket");
            return CTOOL_ERR_INPUT;
        }
        start = 1u;
        end = count - 1u;
    }
    if (start == 0u && end >= 3u && tokens[0].kind == ASM_TOKEN_IDENT &&
        tokens[1].kind == ASM_TOKEN_IDENT &&
        asm_string_equal_case(tokens[1].text, "equ") == CTOOL_TRUE) {
        asm_expr_t *definition;
        asm_symbol_t *symbol;
        asm_statement_t *statement;
        ctool_u32 index = 2u;
        ctool_status_t status = asm_parse_expression(context, tokens, end, &index, &definition);
        if (status != CTOOL_OK) {
            return status;
        }
        if (index != end) {
            asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_INVALID_EXPRESSION,
                     tokens[index].line, tokens[index].column, "EQU requires one expression");
            return CTOOL_ERR_INPUT;
        }
        status = asm_define_symbol(context, &tokens[0], ASM_SYMBOL_ABSOLUTE, definition, &symbol);
        if (status != CTOOL_OK) {
            return status;
        }
        statement =
            asm_append_statement(context, ASM_STATEMENT_EQU, tokens[0].line, tokens[0].column);
        if (statement == (asm_statement_t *)0) {
            return context->failure_status;
        }
        statement->as.equ = symbol;
        symbol->section = statement->section;
        return CTOOL_OK;
    }
    if (start == 0u && count >= 2u && tokens[0].kind == ASM_TOKEN_IDENT &&
        tokens[1].kind == ASM_TOKEN_COLON) {
        ctool_status_t status = asm_parse_label(context, &tokens[0]);
        if (status != CTOOL_OK) {
            return status;
        }
        start = 2u;
        if (start == end) {
            return CTOOL_OK;
        }
    }
    if (start == 0u && count >= 2u && tokens[0].kind == ASM_TOKEN_IDENT &&
        tokens[1].kind == ASM_TOKEN_IDENT &&
        (asm_data_width(tokens[1].text) != 0u || asm_reserve_width(tokens[1].text) != 0u)) {
        ctool_status_t status = asm_parse_label(context, &tokens[0]);
        if (status != CTOOL_OK) {
            return status;
        }
        start = 1u;
    }
    if (tokens[start].kind != ASM_TOKEN_IDENT) {
        asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_SYNTAX, tokens[start].line,
                 tokens[start].column, "expected directive, label, or instruction");
        return CTOOL_ERR_INPUT;
    }
    if (asm_string_equal_case(tokens[start].text, "section") == CTOOL_TRUE ||
        asm_string_equal_case(tokens[start].text, "segment") == CTOOL_TRUE) {
        asm_section_t *section;
        if (start + 2u != end || tokens[start + 1u].kind != ASM_TOKEN_IDENT) {
            asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_INVALID_SECTION, tokens[start].line,
                     tokens[start].column, "SECTION requires one section name");
            return CTOOL_ERR_INPUT;
        }
        section = asm_get_section(context, tokens[start + 1u].text, tokens[start + 1u].line,
                                  tokens[start + 1u].column);
        if (section == (asm_section_t *)0) {
            return context->failure_status;
        }
        if (context->request->artifact == CTOOL_ASM_ARTIFACT_RAW) {
            if (context->raw_source_section != (asm_section_t *)0 &&
                context->raw_source_section != section) {
                asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_INVALID_SECTION,
                         tokens[start].line, tokens[start].column,
                         "raw output supports only one source section");
                return CTOOL_ERR_INPUT;
            }
            context->raw_source_section = section;
        }
        context->current_section = section;
        return CTOOL_OK;
    }
    if (asm_string_equal_case(tokens[start].text, "global") == CTOOL_TRUE ||
        asm_string_equal_case(tokens[start].text, "extern") == CTOOL_TRUE) {
        ctool_bool external = asm_string_equal_case(tokens[start].text, "extern");
        ctool_u32 index = start + 1u;
        if (index == end) {
            asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_SYNTAX, tokens[start].line,
                     tokens[start].column, "GLOBAL and EXTERN require at least one symbol");
            return CTOOL_ERR_INPUT;
        }
        while (index < end) {
            asm_symbol_t *symbol;
            if (tokens[index].kind != ASM_TOKEN_IDENT) {
                asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_SYNTAX, tokens[index].line,
                         tokens[index].column, "expected a symbol name in declaration");
                return CTOOL_ERR_INPUT;
            }
            symbol = asm_intern_symbol(context, tokens[index].text, tokens[index].line,
                                       tokens[index].column);
            if (symbol == (asm_symbol_t *)0) {
                return context->failure_status;
            }
            if (external == CTOOL_TRUE && symbol->declared == CTOOL_TRUE) {
                asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_DUPLICATE_SYMBOL,
                         tokens[index].line, tokens[index].column,
                         "defined Cupid ASM symbol cannot be external");
                return CTOOL_ERR_INPUT;
            }
            symbol->global = CTOOL_TRUE;
            if (external == CTOOL_TRUE) {
                symbol->external = CTOOL_TRUE;
            }
            index++;
            if (index < end && tokens[index].kind == ASM_TOKEN_COLON) {
                ctool_u32 colon = index;
                index++;
                if (index == end || tokens[index].kind != ASM_TOKEN_IDENT) {
                    asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_INVALID_SYMBOL_TYPE,
                             tokens[colon].line, tokens[colon].column,
                             "symbol type requires a name after colon");
                    return CTOOL_ERR_INPUT;
                }
                if (asm_string_equal_case(tokens[index].text, "function") == CTOOL_FALSE) {
                    asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_INVALID_SYMBOL_TYPE,
                             tokens[index].line, tokens[index].column,
                             "Cupid ASM supports only the function symbol type");
                    return CTOOL_ERR_INPUT;
                }
                symbol->function = CTOOL_TRUE;
                index++;
            }
            if (index == end) {
                break;
            }
            if (tokens[index].kind != ASM_TOKEN_COMMA) {
                asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_SYNTAX, tokens[index].line,
                         tokens[index].column, "expected comma between declared symbols");
                return CTOOL_ERR_INPUT;
            }
            index++;
            if (index == end) {
                asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_SYNTAX, tokens[index - 1u].line,
                         tokens[index - 1u].column, "expected symbol after declaration comma");
                return CTOOL_ERR_INPUT;
            }
        }
        return CTOOL_OK;
    }
    if (asm_string_equal_case(tokens[start].text, "bits") == CTOOL_TRUE) {
        if (start + 2u != end || tokens[start + 1u].kind != ASM_TOKEN_NUMBER ||
            (tokens[start + 1u].number != 16u && tokens[start + 1u].number != 32u)) {
            asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_INVALID_MODE, tokens[start].line,
                     tokens[start].column, "BITS requires 16 or 32");
            return CTOOL_ERR_INPUT;
        }
        context->mode = tokens[start + 1u].number == 16u ? CTOOL_X86_MODE_16 : CTOOL_X86_MODE_32;
        return CTOOL_OK;
    }
    if (asm_string_equal_case(tokens[start].text, "org") == CTOOL_TRUE) {
        asm_expr_t *expression;
        ctool_u64 origin;
        ctool_u32 index = start + 1u;
        ctool_status_t status;
        if (context->request->artifact != CTOOL_ASM_ARTIFACT_RAW) {
            asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_INVALID_ORIGIN, tokens[start].line,
                     tokens[start].column, "ORG is only valid for raw assembly output");
            return CTOOL_ERR_INPUT;
        }
        if (context->have_origin == CTOOL_TRUE) {
            asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_INVALID_ORIGIN, tokens[start].line,
                     tokens[start].column, "raw output accepts only one ORG directive");
            return CTOOL_ERR_INPUT;
        }
        status = asm_parse_expression(context, tokens, end, &index, &expression);
        if (status != CTOOL_OK || index != end) {
            asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_INVALID_ORIGIN, tokens[start].line,
                     tokens[start].column, "ORG requires one constant address");
            return CTOOL_ERR_INPUT;
        }
        status = asm_evaluate_expression(context, expression, 0u, CTOOL_TRUE, &origin);
        if (status != CTOOL_OK || origin > (ctool_u64)ASM_U32_MAX) {
            if (status == CTOOL_OK) {
                asm_fail(context, CTOOL_ERR_OVERFLOW, CTOOL_ASM_DIAG_INVALID_ORIGIN,
                         tokens[start].line, tokens[start].column,
                         "ORG address exceeds 32-bit range");
            }
            return status == CTOOL_OK ? CTOOL_ERR_OVERFLOW : status;
        }
        context->origin = (ctool_u32)origin;
        context->have_origin = CTOOL_TRUE;
        return CTOOL_OK;
    }
    if (asm_string_equal_case(tokens[start].text, "times") == CTOOL_TRUE) {
        asm_expr_t *repeat;
        ctool_u32 index = start + 1u;
        ctool_status_t status = asm_parse_expression(context, tokens, end, &index, &repeat);
        if (status != CTOOL_OK) {
            return status;
        }
        if (index >= end || tokens[index].kind != ASM_TOKEN_IDENT ||
            asm_data_width(tokens[index].text) == 0u) {
            asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_SYNTAX, tokens[start].line,
                     tokens[start].column, "TIMES requires a data directive in this profile");
            return CTOOL_ERR_INPUT;
        }
        return asm_parse_data(context, tokens, end, index, repeat);
    }
    if (asm_data_width(tokens[start].text) != 0u) {
        return asm_parse_data(context, tokens, end, start, (asm_expr_t *)0);
    }
    if (asm_reserve_width(tokens[start].text) != 0u) {
        return asm_parse_reserve(context, tokens, end, start);
    }
    if (asm_string_equal_case(tokens[start].text, "align") == CTOOL_TRUE) {
        return asm_parse_alignment(context, tokens, end, start);
    }
    if (end != count) {
        asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_UNKNOWN_DIRECTIVE, tokens[start].line,
                 tokens[start].column, "only BITS and ORG may use bracketed directive syntax");
        return CTOOL_ERR_INPUT;
    }
    return asm_parse_instruction(context, tokens, end, start);
}

ctool_status_t asm_parse_source_file(asm_context_t *context, const ctool_source_t *source) {
    const ctool_source_t *previous = context->source;
    ctool_string_t previous_path = context->active_path;
    ctool_u32 previous_base = context->conditional_base;
    ctool_u32 conditional_base = context->conditional_depth;
    ctool_u32 position = 0u;
    ctool_u32 line_number = 1u;
    ctool_status_t result = CTOOL_OK;
    if (context->include_depth == CTOOL_ASM_MAX_INCLUDE_DEPTH) {
        asm_fail(context, CTOOL_ERR_LIMIT, CTOOL_ASM_DIAG_INCLUDE_DEPTH, 0u, 0u,
                 "Cupid ASM include depth limit exceeded");
        return CTOOL_ERR_LIMIT;
    }
    context->include_stack[context->include_depth] = source->path;
    context->include_depth++;
    context->conditional_base = conditional_base;
    context->source = source;
    context->active_path = source->path.text;
    while (result == CTOOL_OK && position < source->contents.size) {
        ctool_u32 line_start = position;
        ctool_u32 line_size;
        asm_token_t *tokens = (asm_token_t *)0;
        ctool_u32 token_count = 0u;
        ctool_status_t status;
        while (position < source->contents.size &&
               source->contents.data[position] != (ctool_u8)'\n') {
            position++;
        }
        line_size = position - line_start;
        if (!asm_condition_active(context) &&
            !asm_conditional_line((const char *)(const void *)(source->contents.data + line_start),
                                  line_size)) {
            if (position < source->contents.size)
                position++;
            line_number++;
            continue;
        }
        status = line_size == 0u
                     ? CTOOL_OK
                     : ctool_arena_alloc_zero(ctool_job_arena(context->job), line_size,
                                              (ctool_u32)sizeof(*tokens), (ctool_u32)sizeof(void *),
                                              (void **)&tokens);
        if (status != CTOOL_OK) {
            asm_fail(context, status, CTOOL_ASM_DIAG_LIMIT, line_number, 1u,
                     "Cupid ASM line tokens exceed the job arena limit");
        } else {
            status = asm_tokenize_line(
                context, (const char *)(const void *)(source->contents.data + line_start),
                line_size, line_number, tokens, line_size, &token_count);
        }
        if (status == CTOOL_OK) {
            status = asm_parse_line(context, tokens, token_count);
        }
        if (status != CTOOL_OK) {
            result = status;
            break;
        }
        if (position < source->contents.size) {
            position++;
        }
        line_number++;
    }
    if (result == CTOOL_OK && context->conditional_depth != conditional_base) {
        asm_fail(context, CTOOL_ERR_INPUT, CTOOL_ASM_DIAG_SYNTAX, line_number, 1u,
                 "unterminated conditional in source file");
        result = CTOOL_ERR_INPUT;
    }
    context->conditional_depth = conditional_base;
    context->conditional_base = previous_base;
    context->source = previous;
    context->active_path = previous_path;
    context->include_depth--;
    return result;
}

ctool_status_t asm_parse_source(asm_context_t *context) {
    return asm_parse_source_file(context, context->source);
}

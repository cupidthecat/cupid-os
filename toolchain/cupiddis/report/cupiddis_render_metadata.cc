/**
 * @file cupiddis_render_metadata.cc
 * @brief Render object and image metadata for CupidDis.
 *
 * Prints headers, imports, sections, symbols, and relocations in the
 * text report.
 */

#include "cupiddis_internal.h"

static ctool_status_t dis_write(ctool_text_sink_t output, const void *data, ctool_u32 size) {
    if (size == 0u) {
        return CTOOL_OK;
    }
    return output.write(output.context, ctool_bytes(data, size));
}

ctool_status_t dis_literal(ctool_text_sink_t output, const char *text) {
    ctool_string_t value = ctool_string(text);
    return dis_write(output, value.data, value.size);
}

ctool_status_t dis_string(ctool_text_sink_t output, ctool_string_t text) {
    return dis_write(output, text.data, text.size);
}

static ctool_u32 dis_decimal_chars(char *output, ctool_u32 value) {
    char reverse[10];
    ctool_u32 count = 0u;
    ctool_u32 index;
    do {
        reverse[count] = (char)('0' + (char)(value % 10u));
        count++;
        value /= 10u;
    } while (value != 0u);
    for (index = 0u; index < count; index++) {
        output[index] = reverse[count - index - 1u];
    }
    return count;
}

ctool_status_t dis_decimal(ctool_text_sink_t output, ctool_u32 value) {
    char text[10];
    ctool_u32 count = dis_decimal_chars(text, value);
    return dis_write(output, text, count);
}

ctool_status_t dis_hex_fixed(ctool_text_sink_t output, ctool_u32 value, ctool_u32 digits) {
    static const char hex[] = "0123456789ABCDEF";
    char text[8];
    ctool_u32 index;
    for (index = 0u; index < digits; index++) {
        ctool_u32 shift = (digits - index - 1u) * 4u;
        text[index] = hex[(value >> shift) & 0x0fu];
    }
    return dis_write(output, text, digits);
}

static ctool_status_t dis_hex_compact(ctool_text_sink_t output, ctool_u32 value) {
    ctool_u32 digits = 1u;
    ctool_u32 probe = value;
    while (probe > 0x0fu) {
        digits++;
        probe >>= 4u;
    }
    return dis_hex_fixed(output, value, digits);
}

ctool_status_t dis_hex_u32(ctool_text_sink_t output, ctool_u32 value) {
    ctool_status_t status = dis_literal(output, "0x");
    return status == CTOOL_OK ? dis_hex_fixed(output, value, 8u) : status;
}

ctool_status_t dis_hex_value(ctool_text_sink_t output, ctool_u32 value) {
    ctool_status_t status = dis_literal(output, "0x");
    return status == CTOOL_OK ? dis_hex_compact(output, value) : status;
}

ctool_status_t dis_space(ctool_text_sink_t output) {
    return dis_literal(output, " ");
}

static const char *dis_file_type_name(ctool_u32 file_type) {
    if (file_type == (ctool_u32)CTOOL_ELF32_ET_REL) {
        return "REL";
    }
    if (file_type == (ctool_u32)CTOOL_ELF32_ET_EXEC) {
        return "EXEC";
    }
    return "UNKNOWN";
}

static const char *dis_section_type_name(ctool_u32 type) {
    switch (type) {
        case DIS_ELF32_SHT_NULL:
            return "NULL";
        case CTOOL_ELF32_SHT_PROGBITS:
            return "PROGBITS";
        case DIS_ELF32_SHT_SYMTAB:
            return "SYMTAB";
        case DIS_ELF32_SHT_STRTAB:
            return "STRTAB";
        case CTOOL_ELF32_SHT_NOBITS:
            return "NOBITS";
        case DIS_ELF32_SHT_REL:
            return "REL";
        default:
            return "UNKNOWN";
    }
}

static const char *dis_program_type_name(ctool_u32 type) {
    if (type == CTOOL_ELF32_PT_LOAD) {
        return "LOAD";
    }
    if (type == CTOOL_ELF32_PT_TLS) {
        return "TLS";
    }
    if (type == DIS_ELF32_PT_GNU_STACK) {
        return "GNU_STACK";
    }
    return "UNKNOWN";
}

static const char *dis_binding_name(ctool_u32 binding) {
    switch (binding) {
        case CTOOL_ELF32_BIND_LOCAL:
            return "LOCAL";
        case CTOOL_ELF32_BIND_GLOBAL:
            return "GLOBAL";
        case CTOOL_ELF32_BIND_WEAK:
            return "WEAK";
        default:
            return "UNKNOWN";
    }
}

static const char *dis_symbol_type_name(ctool_u32 type) {
    switch (type) {
        case CTOOL_ELF32_SYMBOL_NOTYPE:
            return "NOTYPE";
        case CTOOL_ELF32_SYMBOL_OBJECT:
            return "OBJECT";
        case CTOOL_ELF32_SYMBOL_FUNCTION:
            return "FUNC";
        case CTOOL_ELF32_SYMBOL_SECTION:
            return "SECTION";
        case CTOOL_ELF32_SYMBOL_FILE:
            return "FILE";
        case CTOOL_ELF32_SYMBOL_COMMON:
            return "COMMON";
        case CTOOL_ELF32_SYMBOL_TLS:
            return "TLS";
        default:
            return "UNKNOWN";
    }
}

static const char *dis_visibility_name(ctool_u32 visibility) {
    switch (visibility) {
        case CTOOL_ELF32_VIS_DEFAULT:
            return "DEFAULT";
        case CTOOL_ELF32_VIS_INTERNAL:
            return "INTERNAL";
        case CTOOL_ELF32_VIS_HIDDEN:
            return "HIDDEN";
        case CTOOL_ELF32_VIS_PROTECTED:
            return "PROTECTED";
        default:
            return "UNKNOWN";
    }
}

static const char *dis_relocation_name(ctool_u32 type) {
    if (type == CTOOL_ELF32_R_386_32) {
        return "R_386_32";
    }
    if (type == CTOOL_ELF32_R_386_PC32) {
        return "R_386_PC32";
    }
    return "R_386_UNKNOWN";
}

const ctool_elf32_section_t *dis_section(const ctool_elf32_object_t *object,
                                                ctool_u32 file_index) {
    if (file_index >= object->section_count) {
        return (const ctool_elf32_section_t *)0;
    }
    return &object->sections[file_index];
}

const ctool_elf32_symbol_t *dis_symbol(const ctool_elf32_object_t *object,
                                              ctool_u32 file_index) {
    if (file_index >= object->symbol_count) {
        return (const ctool_elf32_symbol_t *)0;
    }
    return &object->symbols[file_index];
}

static ctool_status_t dis_render_pe32_header(const ctool_dis_report_t *report,
                                             ctool_text_sink_t output) {
    const ctool_pe32_image_t *image = &report->pe32;
    ctool_status_t status = dis_literal(output, "PE32 i386 entry=");
    if (status == CTOOL_OK) {
        status = dis_hex_u32(output, image->entry_point);
    }
    if (status == CTOOL_OK) {
        status = dis_literal(output, " image-base=");
    }
    if (status == CTOOL_OK) {
        status = dis_hex_u32(output, image->image_base);
    }
    if (status == CTOOL_OK) {
        status = dis_literal(output, " sections=");
    }
    if (status == CTOOL_OK) {
        status = dis_decimal(output, image->section_count);
    }
    if (status == CTOOL_OK) {
        status = dis_literal(output, " imports=");
    }
    if (status == CTOOL_OK) {
        status = dis_decimal(output, image->import_count);
    }
    if (status == CTOOL_OK) {
        status = dis_literal(output, " libraries=");
    }
    if (status == CTOOL_OK) {
        status = dis_decimal(output, image->import_library_count);
    }
    if (status == CTOOL_OK) {
        status = dis_literal(output, " image-size=");
    }
    if (status == CTOOL_OK) {
        status = dis_hex_u32(output, image->image_size);
    }
    if (status == CTOOL_OK) {
        status = dis_literal(output, " headers-size=");
    }
    if (status == CTOOL_OK) {
        status = dis_hex_u32(output, image->headers_size);
    }
    if (status == CTOOL_OK) {
        status = dis_literal(output, "\n");
    }
    if (status == CTOOL_OK && image->import_count != 0u) {
        status = dis_literal(output, "[directories]\nimport rva=");
    }
    if (status == CTOOL_OK && image->import_count != 0u) {
        status = dis_hex_u32(output, image->import_directory_rva);
    }
    if (status == CTOOL_OK && image->import_count != 0u) {
        status = dis_literal(output, " size=");
    }
    if (status == CTOOL_OK && image->import_count != 0u) {
        status = dis_hex_u32(output, image->import_directory_size);
    }
    if (status == CTOOL_OK && image->import_count != 0u) {
        status = dis_literal(output, "\niat rva=");
    }
    if (status == CTOOL_OK && image->import_count != 0u) {
        status = dis_hex_u32(output, image->iat_directory_rva);
    }
    if (status == CTOOL_OK && image->import_count != 0u) {
        status = dis_literal(output, " size=");
    }
    if (status == CTOOL_OK && image->import_count != 0u) {
        status = dis_hex_u32(output, image->iat_directory_size);
    }
    if (status == CTOOL_OK && image->import_count != 0u) {
        status = dis_literal(output, "\n");
    }
    return status;
}

ctool_status_t dis_render_header(const ctool_dis_report_t *report,
                                        ctool_text_sink_t output) {
    if (report->input == CTOOL_DIS_INPUT_PE32) {
        return dis_render_pe32_header(report, output);
    }
    const ctool_elf32_object_t *object = &report->elf32;
    ctool_status_t status = dis_literal(output, "ELF32 ");
    if (status == CTOOL_OK) {
        status = dis_literal(output, dis_file_type_name((ctool_u32)object->file_type));
    }
    if (status == CTOOL_OK) {
        status = dis_literal(output, " i386 entry=");
    }
    if (status == CTOOL_OK) {
        status = dis_hex_u32(output, object->entry_point);
    }
    if (status == CTOOL_OK) {
        status = dis_literal(output, " flags=");
    }
    if (status == CTOOL_OK) {
        status = dis_hex_u32(output, object->flags);
    }
    if (status == CTOOL_OK) {
        status = dis_literal(output, " phnum=");
    }
    if (status == CTOOL_OK) {
        status = dis_decimal(output, object->program_header_count);
    }
    if (status == CTOOL_OK) {
        status = dis_literal(output, " shnum=");
    }
    if (status == CTOOL_OK) {
        status = dis_decimal(output, object->section_count);
    }
    if (status == CTOOL_OK) {
        status = dis_literal(output, "\n");
    }
    if (status == CTOOL_OK && object->program_header_count != 0u) {
        ctool_u32 index;
        status = dis_literal(output, "[program headers]\n");
        for (index = 0u; status == CTOOL_OK && index < object->program_header_count; index++) {
            const ctool_elf32_program_header_t *header = &object->program_headers[index];
            status = dis_literal(output, "[");
            if (status == CTOOL_OK) {
                status = dis_decimal(output, header->file_index);
            }
            if (status == CTOOL_OK) {
                status = dis_literal(output, "] ");
            }
            if (status == CTOOL_OK) {
                status = dis_literal(output, dis_program_type_name(header->type));
            }
            if (status == CTOOL_OK) {
                status = dis_literal(output, " off=");
            }
            if (status == CTOOL_OK) {
                status = dis_hex_u32(output, header->file_offset);
            }
            if (status == CTOOL_OK) {
                status = dis_literal(output, " vaddr=");
            }
            if (status == CTOOL_OK) {
                status = dis_hex_u32(output, header->virtual_address);
            }
            if (status == CTOOL_OK) {
                status = dis_literal(output, " filesz=");
            }
            if (status == CTOOL_OK) {
                status = dis_hex_u32(output, header->file_size);
            }
            if (status == CTOOL_OK) {
                status = dis_literal(output, " memsz=");
            }
            if (status == CTOOL_OK) {
                status = dis_hex_u32(output, header->memory_size);
            }
            if (status == CTOOL_OK) {
                status = dis_literal(output, " flags=");
            }
            if (status == CTOOL_OK && (header->flags & 4u) != 0u) {
                status = dis_literal(output, "R");
            }
            if (status == CTOOL_OK && (header->flags & 2u) != 0u) {
                status = dis_literal(output, "W");
            }
            if (status == CTOOL_OK && (header->flags & 1u) != 0u) {
                status = dis_literal(output, "X");
            }
            if (status == CTOOL_OK) {
                status = dis_literal(output, " align=");
            }
            if (status == CTOOL_OK) {
                status = dis_decimal(output, header->alignment);
            }
            if (status == CTOOL_OK) {
                status = dis_literal(output, "\n");
            }
        }
    }
    return status;
}

static ctool_status_t dis_render_pe32_sections(const ctool_dis_report_t *report,
                                               ctool_text_sink_t output) {
    ctool_u32 index;
    ctool_status_t status = dis_literal(output, "[sections]\n");
    for (index = 0u; status == CTOOL_OK && index < report->pe32.section_count; index++) {
        const ctool_pe32_section_t *section = &report->pe32.sections[index];
        status = dis_literal(output, "[");
        if (status == CTOOL_OK) {
            status = dis_decimal(output, section->file_index);
        }
        if (status == CTOOL_OK) {
            status = dis_literal(output, "] ");
        }
        if (status == CTOOL_OK) {
            status = dis_string(output, section->name);
        }
        if (status == CTOOL_OK) {
            status = dis_literal(output, " flags=");
        }
        if (status == CTOOL_OK && (section->characteristics & CTOOL_PE32_SCN_READ) != 0u) {
            status = dis_literal(output, "R");
        }
        if (status == CTOOL_OK && (section->characteristics & CTOOL_PE32_SCN_WRITE) != 0u) {
            status = dis_literal(output, "W");
        }
        if (status == CTOOL_OK && (section->characteristics & CTOOL_PE32_SCN_EXECUTE) != 0u) {
            status = dis_literal(output, "X");
        }
        if (status == CTOOL_OK) {
            status = dis_literal(output, " rva=");
        }
        if (status == CTOOL_OK) {
            status = dis_hex_u32(output, section->virtual_address);
        }
        if (status == CTOOL_OK) {
            status = dis_literal(output, " vaddr=");
        }
        if (status == CTOOL_OK) {
            status = dis_hex_u32(output, report->pe32.image_base + section->virtual_address);
        }
        if (status == CTOOL_OK) {
            status = dis_literal(output, " vsize=");
        }
        if (status == CTOOL_OK) {
            status = dis_hex_u32(output, section->virtual_size);
        }
        if (status == CTOOL_OK) {
            status = dis_literal(output, " off=");
        }
        if (status == CTOOL_OK) {
            status = dis_hex_u32(output, section->file_offset);
        }
        if (status == CTOOL_OK) {
            status = dis_literal(output, " rawsize=");
        }
        if (status == CTOOL_OK) {
            status = dis_hex_u32(output, section->file_size);
        }
        if (status == CTOOL_OK) {
            status = dis_literal(output, "\n");
        }
    }
    return status;
}

ctool_status_t dis_render_sections(const ctool_dis_report_t *report,
                                          ctool_text_sink_t output) {
    if (report->input == CTOOL_DIS_INPUT_PE32) {
        return dis_render_pe32_sections(report, output);
    }
    const ctool_elf32_object_t *object = &report->elf32;
    ctool_u32 index;
    ctool_status_t status = dis_literal(output, "[sections]\n");
    for (index = 0u; status == CTOOL_OK && index < object->section_count; index++) {
        const ctool_elf32_section_t *section = &object->sections[index];
        status = dis_literal(output, "[");
        if (status == CTOOL_OK) {
            status = dis_decimal(output, section->file_index);
        }
        if (status == CTOOL_OK) {
            status = dis_literal(output, "] ");
        }
        if (status == CTOOL_OK) {
            status = section->name.size == 0u ? dis_literal(output, "<null>")
                                              : dis_string(output, section->name);
        }
        if (status == CTOOL_OK) {
            status = dis_literal(output, " type=");
        }
        if (status == CTOOL_OK) {
            status = dis_literal(output, dis_section_type_name(section->type));
        }
        if (status == CTOOL_OK) {
            status = dis_literal(output, " flags=");
        }
        if (status == CTOOL_OK && (section->flags & CTOOL_ELF32_SHF_WRITE) != 0u) {
            status = dis_literal(output, "W");
        }
        if (status == CTOOL_OK && (section->flags & CTOOL_ELF32_SHF_ALLOC) != 0u) {
            status = dis_literal(output, "A");
        }
        if (status == CTOOL_OK && (section->flags & CTOOL_ELF32_SHF_EXECINSTR) != 0u) {
            status = dis_literal(output, "X");
        }
        if (status == CTOOL_OK && (section->flags & CTOOL_ELF32_SHF_MERGE) != 0u) {
            status = dis_literal(output, "M");
        }
        if (status == CTOOL_OK && (section->flags & CTOOL_ELF32_SHF_STRINGS) != 0u) {
            status = dis_literal(output, "S");
        }
        if (status == CTOOL_OK && section->flags == 0u) {
            status = dis_literal(output, "-");
        }
        if (status == CTOOL_OK) {
            status = dis_literal(output, " addr=");
        }
        if (status == CTOOL_OK) {
            status = dis_hex_u32(output, section->address);
        }
        if (status == CTOOL_OK) {
            status = dis_literal(output, " off=");
        }
        if (status == CTOOL_OK) {
            status = dis_hex_u32(output, section->file_offset);
        }
        if (status == CTOOL_OK) {
            status = dis_literal(output, " size=");
        }
        if (status == CTOOL_OK) {
            status = dis_hex_u32(output, section->size);
        }
        if (status == CTOOL_OK) {
            status = dis_literal(output, " align=");
        }
        if (status == CTOOL_OK) {
            status = dis_decimal(output, section->alignment);
        }
        if (status == CTOOL_OK) {
            status = dis_literal(output, "\n");
        }
    }
    return status;
}

ctool_status_t dis_render_imports(const ctool_dis_report_t *report,
                                         ctool_text_sink_t output) {
    ctool_u32 index;
    ctool_status_t status = dis_literal(output, "[imports]\n");
    for (index = 0u; status == CTOOL_OK && index < report->pe32.import_count; index++) {
        const ctool_pe32_import_t *import = &report->pe32.imports[index];
        status = dis_literal(output, "[");
        if (status == CTOOL_OK) {
            status = dis_decimal(output, import->file_index);
        }
        if (status == CTOOL_OK) {
            status = dis_literal(output, "] ");
        }
        if (status == CTOOL_OK) {
            status = dis_string(output, import->library_name);
        }
        if (status == CTOOL_OK) {
            status = dis_literal(output, "!");
        }
        if (status == CTOOL_OK) {
            status = dis_string(output, import->procedure_name);
        }
        if (status == CTOOL_OK) {
            status = dis_literal(output, " lookup=");
        }
        if (status == CTOOL_OK) {
            status = dis_hex_u32(output, import->lookup_rva);
        }
        if (status == CTOOL_OK) {
            status = dis_literal(output, " iat=");
        }
        if (status == CTOOL_OK) {
            status = dis_hex_u32(output, import->iat_rva);
        }
        if (status == CTOOL_OK) {
            status = dis_literal(output, "\n");
        }
    }
    return status;
}

static ctool_status_t dis_render_symbol_section(const ctool_elf32_object_t *object,
                                                const ctool_elf32_symbol_t *symbol,
                                                ctool_text_sink_t output) {
    const ctool_elf32_section_t *section;
    switch (symbol->placement) {
        case CTOOL_ELF32_SYMBOL_UNDEFINED:
            return dis_literal(output, "UND");
        case CTOOL_ELF32_SYMBOL_ABSOLUTE:
            return dis_literal(output, "ABS");
        case CTOOL_ELF32_SYMBOL_COMMON_STORAGE:
            return dis_literal(output, "COMMON");
        case CTOOL_ELF32_SYMBOL_RESERVED:
            return dis_literal(output, "RESERVED");
        case CTOOL_ELF32_SYMBOL_DEFINED:
            section = dis_section(object, symbol->section_file_index);
            if (section == (const ctool_elf32_section_t *)0) {
                return dis_literal(output, "<bad-section>");
            }
            if (section->name.size == 0u) {
                return dis_literal(output, "<null>");
            }
            return dis_string(output, section->name);
        default:
            return dis_literal(output, "UNKNOWN");
    }
}

ctool_status_t dis_render_symbols(const ctool_dis_report_t *report,
                                         ctool_text_sink_t output) {
    const ctool_elf32_object_t *object = &report->elf32;
    ctool_u32 index;
    ctool_status_t status = dis_literal(output, "[symbols]\n");
    for (index = 0u; status == CTOOL_OK && index < object->symbol_count; index++) {
        const ctool_elf32_symbol_t *symbol = &object->symbols[index];
        status = dis_literal(output, "[");
        if (status == CTOOL_OK) {
            status = dis_decimal(output, symbol->file_index);
        }
        if (status == CTOOL_OK) {
            status = dis_literal(output, "] ");
        }
        if (status == CTOOL_OK) {
            status = dis_hex_u32(output, symbol->value);
        }
        if (status == CTOOL_OK) {
            status = dis_literal(output, " size=");
        }
        if (status == CTOOL_OK) {
            status = dis_decimal(output, symbol->size);
        }
        if (status == CTOOL_OK) {
            status = dis_space(output);
        }
        if (status == CTOOL_OK) {
            status = dis_literal(output, dis_binding_name(symbol->binding));
        }
        if (status == CTOOL_OK) {
            status = dis_space(output);
        }
        if (status == CTOOL_OK) {
            status = dis_literal(output, dis_symbol_type_name(symbol->type));
        }
        if (status == CTOOL_OK) {
            status = dis_space(output);
        }
        if (status == CTOOL_OK) {
            status = dis_literal(output, dis_visibility_name(symbol->visibility));
        }
        if (status == CTOOL_OK) {
            status = dis_space(output);
        }
        if (status == CTOOL_OK) {
            status = dis_render_symbol_section(object, symbol, output);
        }
        if (status == CTOOL_OK) {
            status = dis_space(output);
        }
        if (status == CTOOL_OK) {
            status = symbol->name.size == 0u ? dis_literal(output, "<anonymous>")
                                             : dis_string(output, symbol->name);
        }
        if (status == CTOOL_OK) {
            status = dis_literal(output, "\n");
        }
    }
    return status;
}

ctool_status_t dis_render_symbol_addend(ctool_text_sink_t output,
                                               const ctool_elf32_object_t *object,
                                               const ctool_elf32_symbol_t *symbol,
                                               ctool_bool addend_known, ctool_i32 addend) {
    ctool_status_t status;
    if (symbol == (const ctool_elf32_symbol_t *)0) {
        status = dis_literal(output, "<symbol>");
    } else if (symbol->name.size != 0u) {
        status = dis_string(output, symbol->name);
    } else if (symbol->type == CTOOL_ELF32_SYMBOL_SECTION &&
               symbol->placement == CTOOL_ELF32_SYMBOL_DEFINED) {
        const ctool_elf32_section_t *section = dis_section(object, symbol->section_file_index);
        status = section == (const ctool_elf32_section_t *)0 || section->name.size == 0u
                     ? dis_literal(output, "<section>")
                     : dis_string(output, section->name);
    } else {
        status = dis_literal(output, "<symbol>");
    }
    if (status != CTOOL_OK || addend_known == CTOOL_FALSE || addend == 0) {
        return status;
    }
    status = dis_literal(output, addend < 0 ? "-" : "+");
    if (status != CTOOL_OK) {
        return status;
    }
    if (addend < 0) {
        ctool_u32 magnitude = (ctool_u32)(-(addend + 1)) + 1u;
        return dis_decimal(output, magnitude);
    }
    return dis_decimal(output, (ctool_u32)addend);
}

ctool_status_t dis_render_relocations(const ctool_dis_report_t *report,
                                             ctool_text_sink_t output) {
    const ctool_elf32_object_t *object = &report->elf32;
    ctool_u32 index;
    ctool_status_t status = dis_literal(output, "[relocations]\n");
    for (index = 0u; status == CTOOL_OK && index < report->relocation_order_count; index++) {
        const ctool_elf32_relocation_t *relocation =
            &object->relocations[report->relocation_order[index]];
        const ctool_elf32_section_t *relocation_section =
            dis_section(object, relocation->relocation_section_file_index);
        const ctool_elf32_section_t *target =
            dis_section(object, relocation->target_section_file_index);
        const ctool_elf32_symbol_t *symbol_value =
            dis_symbol(object, relocation->symbol_file_index);
        status = dis_literal(output, "[");
        if (status == CTOOL_OK) {
            status = relocation_section == (const ctool_elf32_section_t *)0 ||
                             relocation_section->name.size == 0u
                         ? dis_literal(output, "<rel>")
                         : dis_string(output, relocation_section->name);
        }
        if (status == CTOOL_OK) {
            status = dis_literal(output, ":");
        }
        if (status == CTOOL_OK) {
            status = dis_decimal(output, relocation->entry_index);
        }
        if (status == CTOOL_OK) {
            status = dis_literal(output, "] ");
        }
        if (status == CTOOL_OK) {
            status = target == (const ctool_elf32_section_t *)0 || target->name.size == 0u
                         ? dis_literal(output, "<target>")
                         : dis_string(output, target->name);
        }
        if (status == CTOOL_OK) {
            status = dis_literal(output, "+");
        }
        if (status == CTOOL_OK) {
            status = dis_hex_u32(output, relocation->offset);
        }
        if (status == CTOOL_OK) {
            status = dis_space(output);
        }
        if (status == CTOOL_OK) {
            status = dis_literal(output, dis_relocation_name(relocation->type));
        }
        if (status == CTOOL_OK) {
            status = dis_space(output);
        }
        if (status == CTOOL_OK) {
            status = dis_render_symbol_addend(output, object, symbol_value,
                                              relocation->addend_known, relocation->addend);
        }
        if (status == CTOOL_OK) {
            status = dis_literal(output, "\n");
        }
    }
    return status;
}

ctool_status_t dis_render_nm(const ctool_dis_report_t *report, ctool_text_sink_t output) {
    const ctool_elf32_object_t *object = &report->elf32;
    ctool_u32 index;
    ctool_status_t status = CTOOL_OK;
    for (index = 0u; status == CTOOL_OK && index < report->symbol_order_count; index++) {
        const ctool_elf32_symbol_t *symbol = &object->symbols[report->symbol_order[index]];
        char type = dis_nm_type(object, symbol);
        status = symbol->placement == CTOOL_ELF32_SYMBOL_UNDEFINED
                     ? dis_literal(output, "        ")
                     : dis_hex_fixed(output, dis_symbol_address(object, symbol), 8u);
        if (status == CTOOL_OK) {
            status = dis_space(output);
        }
        if (status == CTOOL_OK) {
            status = dis_write(output, &type, 1u);
        }
        if (status == CTOOL_OK) {
            status = dis_space(output);
        }
        if (status == CTOOL_OK) {
            status = dis_string(output, symbol->name);
        }
        if (status == CTOOL_OK) {
            status = dis_literal(output, "\n");
        }
    }
    return status;
}

/**
 * @file cupiddis_order.cc
 * @brief Prepare deterministic report order for CupidDis.
 *
 * Sorts symbols, relocation sites, functions, and raw labels for
 * inspection and rendering.
 */

#include "cupiddis_internal.h"

char dis_nm_type(const ctool_elf32_object_t *object, const ctool_elf32_symbol_t *symbol) {
    char type;
    const ctool_elf32_section_t *section;
    if (symbol->placement == CTOOL_ELF32_SYMBOL_UNDEFINED) {
        if (symbol->binding != CTOOL_ELF32_BIND_WEAK) {
            return 'U';
        }
        return symbol->type == CTOOL_ELF32_SYMBOL_OBJECT ||
                       symbol->type == CTOOL_ELF32_SYMBOL_COMMON ||
                       symbol->type == CTOOL_ELF32_SYMBOL_TLS
                   ? 'v'
                   : 'w';
    }
    if (symbol->placement == CTOOL_ELF32_SYMBOL_COMMON_STORAGE) {
        return 'C';
    }
    if (symbol->placement == CTOOL_ELF32_SYMBOL_ABSOLUTE) {
        type = 'A';
    } else {
        section = dis_section(object, symbol->section_file_index);
        if (section == (const ctool_elf32_section_t *)0) {
            type = '?';
        } else if ((section->flags & CTOOL_ELF32_SHF_EXECINSTR) != 0u ||
                   symbol->type == CTOOL_ELF32_SYMBOL_FUNCTION) {
            type = 'T';
        } else if (section->type == CTOOL_ELF32_SHT_NOBITS) {
            type = 'B';
        } else if ((section->flags & CTOOL_ELF32_SHF_WRITE) != 0u) {
            type = 'D';
        } else {
            type = 'R';
        }
    }
    if (symbol->binding == CTOOL_ELF32_BIND_WEAK) {
        return symbol->type == CTOOL_ELF32_SYMBOL_OBJECT ||
                       symbol->type == CTOOL_ELF32_SYMBOL_COMMON ||
                       symbol->type == CTOOL_ELF32_SYMBOL_TLS
                   ? 'V'
                   : 'W';
    }
    if (symbol->binding == CTOOL_ELF32_BIND_LOCAL && type >= 'A' && type <= 'Z') {
        return (char)(type + ('a' - 'A'));
    }
    return type;
}

static ctool_bool dis_nm_before(const ctool_elf32_object_t *object, ctool_u32 left,
                                ctool_u32 right) {
    const ctool_elf32_symbol_t *left_symbol = &object->symbols[left];
    const ctool_elf32_symbol_t *right_symbol = &object->symbols[right];
    ctool_u32 left_address = dis_symbol_address(object, left_symbol);
    ctool_u32 right_address = dis_symbol_address(object, right_symbol);
    if (left_address != right_address) {
        return left_address < right_address ? CTOOL_TRUE : CTOOL_FALSE;
    }
    return left_symbol->file_index < right_symbol->file_index ? CTOOL_TRUE : CTOOL_FALSE;
}

static void dis_index_swap(ctool_u32 *left, ctool_u32 *right) {
    ctool_u32 temporary = *left;
    *left = *right;
    *right = temporary;
}

static void dis_nm_sift(const ctool_elf32_object_t *object, ctool_u32 *indices, ctool_u32 root,
                        ctool_u32 count) {
    while (count > 1u && root <= (count - 2u) / 2u) {
        ctool_u32 child = root * 2u + 1u;
        if (child + 1u < count &&
            dis_nm_before(object, indices[child], indices[child + 1u]) == CTOOL_TRUE) {
            child++;
        }
        if (dis_nm_before(object, indices[root], indices[child]) == CTOOL_FALSE) {
            return;
        }
        dis_index_swap(&indices[root], &indices[child]);
        root = child;
    }
}

static void dis_sort_nm(const ctool_elf32_object_t *object, ctool_u32 *indices, ctool_u32 count) {
    ctool_u32 index = count / 2u;
    ctool_u32 end = count;
    while (index != 0u) {
        index--;
        dis_nm_sift(object, indices, index, count);
    }
    while (end > 1u) {
        dis_index_swap(&indices[0], &indices[end - 1u]);
        end--;
        dis_nm_sift(object, indices, 0u, end);
    }
}

static ctool_bool dis_relocation_before(const ctool_elf32_object_t *object, ctool_u32 left,
                                        ctool_u32 right) {
    const ctool_elf32_relocation_t *left_relocation = &object->relocations[left];
    const ctool_elf32_relocation_t *right_relocation = &object->relocations[right];
    if (left_relocation->relocation_section_file_index !=
        right_relocation->relocation_section_file_index) {
        return left_relocation->relocation_section_file_index <
                       right_relocation->relocation_section_file_index
                   ? CTOOL_TRUE
                   : CTOOL_FALSE;
    }
    if (left_relocation->entry_index != right_relocation->entry_index) {
        return left_relocation->entry_index < right_relocation->entry_index ? CTOOL_TRUE
                                                                            : CTOOL_FALSE;
    }
    return left < right ? CTOOL_TRUE : CTOOL_FALSE;
}

static void dis_relocation_sift(const ctool_elf32_object_t *object, ctool_u32 *indices,
                                ctool_u32 root, ctool_u32 count) {
    while (count > 1u && root <= (count - 2u) / 2u) {
        ctool_u32 child = root * 2u + 1u;
        if (child + 1u < count &&
            dis_relocation_before(object, indices[child], indices[child + 1u]) == CTOOL_TRUE) {
            child++;
        }
        if (dis_relocation_before(object, indices[root], indices[child]) == CTOOL_FALSE) {
            return;
        }
        dis_index_swap(&indices[root], &indices[child]);
        root = child;
    }
}

static void dis_sort_relocations(const ctool_elf32_object_t *object, ctool_u32 *indices,
                                 ctool_u32 count) {
    ctool_u32 index = count / 2u;
    ctool_u32 end = count;
    while (index != 0u) {
        index--;
        dis_relocation_sift(object, indices, index, count);
    }
    while (end > 1u) {
        dis_index_swap(&indices[0], &indices[end - 1u]);
        end--;
        dis_relocation_sift(object, indices, 0u, end);
    }
}

static ctool_bool dis_relocation_site_before(const ctool_elf32_object_t *object, ctool_u32 left,
                                             ctool_u32 right) {
    const ctool_elf32_relocation_t *left_relocation = &object->relocations[left];
    const ctool_elf32_relocation_t *right_relocation = &object->relocations[right];
    if (object->file_type == CTOOL_ELF32_ET_EXEC &&
        left_relocation->offset != right_relocation->offset) {
        return left_relocation->offset < right_relocation->offset ? CTOOL_TRUE : CTOOL_FALSE;
    }
    if (left_relocation->target_section_file_index != right_relocation->target_section_file_index) {
        return left_relocation->target_section_file_index <
                       right_relocation->target_section_file_index
                   ? CTOOL_TRUE
                   : CTOOL_FALSE;
    }
    if (object->file_type == CTOOL_ELF32_ET_REL &&
        left_relocation->offset != right_relocation->offset) {
        return left_relocation->offset < right_relocation->offset ? CTOOL_TRUE : CTOOL_FALSE;
    }
    return left < right ? CTOOL_TRUE : CTOOL_FALSE;
}

static void dis_relocation_site_sift(const ctool_elf32_object_t *object, ctool_u32 *indices,
                                     ctool_u32 root, ctool_u32 count) {
    while (count > 1u && root <= (count - 2u) / 2u) {
        ctool_u32 child = root * 2u + 1u;
        if (child + 1u < count &&
            dis_relocation_site_before(object, indices[child], indices[child + 1u]) == CTOOL_TRUE) {
            child++;
        }
        if (dis_relocation_site_before(object, indices[root], indices[child]) == CTOOL_FALSE) {
            return;
        }
        dis_index_swap(&indices[root], &indices[child]);
        root = child;
    }
}

static void dis_sort_relocation_sites(const ctool_elf32_object_t *object, ctool_u32 *indices,
                                      ctool_u32 count) {
    ctool_u32 index = count / 2u;
    ctool_u32 end = count;
    while (index != 0u) {
        index--;
        dis_relocation_site_sift(object, indices, index, count);
    }
    while (end > 1u) {
        dis_index_swap(&indices[0], &indices[end - 1u]);
        end--;
        dis_relocation_site_sift(object, indices, 0u, end);
    }
}

static ctool_bool dis_raw_label_before(const ctool_dis_report_t *report, ctool_u32 left,
                                       ctool_u32 right) {
    if (report->labels[left].address != report->labels[right].address) {
        return report->labels[left].address < report->labels[right].address ? CTOOL_TRUE
                                                                            : CTOOL_FALSE;
    }
    return left < right ? CTOOL_TRUE : CTOOL_FALSE;
}

static void dis_raw_label_sift(const ctool_dis_report_t *report, ctool_u32 *indices, ctool_u32 root,
                               ctool_u32 count) {
    while (count > 1u && root <= (count - 2u) / 2u) {
        ctool_u32 child = root * 2u + 1u;
        if (child + 1u < count &&
            dis_raw_label_before(report, indices[child], indices[child + 1u]) == CTOOL_TRUE) {
            child++;
        }
        if (dis_raw_label_before(report, indices[root], indices[child]) == CTOOL_FALSE) {
            return;
        }
        dis_index_swap(&indices[root], &indices[child]);
        root = child;
    }
}

static void dis_sort_raw_labels(const ctool_dis_report_t *report, ctool_u32 *indices,
                                ctool_u32 count) {
    ctool_u32 index = count / 2u;
    ctool_u32 end = count;
    while (index != 0u) {
        index--;
        dis_raw_label_sift(report, indices, index, count);
    }
    while (end > 1u) {
        dis_index_swap(&indices[0], &indices[end - 1u]);
        end--;
        dis_raw_label_sift(report, indices, 0u, end);
    }
}

ctool_status_t dis_prepare_raw_label_order(ctool_job_t *job, ctool_dis_report_t *report) {
    ctool_u32 *order = (ctool_u32 *)0;
    ctool_u32 index;
    ctool_u32 count = 0u;
    ctool_status_t status;
    if (report->label_count == 0u) {
        return CTOOL_OK;
    }
    status = ctool_arena_alloc_zero(ctool_job_arena(job), report->label_count,
                                    (ctool_u32)sizeof(ctool_u32), (ctool_u32)sizeof(ctool_u32),
                                    (void **)&order);
    if (status != CTOOL_OK) {
        return status;
    }
    for (index = 0u; index < report->label_count; index++) {
        if (report->labels[index].name.size != 0u) {
            order[count] = index;
            count++;
        }
    }
    dis_sort_raw_labels(report, order, count);
    report->raw_label_order = order;
    report->raw_label_order_count = count;
    return CTOOL_OK;
}

static ctool_bool dis_function_before(const ctool_elf32_object_t *object, ctool_u32 left,
                                      ctool_u32 right) {
    const ctool_elf32_symbol_t *left_symbol = &object->symbols[left];
    const ctool_elf32_symbol_t *right_symbol = &object->symbols[right];
    ctool_u32 left_address;
    ctool_u32 right_address;
    if (object->file_type == CTOOL_ELF32_ET_REL &&
        left_symbol->section_file_index != right_symbol->section_file_index) {
        return left_symbol->section_file_index < right_symbol->section_file_index ? CTOOL_TRUE
                                                                                  : CTOOL_FALSE;
    }
    left_address = dis_symbol_address(object, left_symbol);
    right_address = dis_symbol_address(object, right_symbol);
    if (left_address != right_address) {
        return left_address < right_address ? CTOOL_TRUE : CTOOL_FALSE;
    }
    return left_symbol->file_index < right_symbol->file_index ? CTOOL_TRUE : CTOOL_FALSE;
}

static void dis_function_sift(const ctool_elf32_object_t *object, ctool_u32 *indices,
                              ctool_u32 root, ctool_u32 count) {
    while (count > 1u && root <= (count - 2u) / 2u) {
        ctool_u32 child = root * 2u + 1u;
        if (child + 1u < count &&
            dis_function_before(object, indices[child], indices[child + 1u]) == CTOOL_TRUE) {
            child++;
        }
        if (dis_function_before(object, indices[root], indices[child]) == CTOOL_FALSE) {
            return;
        }
        dis_index_swap(&indices[root], &indices[child]);
        root = child;
    }
}

static void dis_sort_functions(const ctool_elf32_object_t *object, ctool_u32 *indices,
                               ctool_u32 count) {
    ctool_u32 index = count / 2u;
    ctool_u32 end = count;
    while (index != 0u) {
        index--;
        dis_function_sift(object, indices, index, count);
    }
    while (end > 1u) {
        dis_index_swap(&indices[0], &indices[end - 1u]);
        end--;
        dis_function_sift(object, indices, 0u, end);
    }
}

ctool_status_t dis_prepare_report_orders(ctool_job_t *job, ctool_dis_report_t *report) {
    ctool_arena_t *arena = ctool_job_arena(job);
    ctool_u32 *symbol_order = (ctool_u32 *)0;
    ctool_u32 *function_order = (ctool_u32 *)0;
    ctool_u32 *relocation_order = (ctool_u32 *)0;
    ctool_u32 *relocation_site_order = (ctool_u32 *)0;
    ctool_u32 index;
    ctool_u32 count = 0u;
    ctool_u32 function_count = 0u;
    ctool_status_t status = CTOOL_OK;
    if ((report->views & CTOOL_DIS_VIEW_DISASSEMBLY) != 0u) {
        for (index = 0u; index < report->elf32.symbol_count; index++) {
            const ctool_elf32_symbol_t *symbol = &report->elf32.symbols[index];
            if (symbol->placement == CTOOL_ELF32_SYMBOL_DEFINED &&
                symbol->type == CTOOL_ELF32_SYMBOL_FUNCTION && symbol->name.size != 0u) {
                function_count++;
            }
        }
    }
    if (report->views == CTOOL_DIS_VIEW_SYMBOLS && report->elf32.symbol_count != 0u) {
        status =
            ctool_arena_alloc_zero(arena, report->elf32.symbol_count, (ctool_u32)sizeof(ctool_u32),
                                   (ctool_u32)sizeof(ctool_u32), (void **)&symbol_order);
    }
    if (status == CTOOL_OK && function_count != 0u) {
        status = ctool_arena_alloc_zero(arena, function_count, (ctool_u32)sizeof(ctool_u32),
                                        (ctool_u32)sizeof(ctool_u32), (void **)&function_order);
    }
    if (status == CTOOL_OK && (report->views & CTOOL_DIS_VIEW_RELOCATIONS) != 0u &&
        report->elf32.relocation_count != 0u) {
        status = ctool_arena_alloc_zero(arena, report->elf32.relocation_count,
                                        (ctool_u32)sizeof(ctool_u32), (ctool_u32)sizeof(ctool_u32),
                                        (void **)&relocation_order);
    }
    if (status == CTOOL_OK && (report->views & CTOOL_DIS_VIEW_DISASSEMBLY) != 0u &&
        report->elf32.relocation_count != 0u) {
        status = ctool_arena_alloc_zero(arena, report->elf32.relocation_count,
                                        (ctool_u32)sizeof(ctool_u32), (ctool_u32)sizeof(ctool_u32),
                                        (void **)&relocation_site_order);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    if (report->views == CTOOL_DIS_VIEW_SYMBOLS) {
        for (index = 0u; index < report->elf32.symbol_count; index++) {
            if (report->elf32.symbols[index].name.size != 0u) {
                symbol_order[count] = index;
                count++;
            }
        }
        dis_sort_nm(&report->elf32, symbol_order, count);
        report->symbol_order = symbol_order;
        report->symbol_order_count = count;
    }
    count = 0u;
    if (function_count != 0u) {
        for (index = 0u; index < report->elf32.symbol_count; index++) {
            const ctool_elf32_symbol_t *symbol = &report->elf32.symbols[index];
            if (symbol->placement == CTOOL_ELF32_SYMBOL_DEFINED &&
                symbol->type == CTOOL_ELF32_SYMBOL_FUNCTION && symbol->name.size != 0u) {
                function_order[count] = index;
                count++;
            }
        }
        dis_sort_functions(&report->elf32, function_order, count);
        report->function_order = function_order;
        report->function_order_count = count;
    }
    if ((report->views & CTOOL_DIS_VIEW_RELOCATIONS) != 0u) {
        for (index = 0u; index < report->elf32.relocation_count; index++) {
            relocation_order[index] = index;
        }
        dis_sort_relocations(&report->elf32, relocation_order, report->elf32.relocation_count);
        report->relocation_order = relocation_order;
        report->relocation_order_count = report->elf32.relocation_count;
    }
    if ((report->views & CTOOL_DIS_VIEW_DISASSEMBLY) != 0u) {
        for (index = 0u; index < report->elf32.relocation_count; index++) {
            relocation_site_order[index] = index;
        }
        dis_sort_relocation_sites(&report->elf32, relocation_site_order,
                                  report->elf32.relocation_count);
        report->relocation_site_order = relocation_site_order;
        report->relocation_site_order_count = report->elf32.relocation_count;
    }
    return CTOOL_OK;
}

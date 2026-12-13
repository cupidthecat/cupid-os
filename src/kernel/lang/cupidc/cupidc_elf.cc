/**
 * @file cupidc_elf.cc
 * @brief Lay out CupidC data, resolve references and write ELF executables.
 *
 * The JIT and ELF writer share code and data fixups for calls, function
 * pointers and local jumps. Only saved programs need the ELF wrapper.
 * The loader maps code at CC_AOT_CODE_BASE and nonempty data at
 * CC_AOT_DATA_BASE.
 */

#include "cupidc.h"
#include "exec.h"
#include "kernel.h"
#include "serial.h"
#include "string.h"
#include "vfs.h"

int cc_data_reserve(cc_state_t *cc, uint32_t bytes) {
    if (cc->data_pos > CC_MAX_DATA || bytes > CC_MAX_DATA - cc->data_pos) {
        cc_error(cc, "data section overflow");
        return 0;
    }
    return 1;
}

/* Emit raw bytes into the data segment and return the absolute address.
 * Returns 0 and sets error on overflow.*/
uint32_t cc_emit_data_bytes(cc_state_t *cc, const uint8_t *bytes, uint32_t n) {
    /* 4-byte align the data position so float/double live on natural
     * alignment where possible.*/
    cc->data_pos = (cc->data_pos + 3u) & ~3u;
    if (!cc_data_reserve(cc, n))
        return 0;
    uint32_t addr = cc->data_base + cc->data_pos;
    for (uint32_t i = 0; i < n; i++) {
        cc->data[cc->data_pos++] = bytes[i];
    }
    return addr;
}

int cc_write_constant_bytes(cc_state_t *cc, uint32_t offset, uint32_t width,
                            uint64_t bits) {
    if (offset > cc->data_pos || width > cc->data_pos - offset) {
        cc_error(cc, "initializer is outside its data storage");
        return 0;
    }
    for (uint32_t i = 0; i < width; i++)
        cc->data[offset + i] = (uint8_t)(bits >> (8u * i));
    return 1;
}

int cc_patch_data32(cc_state_t *cc, uint32_t offset, uint32_t value) {
    if (offset > cc->data_pos || cc->data_pos - offset < 4u) {
        cc_error(cc, "data patch is outside initialized storage");
        return 0;
    }
    cc->data[offset] = (uint8_t)(value & 0xFF);
    cc->data[offset + 1] = (uint8_t)((value >> 8) & 0xFF);
    cc->data[offset + 2] = (uint8_t)((value >> 16) & 0xFF);
    cc->data[offset + 3] = (uint8_t)((value >> 24) & 0xFF);
    return 1;
}

void cc_patch_code32(cc_state_t *cc, uint32_t offset, uint32_t value) {
    if (offset > cc->code_pos || cc->code_pos - offset < 4u) {
        cc_error(cc, "code patch is outside emitted instructions");
        return;
    }
    cc->code[offset] = (uint8_t)(value & 0xFF);
    cc->code[offset + 1] = (uint8_t)((value >> 8) & 0xFF);
    cc->code[offset + 2] = (uint8_t)((value >> 16) & 0xFF);
    cc->code[offset + 3] = (uint8_t)((value >> 24) & 0xFF);
}

int cc_record_function_patch(cc_state_t *cc, const char *name, uint32_t offset,
                             cc_patch_kind_t kind) {
    if (cc->patch_count >= CC_MAX_PATCHES) {
        cc_error(cc, kind == CC_PATCH_DATA_ABSOLUTE ? "too many function address fixups"
                                                    : "too many forward function references");
        return 0;
    }
    cc_patch_t *patch = &cc->patches[cc->patch_count++];
    patch->buffer_offset = offset;
    patch->kind = kind;
    int i = 0;
    while (i < CC_MAX_IDENT - 1 && name[i]) {
        patch->name[i] = name[i];
        i++;
    }
    patch->name[i] = '\0';
    return 1;
}

static void cc_apply_function_patch(cc_state_t *cc, const cc_patch_t *patch, uint32_t target) {
    if (patch->kind == CC_PATCH_DATA_ABSOLUTE) {
        (void)cc_patch_data32(cc, patch->buffer_offset, target);
        return;
    }
    if (patch->kind == CC_PATCH_CODE_ABSOLUTE) {
        cc_patch_code32(cc, patch->buffer_offset, target);
    } else if (patch->kind == CC_PATCH_CODE_RELATIVE) {
        uint32_t from = cc->code_base + patch->buffer_offset + 4;
        int32_t relative = (int32_t)(target - from);
        cc_patch_code32(cc, patch->buffer_offset, (uint32_t)relative);
    } else {
        cc_error(cc, "function patch has an invalid kind");
    }
}

void cc_resolve_function_patches(cc_state_t *cc, int first, int require_all) {
    for (int i = first; !cc->error && i < cc->patch_count; i++) {
        cc_patch_t *p = &cc->patches[i];
        cc_symbol_t *sym = cc_sym_find(cc, p->name);
        if (sym && sym->kind == SYM_FUNC && sym->is_defined) {
            uint32_t target = cc->code_base + (uint32_t)sym->offset;
            cc_apply_function_patch(cc, p, target);
        } else if (sym && sym->kind == SYM_KERNEL) {
            uint32_t target = sym->address;
            cc_apply_function_patch(cc, p, target);
        } else if (require_all) {
            serial_printf("[cupidc] Unresolved symbol: %s\n", p->name);
            /* Build descriptive error with symbol name */
            if (!cc->error) {
                cc->error = 1;
                int ei = 0;
                const char *pre = "CupidC Error: unresolved function '";
                int j = 0;
                while (pre[j] && ei < 100)
                    cc->error_msg[ei++] = pre[j++];
                j = 0;
                while (p->name[j] && ei < 120)
                    cc->error_msg[ei++] = p->name[j++];
                cc->error_msg[ei++] = '\'';
                cc->error_msg[ei++] = '\n';
                cc->error_msg[ei] = '\0';
            }
        }
    }
}

void cc_labels_reset(cc_state_t *cc) {
    cc->label_count = 0;
}

static cc_label_t *cc_label_find(cc_state_t *cc, const char *name) {
    for (int i = 0; i < cc->label_count; i++) {
        if (strcmp(cc->labels[i].name, name) == 0)
            return &cc->labels[i];
    }
    return NULL;
}

static cc_label_t *cc_label_get(cc_state_t *cc, const char *name) {
    cc_label_t *lbl = cc_label_find(cc, name);
    if (lbl)
        return lbl;
    if (cc->label_count >= CC_MAX_LABELS) {
        cc_error(cc, "too many labels");
        return NULL;
    }
    lbl = &cc->labels[cc->label_count++];
    memset(lbl, 0, sizeof(*lbl));
    int i = 0;
    while (name[i] && i < CC_MAX_IDENT - 1) {
        lbl->name[i] = name[i];
        i++;
    }
    lbl->name[i] = '\0';
    return lbl;
}

static void cc_patch_goto_to(cc_state_t *cc, uint32_t patch_pos, uint32_t target_pos) {
    int32_t rel = (int32_t)(target_pos - (patch_pos + 4));
    cc_patch_code32(cc, patch_pos, (uint32_t)rel);
}

void cc_define_label(cc_state_t *cc, const char *name) {
    cc_label_t *lbl = cc_label_get(cc, name);
    if (!lbl)
        return;
    if (lbl->is_defined) {
        cc_error(cc, "duplicate label");
        return;
    }
    lbl->is_defined = 1;
    lbl->code_offset = cc->code_pos;
    for (int i = 0; i < lbl->patch_count; i++) {
        cc_patch_goto_to(cc, lbl->patches[i], lbl->code_offset);
    }
}

void cc_record_goto(cc_state_t *cc, const char *name, uint32_t patch_pos) {
    cc_label_t *lbl = cc_label_get(cc, name);
    if (!lbl)
        return;
    if (lbl->is_defined) {
        cc_patch_goto_to(cc, patch_pos, lbl->code_offset);
    } else if (lbl->patch_count < CC_MAX_LABEL_PATCHES) {
        lbl->patches[lbl->patch_count++] = patch_pos;
    } else {
        cc_error(cc, "too many gotos to label");
    }
}

void cc_resolve_labels(cc_state_t *cc) {
    for (int i = 0; i < cc->label_count; i++) {
        if (!cc->labels[i].is_defined) {
            cc_error(cc, "unresolved goto label");
            return;
        }
    }
}

/* Fixed CupidC AOT arena accepted by kernel/lang/exec.cc. */
#define ELF_LOAD_ADDR CC_AOT_CODE_BASE
#define ELF_DATA_ADDR CC_AOT_DATA_BASE

/* Keep writing while a filesystem accepts only part of a chunk. */
static int write_elf_bytes(int fd, const void *data, uint32_t size) {
    const uint8_t *bytes = (const uint8_t *)data;
    while (size != 0u) {
        int written = vfs_write(fd, bytes, size);
        if (written < 0)
            return written;
        if (written == 0 || (uint32_t)written > size)
            return VFS_EIO;
        bytes += written;
        size -= (uint32_t)written;
    }
    return 0;
}

int cc_write_elf(cc_state_t *cc, const char *path) {
    if (!cc || !path || cc->code_pos == 0)
        return -1;

    /*
     * Layout:
     *   Offset 0x00: ELF header (52 bytes)
     *   Offset 0x34: Program header 1 - code (32 bytes)
     *   Offset 0x54: optional program header 2 - data (32 bytes)
     *   After the final program header: padding to 0x80
     *   Offset 0x80: code section
     *   Offset 0x80 + code_size (aligned): data section
     */

    uint32_t code_offset = 0x80; /* file offset of code */
    uint32_t code_size = cc->code_pos;
    uint32_t data_offset = code_offset + code_size;
    /* Align data offset to 4 bytes */
    data_offset = (data_offset + 3) & ~3u;
    uint32_t data_size = cc->data_pos;
    uint32_t total_file_size = data_offset + data_size;

    /* Virtual addresses */
    uint32_t code_vaddr = ELF_LOAD_ADDR;
    uint32_t data_vaddr = ELF_DATA_ADDR;

    /* Entry point virtual address */
    uint32_t entry_vaddr = code_vaddr + cc->entry_offset;

    /* Build ELF header */
    elf32_ehdr_t ehdr;
    memset(&ehdr, 0, sizeof(ehdr));
    ehdr.e_ident[0] = ELF_MAGIC_0;
    ehdr.e_ident[1] = ELF_MAGIC_1;
    ehdr.e_ident[2] = ELF_MAGIC_2;
    ehdr.e_ident[3] = ELF_MAGIC_3;
    ehdr.e_ident[4] = ELF_CLASS_32; /* 32-bit */
    ehdr.e_ident[5] = ELF_DATA_LSB; /* little-endian */
    ehdr.e_ident[6] = 1;            /* EV_CURRENT */
    ehdr.e_type = ELF_TYPE_EXEC;
    ehdr.e_machine = ELF_MACHINE_386;
    ehdr.e_version = 1;
    ehdr.e_entry = entry_vaddr;
    ehdr.e_phoff = 52; /* immediately after ehdr */
    ehdr.e_ehsize = 52;
    ehdr.e_phentsize = 32;
    ehdr.e_phnum = (data_size > 0) ? 2 : 1;

    /* Build program headers */
    elf32_phdr_t phdr_code;
    memset(&phdr_code, 0, sizeof(phdr_code));
    phdr_code.p_type = ELF_PT_LOAD;
    phdr_code.p_offset = code_offset;
    phdr_code.p_vaddr = code_vaddr;
    phdr_code.p_paddr = code_vaddr;
    phdr_code.p_filesz = code_size;
    phdr_code.p_memsz = code_size;
    phdr_code.p_flags = 0x5; /* PF_R | PF_X */
    phdr_code.p_align = 0x4;

    elf32_phdr_t phdr_data;
    memset(&phdr_data, 0, sizeof(phdr_data));
    phdr_data.p_type = ELF_PT_LOAD;
    phdr_data.p_offset = data_offset;
    phdr_data.p_vaddr = data_vaddr;
    phdr_data.p_paddr = data_vaddr;
    phdr_data.p_filesz = data_size;
    phdr_data.p_memsz = data_size;
    phdr_data.p_flags = 0x6; /* PF_R | PF_W */
    phdr_data.p_align = 0x4;

    /* Write the file */
    int fd = vfs_open(path, O_WRONLY | O_CREAT | O_TRUNC);
    if (fd < 0) {
        serial_printf("[cupidc] Cannot create output file: %s (err=%d)\n", path, fd);
        return fd;
    }

    uint8_t header[0x80] = {0};
    memcpy(header, &ehdr, sizeof(ehdr));
    memcpy(header + sizeof(ehdr), &phdr_code, sizeof(phdr_code));
    if (data_size > 0)
        memcpy(header + sizeof(ehdr) + sizeof(phdr_code), &phdr_data, sizeof(phdr_data));

    const uint8_t padding[3] = {0};
    int result = write_elf_bytes(fd, header, code_offset);
    if (result == 0)
        result = write_elf_bytes(fd, cc->code, code_size);
    if (result == 0)
        result = write_elf_bytes(fd, padding, data_offset - code_offset - code_size);
    if (result == 0 && data_size > 0)
        result = write_elf_bytes(fd, cc->data, data_size);
    int close_result = vfs_close(fd);
    if (result < 0 || close_result < 0) {
        int error = result < 0 ? result : close_result;
        serial_printf("[cupidc] Cannot finish ELF: %s (expected %u bytes, err=%d)\n",
                      path, total_file_size, error);
        return error;
    }

    serial_printf("[cupidc] Wrote ELF: %s (%u bytes code, %u bytes data, "
                  "entry=0x%x, total=%u bytes)\n",
                  path, code_size, data_size, entry_vaddr, total_file_size);

    return 0;
}

/**
 * @file x86_internal.h
 * @brief Declare private x86 catalogue and codec interfaces.
 *
 * Shares form rows and candidate lookups used by the encoder and decoder.
 */

#ifndef CUPID_TOOLCHAIN_X86_INTERNAL_H
#define CUPID_TOOLCHAIN_X86_INTERNAL_H

#include "x86.h"

#define X86_MODE16_MASK 0x01u
#define X86_MODE32_MASK 0x02u
#define X86_MODE_BOTH (X86_MODE16_MASK | X86_MODE32_MASK)

#define X86_NO_OPERAND (-1)
#define X86_NO_DIGIT 8u

#define X86_FORM_LOCKABLE 0x0001u
#define X86_FORM_MEMORY_ONLY 0x0002u
#define X86_FORM_REP_ALLOWED 0x0004u
#define X86_FORM_SIGN_EXTENDED 0x0008u
#define X86_FORM_FIXED_REG0 0x0010u
#define X86_FORM_FIXED_REG1 0x0020u
#define X86_FORM_FIXED_DX0 0x0040u
#define X86_FORM_FIXED_DX1 0x0080u
#define X86_FORM_FIXED_SEG_ES 0x0100u
#define X86_FORM_FIXED_SEG_CS 0x0200u
#define X86_FORM_FIXED_SEG_SS 0x0400u
#define X86_FORM_FIXED_SEG_DS 0x0800u
#define X86_FORM_FIXED_SEG_FS 0x1000u
#define X86_FORM_FIXED_SEG_GS 0x2000u
#define X86_FORM_REGISTER_ONLY 0x4000u
#define X86_FORM_SEGMENT_DEST 0x8000u
#define X86_FORM_DECODE_ALIAS 0x00010000u
#define X86_FORM_MOFFS 0x00020000u
#define X86_FORM_FIXED_CL1 0x00040000u
#define X86_FORM_INVALID_ENCODING 0x00080000u
#define X86_FORM_DEFAULT_OPERAND_ONLY 0x00100000u
#define X86_FORM_FIXED_CL2 0x00200000u

#define X86_DECODER_MAGIC 0x58383644u

typedef enum {
  X86_ISA_8086 = 0,
  X86_ISA_386,
  X86_ISA_I686,
  X86_ISA_X87,
  X86_ISA_MMX,
  X86_ISA_SSE,
  X86_ISA_SSE2,
  X86_ISA_LATER
} x86_isa_t;

typedef enum {
  X86_OC_NONE = 0,
  X86_OC_GPR8,
  X86_OC_GPR16,
  X86_OC_GPR32,
  X86_OC_RM8,
  X86_OC_RM16,
  X86_OC_RM32,
  X86_OC_MEM,
  X86_OC_MEM8,
  X86_OC_MEM16,
  X86_OC_MEM32,
  X86_OC_MEM48,
  X86_OC_MEM64,
  X86_OC_MEM80,
  X86_OC_MEM128,
  X86_OC_SEGMENT,
  X86_OC_CONTROL,
  X86_OC_X87,
  X86_OC_MMX,
  X86_OC_MMX_RM32,
  X86_OC_MMX_RM64,
  X86_OC_XMM,
  X86_OC_XMM_RM32,
  X86_OC_XMM_RM64,
  X86_OC_XMM_RM128,
  X86_OC_IMM8,
  X86_OC_IMM16,
  X86_OC_IMM32,
  X86_OC_REL8,
  X86_OC_REL16,
  X86_OC_REL32,
  X86_OC_FAR16_16,
  X86_OC_FAR16_32
} x86_operand_class_t;

typedef struct {
  ctool_x86_mnemonic_t mnemonic;
  ctool_u8 modes;
  ctool_u8 isa;
  ctool_u16 operand_bits;
  ctool_u8 mandatory_prefix;
  ctool_u8 opcode_length;
  ctool_u8 opcode[3];
  ctool_u8 final_opcode_mask;
  ctool_u8 operand_count;
  ctool_u8 operand_classes[CTOOL_X86_MAX_OPERANDS];
  ctool_i32 opcode_reg_operand;
  ctool_i32 modrm_reg_operand;
  ctool_i32 modrm_rm_operand;
  ctool_u8 modrm_digit;
  ctool_i32 value_operand;
  ctool_u8 value_bits;
  ctool_x86_field_kind_t value_kind;
  ctool_u32 flags;
} x86_form_row_t;

typedef struct {
  const char *name;
  ctool_u8 length;
  ctool_x86_mnemonic_t mnemonic;
  ctool_bool canonical;
} x86_mnemonic_name_t;

typedef struct {
  const char *name;
  ctool_u8 length;
  ctool_x86_reg_t reg;
  ctool_bool canonical;
} x86_register_name_t;

struct ctool_x86_decoder {
  ctool_u32 magic;
  ctool_u32 form_count;
  ctool_u32 entry_count;
  const ctool_u32 *bucket_offsets;
  const ctool_x86_form_t *forms;
};

ctool_u32 x86_array_count_forms(void);
ctool_status_t x86_emit_error(ctool_job_t *job, ctool_u32 code,
                              const char *message, ctool_status_t status);
ctool_u8 x86_mode_mask(ctool_x86_mode_t mode);
ctool_u16 x86_class_width(x86_operand_class_t class_id);

ctool_bool x86_form_reg_allowed(const x86_form_row_t *row,
                                ctool_u32 operand_index,
                                ctool_x86_reg_t reg_value);
ctool_status_t x86_add_field(ctool_x86_encoding_t *encoding,
                             ctool_x86_field_kind_t kind,
                             ctool_x86_relocation_t relocation,
                             ctool_u8 operand_index, ctool_u8 byte_offset,
                             ctool_u8 byte_width, ctool_u8 pc_bias,
                             ctool_u32 reference, ctool_i32 encoded_addend);

extern const x86_form_row_t x86_forms[];

#endif

; @file include_feature.asm
; @brief Import a complete program with %include.
;
; The included file supplies the 32-bit main routine and its message. The
; assembler resolves the helper through the demos path.
;
; Run with as /demos/include_feature.asm

%include "demos/include_helper.asm"

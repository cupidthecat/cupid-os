/* Job order and flags follow the reviewed CUPWIN1 and CUPGEN1 profiles. */
#ifdef _WIN32
static const source_t compiler[] = {
    {"runtime.o", "/toolchain/hosted/i386-windows/runtime.cc", 5u},
    {"ctool.o", "/toolchain/ctool.cc", 0u},
    {"ctool_host.o", "/toolchain/ctool_host.cc", 2u},
    {"elf32.o", "/toolchain/elf32.cc", 0u},
    {"x86.o", "/toolchain/x86.cc", 0u},
    {"x86_decode.o", "/toolchain/x86_decode.cc", 0u},
    {"x86_encode.o", "/toolchain/x86_encode.cc", 0u},
    {"cupidc_pp.o", "/toolchain/cupidc_pp.cc", 0u},
    {"cupidc_pp_lex.o", "/toolchain/cupidc_pp_lex.cc", 0u},
    {"cupidc_pp_expand.o", "/toolchain/cupidc_pp_expand.cc", 0u},
    {"cupidc_pp_condition.o", "/toolchain/cupidc_pp_condition.cc", 0u},
    {"cupidc_pp_directives.o", "/toolchain/cupidc_pp_directives.cc", 0u},
    {"cupidc_type.o", "/toolchain/cupidc_type.cc", 0u},
    {"cupidc_frontend.o", "/toolchain/cupidc_frontend.cc", 0u},
    {"cupidc_frontend_addresses.o", "/toolchain/cupidc_frontend_addresses.cc", 0u},
    {"cupidc_frontend_assembly_operands.o", "/toolchain/cupidc_frontend_assembly_operands.cc", 0u},
    {"cupidc_frontend_assembly_validation.o", "/toolchain/cupidc_frontend_assembly_validation.cc", 0u},
    {"cupidc_frontend_attributes.o", "/toolchain/cupidc_frontend_attributes.cc", 0u},
    {"cupidc_frontend_bindings.o", "/toolchain/cupidc_frontend_bindings.cc", 0u},
    {"cupidc_frontend_composite.o", "/toolchain/cupidc_frontend_composite.cc", 0u},
    {"cupidc_frontend_constant_expression.o", "/toolchain/cupidc_frontend_constant_expression.cc", 0u},
    {"cupidc_frontend_conversions.o", "/toolchain/cupidc_frontend_conversions.cc", 0u},
    {"cupidc_frontend_declarations.o", "/toolchain/cupidc_frontend_declarations.cc", 0u},
    {"cupidc_frontend_declarators.o", "/toolchain/cupidc_frontend_declarators.cc", 0u},
    {"cupidc_frontend_definitions.o", "/toolchain/cupidc_frontend_definitions.cc", 0u},
    {"cupidc_frontend_floating_constants.o", "/toolchain/cupidc_frontend_floating_constants.cc", 0u},
    {"cupidc_frontend_initializers.o", "/toolchain/cupidc_frontend_initializers.cc", 0u},
    {"cupidc_frontend_layout_queries.o", "/toolchain/cupidc_frontend_layout_queries.cc", 0u},
    {"cupidc_frontend_literals.o", "/toolchain/cupidc_frontend_literals.cc", 0u},
    {"cupidc_frontend_operators.o", "/toolchain/cupidc_frontend_operators.cc", 0u},
    {"cupidc_frontend_postfix.o", "/toolchain/cupidc_frontend_postfix.cc", 0u},
    {"cupidc_frontend_publish.o", "/toolchain/cupidc_frontend_publish.cc", 0u},
    {"cupidc_frontend_statements.o", "/toolchain/cupidc_frontend_statements.cc", 0u},
    {"cupidc_frontend_static_values.o", "/toolchain/cupidc_frontend_static_values.cc", 0u},
    {"cupidc_frontend_syntax_nodes.o", "/toolchain/cupidc_frontend_syntax_nodes.cc", 0u},
    {"cupidc_frontend_types.o", "/toolchain/cupidc_frontend_types.cc", 0u},
    {"cupidc_ir.o", "/toolchain/cupidc_ir.cc", 0u},
    {"cupidc_ir_assembly.o", "/toolchain/cupidc_ir_assembly.cc", 0u},
    {"cupidc_ir_types.o", "/toolchain/cupidc_ir_types.cc", 0u},
    {"cupidc_ir_stack.o", "/toolchain/cupidc_ir_stack.cc", 0u},
    {"cupidc_ir_expressions.o", "/toolchain/cupidc_ir_expressions.cc", 0u},
    {"cupidc_ir_arithmetic.o", "/toolchain/cupidc_ir_arithmetic.cc", 0u},
    {"cupidc_ir_stores.o", "/toolchain/cupidc_ir_stores.cc", 0u},
    {"cupidc_ir_initializers.o", "/toolchain/cupidc_ir_initializers.cc", 0u},
    {"cupidc_ir_control.o", "/toolchain/cupidc_ir_control.cc", 0u},
    {"cupidc_ir_functions.o", "/toolchain/cupidc_ir_functions.cc", 0u},
    {"cupidc_emit.o", "/toolchain/cupidc_emit.cc", 0u},
    {"cupidc_emit_asm.o", "/toolchain/cupidc_emit_asm.cc", 0u},
    {"cupidc_emit_asm_registers.o", "/toolchain/cupidc_emit_asm_registers.cc", 0u},
    {"cupidc_emit_asm_x87.o", "/toolchain/cupidc_emit_asm_x87.cc", 0u},
    {"cupidc_emit_calls.o", "/toolchain/cupidc_emit_calls.cc", 0u},
    {"cupidc_emit_data.o", "/toolchain/cupidc_emit_data.cc", 0u},
    {"cupidc_emit_file_assembly.o", "/toolchain/cupidc_emit_file_assembly.cc", 0u},
    {"cupidc_emit_float.o", "/toolchain/cupidc_emit_float.cc", 0u},
    {"cupidc_emit_functions.o", "/toolchain/cupidc_emit_functions.cc", 0u},
    {"cupidc_emit_instructions.o", "/toolchain/cupidc_emit_instructions.cc", 0u},
    {"cupidc_emit_types.o", "/toolchain/cupidc_emit_types.cc", 0u},
    {"cupidc_emit_wide.o", "/toolchain/cupidc_emit_wide.cc", 0u},
    {"cupidc_emit_x86.o", "/toolchain/cupidc_emit_x86.cc", 0u},
    {"cupidc_main.o", "/toolchain/cupidc_main.cc", 2u},
    {"path_encoding.o", "/toolchain/path_encoding.cc", 0u},
    {"windows_utf8.o", "/toolchain/hosted/i386-windows/windows_utf8.cc", 35u},
};
static const source_t assembly[] = {
    {"start.o", "/toolchain/hosted/i386-windows/utf8_tool_start.asm", 0u},
    {"publication_start.o", "/toolchain/hosted/i386-windows/utf8_publication_start.asm", 0u},
    {"cupidbuild_start.o", "/toolchain/hosted/i386-windows/utf8_cupidbuild_start.asm", 0u},
    {"long_path_start.o", "/toolchain/hosted/i386-windows/utf8_long_path_start.asm", 0u},
    {"final_path_start.o", "/toolchain/hosted/i386-windows/final_path_start.asm", 0u},
    {"observer_thread.o", "/toolchain/hosted/i386-windows/observer_thread.asm", 0u},
    {"generation_clock.o", "/toolchain/hosted/i386-windows/generation_clock.asm", 0u},
};
static const source_t peers[] = {
    {"cupidasm.o", "/toolchain/cupidasm.cc", 0u},
    {"cupidasm_elf.o", "/toolchain/cupidasm_elf.cc", 0u},
    {"cupidasm_expr.o", "/toolchain/cupidasm_expr.cc", 0u},
    {"cupidasm_layout.o", "/toolchain/cupidasm_layout.cc", 0u},
    {"cupidasm_lex.o", "/toolchain/cupidasm_lex.cc", 0u},
    {"cupidasm_parse.o", "/toolchain/cupidasm_parse.cc", 0u},
    {"cupidasm_raw.o", "/toolchain/cupidasm_raw.cc", 0u},
    {"cupidasm_main.o", "/toolchain/cupidasm_main.cc", 2u},
    {"cupiddis.o", "/toolchain/cupiddis.cc", 0u},
    {"cupiddis_order.o", "/toolchain/cupiddis_order.cc", 0u},
    {"cupiddis_policy.o", "/toolchain/cupiddis_policy.cc", 0u},
    {"cupiddis_raw.o", "/toolchain/cupiddis_raw.cc", 0u},
    {"cupiddis_render_code.o", "/toolchain/cupiddis_render_code.cc", 0u},
    {"cupiddis_render_metadata.o", "/toolchain/cupiddis_render_metadata.cc", 0u},
    {"cupiddis_main.o", "/toolchain/cupiddis_main.cc", 2u},
    {"cupidobj.o", "/toolchain/cupidobj.cc", 0u},
    {"cupidobj_main.o", "/toolchain/cupidobj_main.cc", 2u},
    {"cupidld.o", "/toolchain/cupidld.cc", 0u},
    {"cupidld_main.o", "/toolchain/cupidld_main.cc", 2u},
    {"cupidbuild.o", "/toolchain/cupidbuild.cc", 514u},
    {"cupidbuild_host.o", "/toolchain/cupidbuild_host.cc", 2u},
    {"cupidbuild_main.o", "/toolchain/cupidbuild_main.cc", 128u},
    {"seed_manifest.o", "/toolchain/seed_manifest.cc", 64u},
    {"seed_release.o", "/toolchain/seed_release.cc", 0u},
    {"contract_parse_internal.o", "/toolchain/contract_parse_internal.cc", 0u},
    {"cupidbuild_artifacts.o", "/toolchain/cupidbuild_artifacts.cc", 0u},
    {"artifact_size_policy.o", "/toolchain/artifact_size_policy.cc", 0u},
    {"user_syscall_abi.o", "/toolchain/user_syscall_abi.cc", 0u},
    {"cupidbuild_user_abi.o", "/toolchain/cupidbuild_user_abi.cc", 0u},
    {"iso_fixture_bundle.o", "/toolchain/iso_fixture_bundle.cc", 0u},
    {"cupidbuild_iso.o", "/toolchain/cupidbuild_iso.cc", 0u},
    {"cupidbuild_iso_capture.o", "/toolchain/cupidbuild_iso_capture.cc", 0u},
    {"cupidbuild_iso_image.o", "/toolchain/cupidbuild_iso_image.cc", 0u},
    {"cupidbuild_iso_publication.o", "/toolchain/cupidbuild_iso_publication.cc", 0u},
    {"fat16_stage.o", "/toolchain/fat16_stage.cc", 0u},
    {"fat16_names.o", "/toolchain/fat16_names.cc", 0u},
    {"disk_image.o", "/toolchain/disk_image.cc", 0u},
    {"cupidbuild_source_path.o", "/toolchain/cupidbuild_source_path.cc", 0u},
    {"cupidbuild_source_file.o", "/toolchain/cupidbuild_source_file.cc", 0u},
    {"cupidbuild_source_stage.o", "/toolchain/cupidbuild_source_stage.cc", 0u},
    {"cupidbuild_disk_integer.o", "/toolchain/cupidbuild_disk_integer.cc", 0u},
    {"cupidbuild_disk_options.o", "/toolchain/cupidbuild_disk_options.cc", 0u},
    {"cupidbuild_disk_input_discovery.o", "/toolchain/cupidbuild_disk_input_discovery.cc", 0u},
    {"cupidbuild_sdk_manifest.o", "/toolchain/tests/toolchain_manifest_contract.cc", 384u},
    {"publication_runtime.o", "/toolchain/hosted/i386-windows/publication_runtime.cc", 2u},
    {"windows_utf8_publication.o", "/toolchain/hosted/i386-windows/windows_utf8.cc", 51u},
    {"windows_utf8_build.o", "/toolchain/hosted/i386-windows/windows_utf8.cc", 43u},
};
static const char imports_cupidasm[] =
    "KERNEL32.dll:CloseHandle KERNEL32.dll:CreateFileW KERNEL32.dll:DeleteFileW KERNEL32.dll:ExitProcess "
    "KERNEL32.dll:FlushFileBuffers KERNEL32.dll:GetCommandLineW KERNEL32.dll:GetCurrentDirectoryW KERNEL32.dll:GetFileInformationByHandle "
    "KERNEL32.dll:GetFullPathNameW KERNEL32.dll:GetLastError KERNEL32.dll:GetStdHandle KERNEL32.dll:MoveFileExW "
    "KERNEL32.dll:ReadFile KERNEL32.dll:SetFilePointer KERNEL32.dll:SetLastError KERNEL32.dll:VirtualAlloc "
    "KERNEL32.dll:VirtualFree KERNEL32.dll:WriteFile";
static const char imports_cupidc[] =
    "KERNEL32.dll:CloseHandle KERNEL32.dll:CreateFileW KERNEL32.dll:ExitProcess KERNEL32.dll:GetCommandLineW "
    "KERNEL32.dll:GetCurrentDirectoryW KERNEL32.dll:GetFileInformationByHandle KERNEL32.dll:GetFullPathNameW KERNEL32.dll:GetLastError "
    "KERNEL32.dll:GetStdHandle KERNEL32.dll:ReadFile KERNEL32.dll:SetFilePointer KERNEL32.dll:SetLastError "
    "KERNEL32.dll:VirtualAlloc KERNEL32.dll:VirtualFree KERNEL32.dll:WriteFile";
static const char imports_cupidbuild[] =
    "KERNEL32.dll:CloseHandle KERNEL32.dll:CreateDirectoryW KERNEL32.dll:CreateFileW KERNEL32.dll:CreateProcessW "
    "KERNEL32.dll:CreateThread KERNEL32.dll:DeleteFileW KERNEL32.dll:DeleteProcThreadAttributeList KERNEL32.dll:ExitProcess "
    "KERNEL32.dll:FindClose KERNEL32.dll:FindFirstFileW KERNEL32.dll:FindNextFileW KERNEL32.dll:FlushFileBuffers "
    "KERNEL32.dll:GetCommandLineW KERNEL32.dll:GetCurrentDirectoryW KERNEL32.dll:GetCurrentProcessId KERNEL32.dll:GetExitCodeProcess "
    "KERNEL32.dll:GetFileAttributesW KERNEL32.dll:GetFileInformationByHandle KERNEL32.dll:GetFinalPathNameByHandleW KERNEL32.dll:GetFullPathNameW "
    "KERNEL32.dll:GetLastError KERNEL32.dll:GetStdHandle KERNEL32.dll:GetTickCount64 KERNEL32.dll:InitializeProcThreadAttributeList "
    "KERNEL32.dll:MoveFileExW KERNEL32.dll:OpenProcess KERNEL32.dll:ReadFile KERNEL32.dll:RemoveDirectoryW "
    "KERNEL32.dll:SetFilePointer KERNEL32.dll:SetHandleInformation KERNEL32.dll:SetLastError KERNEL32.dll:Sleep "
    "KERNEL32.dll:TerminateProcess KERNEL32.dll:UpdateProcThreadAttribute KERNEL32.dll:VirtualAlloc KERNEL32.dll:VirtualFree "
    "KERNEL32.dll:WaitForSingleObject KERNEL32.dll:WriteFile NTDLL.dll:NtCreateFile NTDLL.dll:NtQueryDirectoryFile "
    "NTDLL.dll:NtSetInformationFile";
static const link_t links[] = {
    {"cupidc.exe", imports_cupidc,
    "start.o long_path_start.o cupidc_main.o cupidc_emit.o "
    "cupidc_emit_asm.o cupidc_emit_asm_registers.o cupidc_emit_asm_x87.o cupidc_emit_calls.o cupidc_emit_data.o cupidc_emit_file_assembly.o cupidc_emit_float.o cupidc_emit_functions.o cupidc_emit_instructions.o cupidc_emit_types.o cupidc_emit_wide.o cupidc_emit_x86.o "
    "cupidc_ir.o "
    "cupidc_ir_assembly.o cupidc_ir_types.o cupidc_ir_stack.o cupidc_ir_expressions.o cupidc_ir_arithmetic.o cupidc_ir_stores.o cupidc_ir_initializers.o cupidc_ir_control.o cupidc_ir_functions.o cupidc_frontend.o "
    "cupidc_frontend_addresses.o cupidc_frontend_assembly_operands.o cupidc_frontend_assembly_validation.o cupidc_frontend_attributes.o cupidc_frontend_bindings.o cupidc_frontend_composite.o cupidc_frontend_constant_expression.o cupidc_frontend_conversions.o cupidc_frontend_declarations.o cupidc_frontend_declarators.o cupidc_frontend_definitions.o cupidc_frontend_floating_constants.o cupidc_frontend_initializers.o cupidc_frontend_layout_queries.o cupidc_frontend_literals.o cupidc_frontend_operators.o cupidc_frontend_postfix.o cupidc_frontend_publish.o cupidc_frontend_statements.o cupidc_frontend_static_values.o cupidc_frontend_syntax_nodes.o cupidc_frontend_types.o cupidc_type.o cupidc_pp.o "
    "cupidc_pp_lex.o cupidc_pp_expand.o cupidc_pp_condition.o cupidc_pp_directives.o "
    "ctool_host.o ctool.o elf32.o x86.o "
    "x86_decode.o x86_encode.o "
    "runtime.o path_encoding.o windows_utf8.o"},
    {"cupidasm.exe", imports_cupidasm,
    "start.o publication_start.o cupidasm_main.o cupidasm.o "
    "cupidasm_elf.o cupidasm_expr.o cupidasm_layout.o cupidasm_lex.o cupidasm_parse.o cupidasm_raw.o "
    "ctool_host.o ctool.o elf32.o x86.o "
    "x86_decode.o x86_encode.o "
    "publication_runtime.o runtime.o path_encoding.o windows_utf8_publication.o"},
    {"cupiddis.exe", imports_cupidc,
    "start.o long_path_start.o cupiddis_main.o cupiddis.o "
    "cupiddis_order.o cupiddis_policy.o cupiddis_raw.o cupiddis_render_code.o cupiddis_render_metadata.o "
    "ctool_host.o ctool.o elf32.o x86.o "
    "x86_decode.o x86_encode.o "
    "runtime.o path_encoding.o windows_utf8.o"},
    {"cupidld.exe", imports_cupidasm,
    "start.o publication_start.o cupidld_main.o cupidld.o "
    "ctool_host.o ctool.o elf32.o publication_runtime.o "
    "runtime.o path_encoding.o windows_utf8_publication.o"},
    {"cupidobj.exe", imports_cupidc,
    "start.o long_path_start.o cupidobj_main.o cupidobj.o "
    "iso_fixture_bundle.o ctool_host.o ctool.o elf32.o "
    "runtime.o path_encoding.o windows_utf8.o"},
    {"cupidbuild.exe", imports_cupidbuild,
    "start.o publication_start.o cupidbuild_start.o observer_thread.o "
    "generation_clock.o final_path_start.o cupidbuild_main.o cupidbuild.o "
    "cupidbuild_host.o ctool_host.o ctool.o elf32.o "
    "seed_manifest.o seed_release.o contract_parse_internal.o cupidbuild_artifacts.o "
    "artifact_size_policy.o user_syscall_abi.o cupidbuild_user_abi.o iso_fixture_bundle.o "
    "cupidbuild_iso.o cupidbuild_iso_capture.o cupidbuild_iso_image.o cupidbuild_iso_publication.o "
    "fat16_stage.o fat16_names.o disk_image.o cupidbuild_source_path.o "
    "cupidbuild_source_file.o cupidbuild_source_stage.o cupidbuild_disk_integer.o cupidbuild_disk_options.o "
    "cupidbuild_disk_input_discovery.o path_encoding.o publication_runtime.o runtime.o "
    "cupidbuild_sdk_manifest.o windows_utf8_build.o"},
};
#else
static const source_t compiler[] = {
    {"runtime.o", "/toolchain/hosted/i386-linux/runtime.cc", 1u},
    {"ctool.o", "/toolchain/ctool.cc", 0u},
    {"ctool_host.o", "/toolchain/ctool_host.cc", 0u},
    {"elf32.o", "/toolchain/elf32.cc", 0u},
    {"x86.o", "/toolchain/x86.cc", 0u},
    {"x86_decode.o", "/toolchain/x86_decode.cc", 0u},
    {"x86_encode.o", "/toolchain/x86_encode.cc", 0u},
    {"cupidc_pp.o", "/toolchain/cupidc_pp.cc", 0u},
    {"cupidc_pp_lex.o", "/toolchain/cupidc_pp_lex.cc", 0u},
    {"cupidc_pp_expand.o", "/toolchain/cupidc_pp_expand.cc", 0u},
    {"cupidc_pp_condition.o", "/toolchain/cupidc_pp_condition.cc", 0u},
    {"cupidc_pp_directives.o", "/toolchain/cupidc_pp_directives.cc", 0u},
    {"cupidc_type.o", "/toolchain/cupidc_type.cc", 0u},
    {"cupidc_frontend.o", "/toolchain/cupidc_frontend.cc", 0u},
    {"cupidc_frontend_addresses.o", "/toolchain/cupidc_frontend_addresses.cc", 0u},
    {"cupidc_frontend_assembly_operands.o", "/toolchain/cupidc_frontend_assembly_operands.cc", 0u},
    {"cupidc_frontend_assembly_validation.o", "/toolchain/cupidc_frontend_assembly_validation.cc", 0u},
    {"cupidc_frontend_attributes.o", "/toolchain/cupidc_frontend_attributes.cc", 0u},
    {"cupidc_frontend_bindings.o", "/toolchain/cupidc_frontend_bindings.cc", 0u},
    {"cupidc_frontend_composite.o", "/toolchain/cupidc_frontend_composite.cc", 0u},
    {"cupidc_frontend_constant_expression.o", "/toolchain/cupidc_frontend_constant_expression.cc", 0u},
    {"cupidc_frontend_conversions.o", "/toolchain/cupidc_frontend_conversions.cc", 0u},
    {"cupidc_frontend_declarations.o", "/toolchain/cupidc_frontend_declarations.cc", 0u},
    {"cupidc_frontend_declarators.o", "/toolchain/cupidc_frontend_declarators.cc", 0u},
    {"cupidc_frontend_definitions.o", "/toolchain/cupidc_frontend_definitions.cc", 0u},
    {"cupidc_frontend_floating_constants.o", "/toolchain/cupidc_frontend_floating_constants.cc", 0u},
    {"cupidc_frontend_initializers.o", "/toolchain/cupidc_frontend_initializers.cc", 0u},
    {"cupidc_frontend_layout_queries.o", "/toolchain/cupidc_frontend_layout_queries.cc", 0u},
    {"cupidc_frontend_literals.o", "/toolchain/cupidc_frontend_literals.cc", 0u},
    {"cupidc_frontend_operators.o", "/toolchain/cupidc_frontend_operators.cc", 0u},
    {"cupidc_frontend_postfix.o", "/toolchain/cupidc_frontend_postfix.cc", 0u},
    {"cupidc_frontend_publish.o", "/toolchain/cupidc_frontend_publish.cc", 0u},
    {"cupidc_frontend_statements.o", "/toolchain/cupidc_frontend_statements.cc", 0u},
    {"cupidc_frontend_static_values.o", "/toolchain/cupidc_frontend_static_values.cc", 0u},
    {"cupidc_frontend_syntax_nodes.o", "/toolchain/cupidc_frontend_syntax_nodes.cc", 0u},
    {"cupidc_frontend_types.o", "/toolchain/cupidc_frontend_types.cc", 0u},
    {"cupidc_ir.o", "/toolchain/cupidc_ir.cc", 0u},
    {"cupidc_ir_assembly.o", "/toolchain/cupidc_ir_assembly.cc", 0u},
    {"cupidc_ir_types.o", "/toolchain/cupidc_ir_types.cc", 0u},
    {"cupidc_ir_stack.o", "/toolchain/cupidc_ir_stack.cc", 0u},
    {"cupidc_ir_expressions.o", "/toolchain/cupidc_ir_expressions.cc", 0u},
    {"cupidc_ir_arithmetic.o", "/toolchain/cupidc_ir_arithmetic.cc", 0u},
    {"cupidc_ir_stores.o", "/toolchain/cupidc_ir_stores.cc", 0u},
    {"cupidc_ir_initializers.o", "/toolchain/cupidc_ir_initializers.cc", 0u},
    {"cupidc_ir_control.o", "/toolchain/cupidc_ir_control.cc", 0u},
    {"cupidc_ir_functions.o", "/toolchain/cupidc_ir_functions.cc", 0u},
    {"cupidc_emit.o", "/toolchain/cupidc_emit.cc", 0u},
    {"cupidc_emit_asm.o", "/toolchain/cupidc_emit_asm.cc", 0u},
    {"cupidc_emit_asm_registers.o", "/toolchain/cupidc_emit_asm_registers.cc", 0u},
    {"cupidc_emit_asm_x87.o", "/toolchain/cupidc_emit_asm_x87.cc", 0u},
    {"cupidc_emit_calls.o", "/toolchain/cupidc_emit_calls.cc", 0u},
    {"cupidc_emit_data.o", "/toolchain/cupidc_emit_data.cc", 0u},
    {"cupidc_emit_file_assembly.o", "/toolchain/cupidc_emit_file_assembly.cc", 0u},
    {"cupidc_emit_float.o", "/toolchain/cupidc_emit_float.cc", 0u},
    {"cupidc_emit_functions.o", "/toolchain/cupidc_emit_functions.cc", 0u},
    {"cupidc_emit_instructions.o", "/toolchain/cupidc_emit_instructions.cc", 0u},
    {"cupidc_emit_types.o", "/toolchain/cupidc_emit_types.cc", 0u},
    {"cupidc_emit_wide.o", "/toolchain/cupidc_emit_wide.cc", 0u},
    {"cupidc_emit_x86.o", "/toolchain/cupidc_emit_x86.cc", 0u},
    {"cupidc_main.o", "/toolchain/cupidc_main.cc", 0u},
};
static const source_t assembly[] = {
    {"start.o", "toolchain/hosted/i386-linux/start.asm", 0u},
};
static const source_t peers[] = {
    {"cupidasm.o", "/toolchain/cupidasm.cc", 0u},
    {"cupidasm_elf.o", "/toolchain/cupidasm_elf.cc", 0u},
    {"cupidasm_expr.o", "/toolchain/cupidasm_expr.cc", 0u},
    {"cupidasm_layout.o", "/toolchain/cupidasm_layout.cc", 0u},
    {"cupidasm_lex.o", "/toolchain/cupidasm_lex.cc", 0u},
    {"cupidasm_parse.o", "/toolchain/cupidasm_parse.cc", 0u},
    {"cupidasm_raw.o", "/toolchain/cupidasm_raw.cc", 0u},
    {"cupidasm_main.o", "/toolchain/cupidasm_main.cc", 0u},
    {"cupiddis.o", "/toolchain/cupiddis.cc", 0u},
    {"cupiddis_order.o", "/toolchain/cupiddis_order.cc", 0u},
    {"cupiddis_policy.o", "/toolchain/cupiddis_policy.cc", 0u},
    {"cupiddis_raw.o", "/toolchain/cupiddis_raw.cc", 0u},
    {"cupiddis_render_code.o", "/toolchain/cupiddis_render_code.cc", 0u},
    {"cupiddis_render_metadata.o", "/toolchain/cupiddis_render_metadata.cc", 0u},
    {"cupiddis_main.o", "/toolchain/cupiddis_main.cc", 0u},
    {"cupidobj.o", "/toolchain/cupidobj.cc", 0u},
    {"cupidobj_main.o", "/toolchain/cupidobj_main.cc", 0u},
    {"cupidld.o", "/toolchain/cupidld.cc", 0u},
    {"cupidld_main.o", "/toolchain/cupidld_main.cc", 0u},
    {"cupidbuild.o", "/toolchain/cupidbuild.cc", 0u},
    {"cupidbuild_host.o", "/toolchain/cupidbuild_host.cc", 0u},
    {"cupidbuild_main.o", "/toolchain/cupidbuild_main.cc", 0u},
    {"seed_manifest.o", "/toolchain/seed_manifest.cc", 0u},
    {"seed_release.o", "/toolchain/seed_release.cc", 0u},
    {"contract_parse_internal.o", "/toolchain/contract_parse_internal.cc", 0u},
    {"cupidbuild_artifacts.o", "/toolchain/cupidbuild_artifacts.cc", 0u},
    {"artifact_size_policy.o", "/toolchain/artifact_size_policy.cc", 0u},
    {"user_syscall_abi.o", "/toolchain/user_syscall_abi.cc", 0u},
    {"cupidbuild_user_abi.o", "/toolchain/cupidbuild_user_abi.cc", 0u},
    {"iso_fixture_bundle.o", "/toolchain/iso_fixture_bundle.cc", 0u},
    {"cupidbuild_iso.o", "/toolchain/cupidbuild_iso.cc", 0u},
    {"cupidbuild_iso_capture.o", "/toolchain/cupidbuild_iso_capture.cc", 0u},
    {"cupidbuild_iso_image.o", "/toolchain/cupidbuild_iso_image.cc", 0u},
    {"cupidbuild_iso_publication.o", "/toolchain/cupidbuild_iso_publication.cc", 0u},
    {"fat16_stage.o", "/toolchain/fat16_stage.cc", 0u},
    {"fat16_names.o", "/toolchain/fat16_names.cc", 0u},
    {"disk_image.o", "/toolchain/disk_image.cc", 0u},
    {"cupidbuild_source_path.o", "/toolchain/cupidbuild_source_path.cc", 0u},
    {"cupidbuild_source_file.o", "/toolchain/cupidbuild_source_file.cc", 0u},
    {"cupidbuild_source_stage.o", "/toolchain/cupidbuild_source_stage.cc", 0u},
    {"cupidbuild_disk_integer.o", "/toolchain/cupidbuild_disk_integer.cc", 0u},
    {"cupidbuild_disk_options.o", "/toolchain/cupidbuild_disk_options.cc", 0u},
    {"cupidbuild_disk_input_discovery.o", "/toolchain/cupidbuild_disk_input_discovery.cc", 0u},
    {"path_encoding.o", "/toolchain/path_encoding.cc", 0u},
    {"cupidbuild_sdk_manifest.o", "/toolchain/tests/toolchain_manifest_contract.cc", 0u},
};
static const link_t links[] = {
    {"cupidc.elf", NULL,
    "start.o cupidc_main.o cupidc_emit.o "
    "cupidc_emit_asm.o cupidc_emit_asm_registers.o cupidc_emit_asm_x87.o cupidc_emit_calls.o cupidc_emit_data.o cupidc_emit_file_assembly.o cupidc_emit_float.o cupidc_emit_functions.o cupidc_emit_instructions.o cupidc_emit_types.o cupidc_emit_wide.o cupidc_emit_x86.o "
    "cupidc_ir.o "
    "cupidc_ir_assembly.o cupidc_ir_types.o cupidc_ir_stack.o cupidc_ir_expressions.o cupidc_ir_arithmetic.o cupidc_ir_stores.o cupidc_ir_initializers.o cupidc_ir_control.o cupidc_ir_functions.o "
    "cupidc_frontend.o "
    "cupidc_frontend_addresses.o cupidc_frontend_assembly_operands.o cupidc_frontend_assembly_validation.o cupidc_frontend_attributes.o cupidc_frontend_bindings.o cupidc_frontend_composite.o cupidc_frontend_constant_expression.o cupidc_frontend_conversions.o cupidc_frontend_declarations.o cupidc_frontend_declarators.o cupidc_frontend_definitions.o cupidc_frontend_floating_constants.o cupidc_frontend_initializers.o cupidc_frontend_layout_queries.o cupidc_frontend_literals.o cupidc_frontend_operators.o cupidc_frontend_postfix.o cupidc_frontend_publish.o cupidc_frontend_statements.o cupidc_frontend_static_values.o cupidc_frontend_syntax_nodes.o cupidc_frontend_types.o cupidc_type.o cupidc_pp.o "
    "cupidc_pp_lex.o cupidc_pp_expand.o cupidc_pp_condition.o cupidc_pp_directives.o ctool_host.o "
    "ctool.o elf32.o x86.o "
    "x86_decode.o x86_encode.o runtime.o"},
    {"cupidasm.elf", NULL,
    "start.o cupidasm_main.o cupidasm.o "
    "cupidasm_elf.o cupidasm_expr.o cupidasm_layout.o cupidasm_lex.o cupidasm_parse.o cupidasm_raw.o ctool_host.o "
    "ctool.o elf32.o x86.o "
    "x86_decode.o x86_encode.o runtime.o"},
    {"cupiddis.elf", NULL,
    "start.o cupiddis_main.o cupiddis.o "
    "cupiddis_order.o cupiddis_policy.o cupiddis_raw.o cupiddis_render_code.o cupiddis_render_metadata.o ctool_host.o "
    "ctool.o elf32.o x86.o "
    "x86_decode.o x86_encode.o runtime.o"},
    {"cupidld.elf", NULL,
    "start.o cupidld_main.o cupidld.o ctool_host.o "
    "ctool.o elf32.o runtime.o"},
    {"cupidobj.elf", NULL,
    "start.o cupidobj_main.o cupidobj.o iso_fixture_bundle.o "
    "ctool_host.o ctool.o elf32.o runtime.o"},
    {"cupidbuild.elf", NULL,
    "start.o cupidbuild_main.o cupidbuild.o cupidbuild_host.o "
    "ctool_host.o ctool.o elf32.o seed_manifest.o "
    "seed_release.o contract_parse_internal.o cupidbuild_artifacts.o artifact_size_policy.o "
    "user_syscall_abi.o cupidbuild_user_abi.o iso_fixture_bundle.o cupidbuild_iso.o "
    "cupidbuild_iso_capture.o cupidbuild_iso_image.o cupidbuild_iso_publication.o fat16_stage.o "
    "fat16_names.o disk_image.o cupidbuild_source_path.o cupidbuild_source_file.o "
    "cupidbuild_source_stage.o cupidbuild_disk_integer.o cupidbuild_disk_options.o cupidbuild_disk_input_discovery.o "
    "path_encoding.o runtime.o cupidbuild_sdk_manifest.o"},
};
#endif

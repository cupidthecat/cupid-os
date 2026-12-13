## @file build_graph_windows.py
#  @brief Check the Windows programs and PE32 comparisons in the bootstrap.
"""Verify the stage commands, native runs and independent image reader."""

from __future__ import annotations

import ast
import functools

if __package__:
    from tools.build_graph_ast import Function, fingerprint, stable_shape
    from tools.build_graph_features import AuditError
else:
    from build_graph_ast import Function, fingerprint, stable_shape
    from build_graph_features import AuditError


def expression_shape(source: str) -> str:
    return stable_shape(ast.parse(source, mode="eval").body)


def _validate_image_reader(bootstrap_tree: ast.Module, bootstrap_source: str) -> None:
    """Require the independent PE reader to check the image bytes and section bounds."""
    parser_functions = [
        statement
        for statement in bootstrap_tree.body
        if isinstance(statement, (ast.FunctionDef, ast.AsyncFunctionDef))
        and statement.name == "_validate_static_i386_pe32_bytes"
    ]
    parser_wrappers = [
        statement
        for statement in bootstrap_tree.body
        if isinstance(statement, (ast.FunctionDef, ast.AsyncFunctionDef))
        and statement.name == "_validate_static_i386_pe32"
    ]
    parser_source = (
        ast.get_source_segment(bootstrap_source, parser_functions[0]) or ""
        if len(parser_functions) == 1
        else ""
    )
    required_import_parser_fragments = (
        ') = sections[".idata"]',
        "relative_rva = rva - idata_virtual_address",
        "size <= idata_raw_size - relative_rva",
        "size <= idata_virtual_size - relative_rva",
        "idata_raw_offset + relative_rva",
        "idata_raw_offset\n"
        "                    + min(idata_raw_size, idata_virtual_size)",
    )
    import_parser_is_confined = (
        all(
            parser_source.count(fragment) == 1
            for fragment in required_import_parser_fragments
        )
        and "for section in sections.values()" not in parser_source
    )

    parser_nodes = tuple(ast.walk(parser_functions[0])) if len(parser_functions) == 1 else ()

    @functools.cache
    def immediate_raise_messages(node: ast.If) -> set[str]:
        return {
            child.value
            for statement in node.body
            if isinstance(statement, ast.Raise)
            for child in ast.walk(statement)
            if isinstance(child, ast.Constant) and isinstance(child.value, str)
        }

    def guarded_terms(message: str) -> frozenset[str] | None:
        if len(parser_functions) != 1:
            return None
        matches: list[frozenset[str]] = []
        for node in parser_nodes:
            if not isinstance(node, ast.If) or not any(
                message in candidate
                for candidate in immediate_raise_messages(node)
            ):
                continue
            terms = (
                node.test.values
                if isinstance(node.test, ast.BoolOp)
                and isinstance(node.test.op, ast.Or)
                else (node.test,)
            )
            matches.append(frozenset(stable_shape(term) for term in terms))
        return matches[0] if len(matches) == 1 else None

    expected_guard_terms = {
        "noncanonical DOS stub": (
            "data[:len(_FIXED_PE32_DOS_STUB)] != _FIXED_PE32_DOS_STUB",
        ),
        "no PE signature": ("data[pe_offset:pe_offset + 4] != b'PE\\0\\0'",),
        "invalid PE32 COFF header": (
            "machine != 0x014C",
            "section_count == 0",
            "section_count > (5 if has_imports else 4)",
            "timestamp != 0",
            "symbol_table != 0",
            "symbol_count != 0",
            "optional_size != 0x00E0",
            "characteristics != 0x0103",
        ),
        "is not PE32": ("read_u16(optional_offset, 'PE32 magic') != 0x010B",),
        "invalid PE32 image layout": (
            "linker_major != 0",
            "linker_minor != 0",
            "image_base != 0x00400000",
            "section_alignment != 0x1000",
            "file_alignment != 0x0200",
            "read_u16(optional_offset + 40, 'PE32 OS major version') != 6",
            "read_u16(optional_offset + 42, 'PE32 OS minor version') != 0",
            "read_u16(optional_offset + 44, 'PE32 image major version') != 0",
            "read_u16(optional_offset + 46, 'PE32 image minor version') != 0",
            "read_u16(optional_offset + 48, 'PE32 subsystem major version') != 6",
            "read_u16(optional_offset + 50, 'PE32 subsystem minor version') != 0",
            "read_u32(optional_offset + 52, 'PE32 Win32 version') != 0",
            "image_size == 0",
            "image_size % section_alignment != 0",
            "headers_size == 0",
            "headers_size % file_alignment != 0",
            "headers_size > len(data)",
            "checksum != 0",
            "subsystem != 3",
            "dll_characteristics != 0x0100",
            "stack_reserve != 0x00100000",
            "stack_commit != 0x00100000",
            "heap_reserve != 0x00100000",
            "heap_commit != 0x00001000",
            "loader_flags != 0",
            "directory_count != 16",
            "expected_entry < image_base",
            "entry_rva != expected_entry - image_base",
        ),
        "unexpected PE32 data directory": (
            "directory not in ((1, 12) if has_imports else ()) and entry != (0, 0)",
        ),
        "omits its PE32 import directories": (
            "has_imports and (directories[1] == (0, 0) or directories[12] == (0, 0))",
        ),
        "noncanonical PE32 header extent": (
            "headers_size != expected_headers_size",
            "any(data[section_table_end:headers_size])",
        ),
        "invalid PE32 section profile": (
            "expected is None",
            "expected[0] <= previous_section_rank",
            "section_characteristics != expected[1]",
            "raw_name != name.encode('ascii').ljust(8, b'\\0')",
            "read_u32(offset + 24, 'PE32 relocation offset') != 0",
            "read_u32(offset + 28, 'PE32 line offset') != 0",
            "read_u16(offset + 32, 'PE32 relocation count') != 0",
            "read_u16(offset + 34, 'PE32 line count') != 0",
        ),
        "has an empty PE32 section": ("virtual_size == 0",),
        "noncanonical PE32 section address": (
            "virtual_address != expected_virtual_address",
        ),
        "PE32 section outside its image": ("virtual_end > image_size",),
        "invalid PE32 file section": (
            "name == '.bss'",
            "raw_offset != expected_raw_offset",
            "raw_offset < headers_size",
            "raw_size != expected_section_raw_size",
            "virtual_size > raw_size",
        ),
        "nonzero PE32 section padding": (
            "any(data[raw_offset + virtual_size:raw_offset + raw_size])",
        ),
        "invalid empty PE32 section": (
            "raw_offset != 0",
            "name != '.bss'",
        ),
        "invalid PE32 image extent": (
            "previous_section_rank < 0",
            "expected_raw_offset != len(data)",
            "expected_image_size != image_size",
            "code_size != expected_code_size",
            "initialized_size != expected_initialized_size",
            "uninitialized_size != expected_uninitialized_size",
            "base_of_code != expected_base_of_code",
            "base_of_data != expected_base_of_data",
        ),
        "entry is not file-backed PE32 executable code": (
            "not entry_is_file_backed_executable",
        ),
        "omits its PE32 import section": ("'.idata' not in sections",),
        "noncanonical PE32 import directory": (
            "import_rva != idata_virtual_address",
            "import_size != expected_import_size",
        ),
        "stateful PE32 import descriptor": (
            "timestamp != 0",
            "forwarder != 0",
        ),
        "noncanonical PE32 import lookup layout": (
            "lookup_rva != idata_virtual_address + cursor",
        ),
        "noncanonical PE32 import address layout": (
            "iat_rva != idata_virtual_address + cursor",
        ),
        "noncanonical PE32 import name layout": (
            "name_rva != idata_virtual_address + cursor",
        ),
        "unexpected PE32 import library": (
            "rva_string(name_rva, 'import library') != library",
            "data[library_offset:library_offset + len(encoded_library)] "
            "!= encoded_library",
        ),
        "unexpected PE32 import procedure": (
            "lookup != expected_hint_rva",
            "iat != lookup",
            "read_u16(hint_offset, 'PE32 import hint') != 0",
            "data[hint_offset + 2:hint_offset + 2 + "
            "len(encoded_procedure)] != encoded_procedure",
            "rva_string(expected_hint_rva + 2, 'import procedure') != procedure",
        ),
        "unterminated PE32 import thunk table": (
            "read_u32(lookup_offset + len(procedures) * 4, "
            "'PE32 import lookup terminator') != 0",
            "read_u32(iat_offset + len(procedures) * 4, "
            "'PE32 import address terminator') != 0",
        ),
        "has nonzero PE32 import alignment": ("data[alignment_offset] != 0",),
        "has no null PE32 import descriptor": (
            "any(data[descriptor_offset + len(expected_imports) * 20:"
            "descriptor_offset + (len(expected_imports) + 1) * 20])",
        ),
        "noncanonical PE32 import section extent": (
            "cursor != idata_virtual_size",
        ),
        "noncanonical PE32 IAT directory": (
            "directories[12] != (first_iat, iat_end - first_iat)",
        ),
    }
    parser_guards_match = all(
        guarded_terms(message)
        == frozenset(expression_shape(term) for term in terms)
        for message, terms in expected_guard_terms.items()
    )

    def assignment_shapes(name: str) -> list[str]:
        if len(parser_functions) != 1:
            return []
        return [
            stable_shape(node.value)
            for node in parser_nodes
            if isinstance(node, ast.Assign)
            and len(node.targets) == 1
            and isinstance(node.targets[0], ast.Name)
            and node.targets[0].id == name
        ]

    expected_field_assignments = {
        "pe_offset": "read_u32(0x3C, 'DOS PE offset')",
        "optional_offset": "pe_offset + 24",
        "linker_major": "data[optional_offset + 2]",
        "linker_minor": "data[optional_offset + 3]",
        "code_size": "read_u32(optional_offset + 4, 'PE32 code size')",
        "initialized_size": (
            "read_u32(optional_offset + 8, 'PE32 initialized data size')"
        ),
        "uninitialized_size": (
            "read_u32(optional_offset + 12, 'PE32 uninitialized data size')"
        ),
        "entry_rva": "read_u32(optional_offset + 16, 'PE32 entry RVA')",
        "base_of_code": "read_u32(optional_offset + 20, 'PE32 code base')",
        "base_of_data": "read_u32(optional_offset + 24, 'PE32 data base')",
        "image_base": "read_u32(optional_offset + 28, 'PE32 image base')",
        "section_alignment": (
            "read_u32(optional_offset + 32, 'PE32 section alignment')"
        ),
        "file_alignment": (
            "read_u32(optional_offset + 36, 'PE32 file alignment')"
        ),
        "image_size": "read_u32(optional_offset + 56, 'PE32 image size')",
        "headers_size": "read_u32(optional_offset + 60, 'PE32 header size')",
        "checksum": "read_u32(optional_offset + 64, 'PE32 checksum')",
        "subsystem": "read_u16(optional_offset + 68, 'PE32 subsystem')",
        "dll_characteristics": (
            "read_u16(optional_offset + 70, 'PE32 DLL characteristics')"
        ),
        "stack_reserve": (
            "read_u32(optional_offset + 72, 'PE32 stack reserve')"
        ),
        "stack_commit": (
            "read_u32(optional_offset + 76, 'PE32 stack commit')"
        ),
        "heap_reserve": (
            "read_u32(optional_offset + 80, 'PE32 heap reserve')"
        ),
        "heap_commit": "read_u32(optional_offset + 84, 'PE32 heap commit')",
        "loader_flags": "read_u32(optional_offset + 88, 'PE32 loader flags')",
        "directory_count": (
            "read_u32(optional_offset + 92, 'PE32 directory count')"
        ),
        "section_offset": "optional_offset + optional_size",
        "section_table_end": "section_offset + section_count * 40",
        "expected_headers_size": (
            "(section_table_end + file_alignment - 1) "
            "// file_alignment * file_alignment"
        ),
        "section_characteristics": (
            "read_u32(offset + 36, 'PE32 section characteristics')"
        ),
        "expected_section_raw_size": (
            "(virtual_size + file_alignment - 1) // file_alignment * file_alignment"
        ),
        "expected_image_size": (
            "(greatest_virtual_end + section_alignment - 1) "
            "// section_alignment * section_alignment"
        ),
    }
    parser_fields_match = all(
        assignment_shapes(name) == [expression_shape(expression)]
        for name, expression in expected_field_assignments.items()
    )

    expected_sections_values: list[object] = []
    if len(parser_functions) == 1:
        for node in parser_nodes:
            if (
                isinstance(node, ast.Assign)
                and len(node.targets) == 1
                and isinstance(node.targets[0], ast.Name)
                and node.targets[0].id == "expected_sections"
            ):
                try:
                    expected_sections_values.append(
                        ast.literal_eval(node.value)
                    )
                except (TypeError, ValueError):
                    expected_sections_values.append(None)

    expected_dos_stub = bytes.fromhex(
        "4d5a90000300000004000000ffff0000"
        "b8000000000000004000000000000000"
        "00000000000000000000000000000000"
        "00000000000000000000000080000000"
        "0e1fba0e00b409cd21b8014ccd215468"
        "69732070726f6772616d2063616e6e6f"
        "742062652072756e20696e20444f5320"
        "6d6f64652e0d0d0a2400000000000000"
    )
    dos_stub_values: list[bytes | None] = []
    for node in bootstrap_tree.body:
        if (
            not isinstance(node, ast.Assign)
            or len(node.targets) != 1
            or not isinstance(node.targets[0], ast.Name)
            or node.targets[0].id != "_FIXED_PE32_DOS_STUB"
            or not isinstance(node.value, ast.Call)
            or node.value.keywords
            or len(node.value.args) != 1
            or not isinstance(node.value.func, ast.Attribute)
            or node.value.func.attr != "fromhex"
            or not isinstance(node.value.func.value, ast.Name)
            or node.value.func.value.id != "bytes"
            or not isinstance(node.value.args[0], ast.Constant)
            or not isinstance(node.value.args[0].value, str)
        ):
            continue
        try:
            dos_stub_values.append(bytes.fromhex(node.value.args[0].value))
        except ValueError:
            dos_stub_values.append(None)

    parser_reads_image = False
    if len(parser_wrappers) == 1:
        wrapper_calls = [
            node.value
            for node in parser_wrappers[0].body
            if isinstance(node, ast.Expr)
            and isinstance(node.value, ast.Call)
            and isinstance(node.value.func, ast.Name)
            and node.value.func.id == "_validate_static_i386_pe32_bytes"
        ]
        parser_reads_image = (
            len(wrapper_calls) == 1
            and len(wrapper_calls[0].args) == 4
            and not wrapper_calls[0].keywords
            and stable_shape(wrapper_calls[0].args[0])
            == expression_shape("path.read_bytes()")
            and stable_shape(wrapper_calls[0].args[1])
            == expression_shape("path.name")
            and stable_shape(wrapper_calls[0].args[2])
            == expression_shape("expected_entry")
            and stable_shape(wrapper_calls[0].args[3])
            == expression_shape("expected_imports")
        )
    parser_unpack_shapes = (
        {
            stable_shape(node)
            for node in parser_nodes
            if isinstance(node, ast.Call)
            and isinstance(node.func, ast.Attribute)
            and isinstance(node.func.value, ast.Name)
            and node.func.value.id == "struct"
            and node.func.attr == "unpack_from"
        }
        if len(parser_functions) == 1
        else set()
    )
    expected_unpack_shapes = {
        expression_shape("struct.unpack_from('<H', data, offset)"),
        expression_shape("struct.unpack_from('<I', data, offset)"),
        expression_shape(
            "struct.unpack_from('<HHIIIHH', data, pe_offset + 4)"
        ),
        expression_shape("struct.unpack_from('<IIII', data, offset + 8)"),
        expression_shape(
            "struct.unpack_from('<IIIII', data, descriptor_offset + library_index * 20)"
        ),
    }
    dos_range_indices = (
        [
            index
            for index, statement in enumerate(parser_functions[0].body)
            if isinstance(statement, ast.Expr)
            and stable_shape(statement.value)
            == expression_shape(
                "require_range(0, len(_FIXED_PE32_DOS_STUB), 'DOS header')"
            )
        ]
        if len(parser_functions) == 1
        else []
    )
    dos_guard_indices = (
        [
            index
            for index, statement in enumerate(parser_functions[0].body)
            if isinstance(statement, ast.If)
            and any(
                "noncanonical DOS stub" in message
                for message in immediate_raise_messages(statement)
            )
        ]
        if len(parser_functions) == 1
        else []
    )
    if (
        len(parser_functions) != 1
        or len(parser_wrappers) != 1
        or not import_parser_is_confined
        or not parser_reads_image
        or parser_unpack_shapes != expected_unpack_shapes
        or not parser_fields_match
        or not parser_guards_match
        or expected_sections_values
        != [
            {
                ".text": (0, 0x60000020),
                ".rodata": (1, 0x40000040),
                ".data": (2, 0xC0000040),
                ".bss": (3, 0xC0000080),
            }
        ]
        or dos_stub_values != [expected_dos_stub]
        or len(dos_range_indices) != 1
        or len(dos_guard_indices) != 1
        or dos_range_indices[0] >= dos_guard_indices[0]
    ):
        raise AuditError(
            "Cupid Toolchain fixed-point PE32 behavior differs: "
            "the independent image reader no longer checks the expected layout"
        )


def _validate_native_runs(
    bootstrap_tree: ast.Module,
    bootstrap_source: str,
    behavior_function: Function,
    windows_publication_compile: tuple[int, ast.Call] | None,
    windows_publication_assembly: tuple[int, ast.Call] | None,
) -> str:
    """Check native generation and return its source for the stage label check."""
    def named_top_level_guards(result_name: str) -> list[ast.If]:
        return [
            statement
            for statement in behavior_function.body
            if isinstance(statement, ast.If)
            and any(
                isinstance(node, ast.Name) and node.id == result_name
                for node in ast.walk(statement.test)
            )
        ]

    expected_windows_publication_assignment_fingerprints = {
        "windows_cupidld_imports": (
            "85333e6ef0dfa77ed7e1702ae797b7a7cd0fc792932728a13763720155fb6e7d"
        ),
        "windows_native_tool_imports": (
            "350eb3510dfbf09071b16acbfd6b07893841cdd27eb5753d810e7c11fe981296"
        ),
        "windows_native_stage_two_extras": (
            "f8aadcafe8a7ab01a19d7dd7dbd061af0f8ab4ce6492a7636a4c287156cb2242"
        ),
        "windows_native_stage_three_extras": (
            "43867fd33b1d835eb1dde84ace50e4cd2005e82cc33bb20046559e71c6a6724e"
        ),
    }
    windows_publication_assignments_match = all(
        [
            fingerprint(statement)
            for statement in behavior_function.body
            if isinstance(statement, ast.Assign)
            and len(statement.targets) == 1
            and isinstance(statement.targets[0], ast.Name)
            and statement.targets[0].id == name
        ]
        == [expected]
        for name, expected in expected_windows_publication_assignment_fingerprints.items()
    )

    publication_compile_guards = named_top_level_guards(
        "windows_publication_compile_result"
    )
    publication_assembly_guards = named_top_level_guards(
        "windows_publication_assembly_result"
    )
    windows_publication_stage_shapes_match = (
        windows_publication_compile is not None
        and fingerprint(windows_publication_compile[1])
        == "80071204c8881b9db1ce19c5fd36857553d623ff2e5ef642f326902bc61c2f7a"
        and windows_publication_assembly is not None
        and fingerprint(windows_publication_assembly[1])
        == "54b318306cd4b845fcc15d048bc5ac067212c6e0dd6c489fe270f86aff49ae32"
        and len(publication_compile_guards) == 1
        and fingerprint(publication_compile_guards[0])
        == "d254e1a6613eb2f486f79dfbff871f8382803d0479e3837b8352d5b233e9c356"
        and len(publication_assembly_guards) == 1
        and fingerprint(publication_assembly_guards[0])
        == "bdc9027b53a956023d2484764e01f2d2f1d98533aed6272107f6f0b91f113c59"
    )

    native_windows_blocks = [
        (index, statement)
        for index, statement in enumerate(behavior_function.body)
        if isinstance(statement, ast.If)
        and stable_shape(statement.test) == expression_shape("os.name == 'nt'")
    ]
    expected_native_windows_block_fingerprints = (
        "086d3cc5fd6ea99b8aad00ad20792d4cc6fa3ed30df1d9949b443d0a5e3c9c26",
        "e99702dccec790d0028f4b82eb69065930b102ef6863c8252e1646f8f2b91b01",
        "5cdaf953ccf38b4a6c16e47dbe9da1af531f6ae1d487c4f4ae59353e7209fb3a",
    )
    native_windows_control_flow_matches = (
        len(native_windows_blocks) == 4
        and tuple(
            fingerprint(block)
            for _index, block in native_windows_blocks[1:]
        )
        == expected_native_windows_block_fingerprints
    )

    def behavior_guard_terms(
        statements: list[ast.stmt],
        message: str | tuple[str, ...],
    ) -> frozenset[str] | None:
        matches: list[frozenset[str]] = []
        for node in statements:
            if not isinstance(node, ast.If):
                continue
            matched_raise = False
            for statement in node.body:
                if (
                    not isinstance(statement, ast.Raise)
                    or statement.exc is None
                ):
                    continue
                constants = tuple(
                    child.value
                    for child in ast.walk(statement.exc)
                    if isinstance(child, ast.Constant)
                    and isinstance(child.value, str)
                )
                if isinstance(message, str):
                    matched_raise = message in constants
                else:
                    matched_raise = all(
                        fragment in constants for fragment in message
                    )
                if matched_raise:
                    break
            if not matched_raise:
                continue
            terms = (
                node.test.values
                if isinstance(node.test, ast.BoolOp)
                and isinstance(node.test.op, ast.Or)
                else (node.test,)
            )
            matches.append(frozenset(stable_shape(term) for term in terms))
        return matches[0] if len(matches) == 1 else None

    expected_native_guard_terms = {
        "cupiddis": (
            "reference_disassembly.returncode != 0",
            "reference_disassembly.stderr",
            "native_help.returncode != 0",
            "'usage: cupiddis' not in native_help.stdout",
            "native_help.stderr",
            "native_disassembly.returncode != 0",
            "native_disassembly.stdout != reference_disassembly.stdout",
            "native_disassembly.stderr",
            "reference_valid_target.returncode != 0",
            "reference_valid_target.stdout",
            "reference_valid_target.stderr",
            "native_valid_target.returncode != 0",
            "native_valid_target.stdout",
            "native_valid_target.stderr",
            "reference_invalid_target.returncode != 1",
            "reference_invalid_target.stdout",
            "'1 of 1 direct relative targets invalid' not in "
            "reference_invalid_target.stderr",
            "'1 outside image' not in reference_invalid_target.stderr",
            "native_invalid_target.returncode != 1",
            "native_invalid_target.stdout",
            "'1 of 1 direct relative targets invalid' not in "
            "native_invalid_target.stderr",
            "'1 outside image' not in native_invalid_target.stderr",
            "native_missing.returncode != 1",
            "native_missing.stdout",
            "'cannot load' not in native_missing.stderr",
            "'not_found' not in native_missing.stderr",
        ),
        "runtime_contract": (
            "native_contract.returncode != 0",
            "native_contract.stdout != 'Cupid-built Windows tool runtime: ok\\n'",
            "native_contract.stderr",
            "not contract_output.is_file()",
            "contract_output.read_bytes() != b'headtail'",
            "native_contract_failure.returncode != 41",
            "native_contract_failure.stdout",
            "'windows runtime arguments: bad' not in native_contract_failure.stderr",
        ),
        "native_tools": (
            "reference_help.returncode != 0",
            "reference_help.stderr",
            "native_help.returncode != 0",
            "native_help.stdout != reference_help.stdout",
            "native_help.stderr",
            "native_success.returncode != 0",
            "native_success.stdout",
            "native_success.stderr",
            "native_output.read_bytes() != reference_output.read_bytes()",
            "native_failure.returncode != 1",
            "native_failure.stdout",
            "failure_diagnostic not in native_failure.stderr",
            "failure_output.read_bytes() != sentinel",
        ),
        "cupidld": (
            "reference_cupidld_help.returncode != 0",
            "reference_cupidld_help.stderr",
            "native_cupidld_help.returncode != 0",
            "native_cupidld_help.stdout != reference_cupidld_help.stdout",
            "native_cupidld_help.stderr",
            "native_cupidld_success.returncode != 0",
            "native_cupidld_success.stdout",
            "native_cupidld_success.stderr",
            "native_cupidld_output.read_bytes() != "
            "stage_two_windows_runtime_contract_image.read_bytes()",
            "occupied_cupidld_candidate.read_bytes() != b'occupied'",
            "remaining_cupidld_candidates != [occupied_cupidld_candidate]",
            "native_cupidld_failure.returncode != 1",
            "native_cupidld_failure.stdout",
            "'cupidld: link failed (io)' not in native_cupidld_failure.stderr",
            "not blocked_cupidld_output.is_dir()",
            "remaining_blocked_candidates",
        ),
    }
    native_tool_loops = (
        [
            statement
            for statement in native_windows_blocks[1][1].body
            if isinstance(statement, ast.For)
        ]
        if len(native_windows_blocks) == 4
        else []
    )
    native_guards_match = (
        len(native_windows_blocks) == 4
        and len(native_tool_loops) == 1
        and behavior_guard_terms(
            native_windows_blocks[2][1].body,
            "Cupid-built Windows CupidDis behavior differs",
        )
        == frozenset(
            expression_shape(term)
            for term in expected_native_guard_terms["cupiddis"]
        )
        and behavior_guard_terms(
            native_windows_blocks[3][1].body,
            "Cupid-built Windows runtime contract behavior differs",
        )
        == frozenset(
            expression_shape(term)
            for term in expected_native_guard_terms["runtime_contract"]
        )
        and behavior_guard_terms(
            native_tool_loops[0].body,
            ("Cupid-built Windows ", " behavior differs"),
        )
        == frozenset(
            expression_shape(term)
            for term in expected_native_guard_terms["native_tools"]
        )
        and behavior_guard_terms(
            native_windows_blocks[1][1].body,
            "Cupid-built Windows CupidLD publication behavior differs",
        )
        == frozenset(
            expression_shape(term)
            for term in expected_native_guard_terms["cupidld"]
        )
    )
    cupiddis_raw_argument_shapes: list[str] = []
    runtime_contract_argument_shapes: list[str] = []
    if len(native_windows_blocks) == 4:
        for node in native_windows_blocks[2][1].body:
            if (
                isinstance(node, ast.AnnAssign)
                and isinstance(node.target, ast.Name)
                and node.target.id == "raw_arguments"
                and node.value is not None
            ):
                cupiddis_raw_argument_shapes.append(stable_shape(node.value))
        for node in native_windows_blocks[3][1].body:
            if (
                isinstance(node, ast.Assign)
                and len(node.targets) == 1
                and isinstance(node.targets[0], ast.Name)
                and node.targets[0].id == "contract_arguments"
            ):
                runtime_contract_argument_shapes.append(stable_shape(node.value))
    native_workloads_match = cupiddis_raw_argument_shapes == [
        expression_shape(
            "['--raw', '--mode', '32', '--base', '0', windows_cupiddis_input]"
        )
    ] and runtime_contract_argument_shapes == [
        expression_shape(
            "['plain', 'space arg', 'quote\"arg', 'trailing\\\\', "
            "str(contract_output), str(contract_missing)]"
        )
    ]

    windows_helper_functions = [
        node
        for node in bootstrap_tree.body
        if isinstance(node, (ast.FunctionDef, ast.AsyncFunctionDef))
        and node.name == "_build_windows_tool_image"
    ]
    windows_helper_source = (
        ast.get_source_segment(bootstrap_source, windows_helper_functions[0])
        or ""
        if len(windows_helper_functions) == 1
        else ""
    )
    helper_stage_pairs = (
        [
            statement.value
            for statement in windows_helper_functions[0].body
            if isinstance(statement, ast.Assign)
            and len(statement.targets) == 1
            and isinstance(statement.targets[0], ast.Name)
            and statement.targets[0].id == "link_result"
            and isinstance(statement.value, ast.Call)
            and isinstance(statement.value.func, ast.Name)
            and statement.value.func.id == "_run_stage_pair"
        ]
        if len(windows_helper_functions) == 1
        else []
    )
    helper_stage_tools = tuple(
        sorted(
            call.args[3].value
            for call in helper_stage_pairs
            if len(call.args) >= 4
            and isinstance(call.args[3], ast.Constant)
            and isinstance(call.args[3].value, str)
        )
    )
    helper_status_count = (
        sum(
            1
            for node in windows_helper_functions[0].body
            if isinstance(node, ast.Expr)
            and isinstance(node.value, ast.Call)
            and isinstance(node.value.func, ast.Name)
            and node.value.func.id == "_expect_status"
        )
        if len(windows_helper_functions) == 1
        else 0
    )
    helper_relocatable_count = (
        sum(
            1
            for loop in windows_helper_functions[0].body
            if isinstance(loop, ast.For)
            for node in loop.body
            if isinstance(node, ast.Expr)
            and isinstance(node.value, ast.Call)
            and isinstance(node.value.func, ast.Name)
            and node.value.func.id == "_validate_i386_relocatable"
        )
        if len(windows_helper_functions) == 1
        else 0
    )
    helper_pe_count = (
        sum(
            1
            for node in windows_helper_functions[0].body
            if isinstance(node, ast.Expr)
            and isinstance(node.value, ast.Call)
            and isinstance(node.value.func, ast.Name)
            and node.value.func.id == "_validate_static_i386_pe32"
        )
        if len(windows_helper_functions) == 1
        else 0
    )
    helper_source_values: list[object] = []
    helper_replacement_shapes: list[str] = []
    helper_loop_compile_shapes: list[tuple[str, ...]] = []
    if len(windows_helper_functions) == 1:
        for node in windows_helper_functions[0].body:
            if (
                isinstance(node, ast.Assign)
                and len(node.targets) == 1
                and isinstance(node.targets[0], ast.Name)
                and node.targets[0].id == "windows_sources"
            ):
                try:
                    helper_source_values.append(ast.literal_eval(node.value))
                except (TypeError, ValueError):
                    helper_source_values.append(None)
            if (
                isinstance(node, ast.Assign)
                and len(node.targets) == 1
                and isinstance(node.targets[0], ast.Name)
                and node.targets[0].id == "replacement_names"
            ):
                helper_replacement_shapes.append(stable_shape(node.value))
            if isinstance(node, ast.For):
                compile_calls = [
                    statement.value
                    for statement in node.body
                    if isinstance(statement, ast.Assign)
                    and len(statement.targets) == 1
                    and isinstance(statement.targets[0], ast.Name)
                    and statement.targets[0].id == "compile_result"
                    and isinstance(statement.value, ast.Call)
                    and isinstance(statement.value.func, ast.Name)
                    and statement.value.func.id == "_run_stage_pair"
                ]
                for call in compile_calls:
                    helper_loop_compile_shapes.append(
                        tuple(stable_shape(argument) for argument in call.args)
                    )
    native_plan_values: list[object] = []
    native_check_shapes: list[str] = []
    for node in behavior_function.body:
        if (
            isinstance(node, ast.Assign)
            and len(node.targets) == 1
            and isinstance(node.targets[0], ast.Name)
            and node.targets[0].id == "windows_native_tool_plans"
        ):
            try:
                native_plan_values.append(ast.literal_eval(node.value))
            except (TypeError, ValueError):
                native_plan_values.append(None)
    if len(native_windows_blocks) == 4:
        for node in native_windows_blocks[1][1].body:
            if (
                isinstance(node, ast.Assign)
                and len(node.targets) == 1
                and isinstance(node.targets[0], ast.Name)
                and node.targets[0].id == "native_checks"
            ):
                native_check_shapes.append(stable_shape(node.value))
    native_build_loops = [
        node
        for node in behavior_function.body
        if isinstance(node, ast.For)
        and ast.unparse(node.target) == "(tool_name, link_objects)"
        and stable_shape(node.iter)
        == expression_shape("windows_native_tool_plans.items()")
    ]
    helper_invocation_count = (
        sum(
            1
            for node in native_build_loops[0].body
            for call in ast.walk(node)
            if isinstance(call, ast.Call)
            and isinstance(call.func, ast.Name)
            and call.func.id == "_build_windows_tool_image"
        )
        if len(native_build_loops) == 1
        else 0
    )
    native_execution_loop_matches = (
        len(native_tool_loops) == 1
        and ast.unparse(native_tool_loops[0].target)
        == "(tool_name, (success_arguments, failure_arguments, "
        "native_output, failure_output, reference_output, "
        "failure_diagnostic))"
        and stable_shape(native_tool_loops[0].iter)
        == expression_shape("native_checks.items()")
    )
    expected_native_plans = {
        "cupidasm": (
            "publication_start",
            "cupidasm_main",
            "cupidasm",
            "ctool_host",
            "ctool",
            "elf32",
            "x86",
            "publication_runtime",
        ),
        "cupidc": (
            "cupidc_main",
            "cupidc_emit",
            "cupidc_ir",
            "cupidc_frontend",
            "cupidc_type",
            "cupidc_pp",
            "ctool_host",
            "ctool",
            "elf32",
            "x86",
        ),
        "cupidld": (
            "publication_start",
            "cupidld_main",
            "cupidld",
            "ctool_host",
            "ctool",
            "elf32",
            "publication_runtime",
        ),
        "cupidobj": (
            "cupidobj_main",
            "cupidobj",
            "iso_fixture_bundle",
            "ctool_host",
            "ctool",
            "elf32",
        ),
    }
    expected_native_checks_shape = expression_shape(
        "{'cupidasm': ("
        "['-f', 'bin', str(assembly_source), '-o', "
        "str(behavior_root / 'native-cupidasm.bin')], "
        "['-f', 'bin', str(windows_invalid_assembly), '-o', "
        "str(behavior_root / 'native-cupidasm-failure.bin')], "
        "behavior_root / 'native-cupidasm.bin', "
        "behavior_root / 'native-cupidasm-failure.bin', stage_two_binary, "
        "'unknown Cupid ASM instruction mnemonic'), "
        "'cupidc': (['-c', str(valid_source), '-o', "
        "str(behavior_root / 'native-cupidc.o')], "
        "['-c', str(invalid_source), '-o', "
        "str(behavior_root / 'native-cupidc-failure.o')], "
        "behavior_root / 'native-cupidc.o', "
        "behavior_root / 'native-cupidc-failure.o', stage_two_valid, "
        "'error CT'), "
        "'cupidobj': (['wrap', str(asset), '--stem', 'fixed_point_asset', "
        "'--section', '.rodata', '--readonly', '-o', "
        "str(behavior_root / 'native-cupidobj.o')], "
        "['wrap', str(missing_native_input), '--stem', "
        "'missing_native_input', '-o', "
        "str(behavior_root / 'native-cupidobj-failure.o')], "
        "behavior_root / 'native-cupidobj.o', "
        "behavior_root / 'native-cupidobj-failure.o', stage_two_wrapped, "
        "'not_found')}"
    )
    helper_compile_loops = (
        [
            node
            for node in windows_helper_functions[0].body
            if isinstance(node, ast.For)
        ]
        if len(windows_helper_functions) == 1
        else []
    )
    expected_helper_compile_loop = ast.parse(
        """for source_name in replacement_names:
    stage_two_object = behavior_root / f"stage-three-windows-{tool_name}-{source_name}.o"
    stage_three_object = behavior_root / f"stage-four-windows-{tool_name}-{source_name}.o"
    compile_result = _run_stage_pair(
        runner, stage_two, stage_three, "cupidc",
        ["--root", source_root, "-D", "_WIN32=1", "-c",
         f"/toolchain/{source_name}.cc", "-I", "/toolchain",
         "--include-angle", "/toolchain/hosted/i386-linux/include",
         "-o", _logical_path(source_root, stage_two_object)],
        ["--root", source_root, "-D", "_WIN32=1", "-c",
         f"/toolchain/{source_name}.cc", "-I", "/toolchain",
         "--include-angle", "/toolchain/hosted/i386-linux/include",
         "-o", _logical_path(source_root, stage_three_object)],
        360,
    )
    _expect_status(compile_result, 0, f"CupidC Windows {tool_name} {source_name}")
    if (compile_result.stdout or compile_result.stderr or
            stage_two_object.read_bytes() != stage_three_object.read_bytes()):
        raise BootstrapError(f"CupidC Windows {tool_name} {source_name} differs")
    _validate_i386_relocatable(stage_two_object)
    stage_two_replacements[source_name] = stage_two_object
    stage_three_replacements[source_name] = stage_three_object
    compile_artifacts[f"stage-three-{source_name}"] = stage_two_object
    compile_artifacts[f"stage-four-{source_name}"] = stage_three_object
"""
    ).body[0]
    helper_link_functions = (
        [
            node
            for node in windows_helper_functions[0].body
            if isinstance(node, ast.FunctionDef)
            and node.name == "link_arguments"
        ]
        if len(windows_helper_functions) == 1
        else []
    )
    expected_helper_link_function = ast.parse(
        """def link_arguments(image: Path, stage: Stage, start: Path,
                       runtime: Path, replacements: dict[str, Path],
                       selectors: Sequence[str]) -> list[str | Path]:
    arguments: list[str | Path] = [
        "-m", "i386pe", "--text-address", "0x00401000",
        "--entry", "_start",
    ]
    for selector in selectors:
        arguments.extend(("--import", selector))
    arguments.extend(("-o", image, start))
    for name in link_objects:
        arguments.append(replacements[name] if name in replacements
                         else stage.objects[name])
    arguments.append(runtime)
    return arguments
"""
    ).body[0]
    helper_link_result_shapes = (
        [
            stable_shape(node)
            for node in windows_helper_functions[0].body
            if isinstance(node, ast.Assign)
            and len(node.targets) == 1
            and isinstance(node.targets[0], ast.Name)
            and node.targets[0].id == "link_result"
        ]
        if len(windows_helper_functions) == 1
        else []
    )
    expected_helper_link_result = ast.parse(
        """link_result = _run_stage_pair(
    runner, stage_two, stage_three, "cupidld",
    link_arguments(stage_two_image, stage_two, stage_two_start,
                   stage_two_runtime, stage_two_replacements,
                   tuple(reversed(import_selectors))),
    link_arguments(stage_three_image, stage_three, stage_three_start,
                   stage_three_runtime, stage_three_replacements,
                   import_selectors),
    180,
)
"""
    ).body[0]
    helper_link_guard_shapes = (
        [
            stable_shape(node)
            for node in windows_helper_functions[0].body
            if isinstance(node, ast.If)
            and any(
                isinstance(child, ast.Name) and child.id == "link_result"
                for child in ast.walk(node.test)
            )
        ]
        if len(windows_helper_functions) == 1
        else []
    )
    expected_helper_link_guard = ast.parse(
        """if (link_result.stdout or link_result.stderr or
        stage_two_image.read_bytes() != stage_three_image.read_bytes()):
    raise BootstrapError(f"Cupid-built Windows {tool_name} differs")
"""
    ).body[0]
    expected_native_build_loop = ast.parse(
        """for tool_name, link_objects in windows_native_tool_plans.items():
    stage_two_native_tool, _stage_three_native_tool, artifacts = _build_windows_tool_image(
        runner, source_root, behavior_root, stage_two, stage_three, tool_name,
        link_objects, windows_native_tool_imports[tool_name],
        stage_two_windows_tool_start, stage_three_windows_tool_start,
        stage_two_windows_tool_runtime, stage_three_windows_tool_runtime,
        stage_two_windows_host_adapter, stage_three_windows_host_adapter,
        windows_native_stage_two_extras.get(tool_name, {}),
        windows_native_stage_three_extras.get(tool_name, {}),
    )
    windows_native_tool_images[tool_name] = stage_two_native_tool
    windows_native_tool_artifacts[tool_name] = artifacts
"""
    ).body[0]
    required_windows_helper_fragments = (
        '"cupidasm": ("cupidasm_main",)',
        '"cupidc": ("cupidc_main",)',
        '"cupidld": ("cupidld_main",)',
        '"cupidobj": ("cupidobj_main",)',
        '"_WIN32=1"',
        'f"/toolchain/{source_name}.cc"',
        '"i386pe",\n            "--text-address",\n            "0x00401000",',
        "stage_two_object.read_bytes() != stage_three_object.read_bytes()",
        "tuple(reversed(import_selectors))",
        "stage_two_image.read_bytes() != stage_three_image.read_bytes()",
        '(("KERNEL32.dll", tuple(item[2] for item in windows_imports)),)',
        "return stage_two_image, stage_three_image, _artifact_inventory(",
    )
    windows_helper_matches = (
        len(windows_helper_functions) == 1
        and fingerprint(windows_helper_functions[0])
        == "a82a769d5cb11f8fbeed7ec6a4915cd0983bb34f636c6ec74516768d6c726aa2"
        and helper_stage_tools == ("cupidld",)
        and helper_status_count == 1
        and helper_relocatable_count == 1
        and helper_pe_count == 1
        and helper_source_values
        == [
            {
                "cupidasm": ("cupidasm_main",),
                "cupidc": ("cupidc_main",),
                "cupidld": ("cupidld_main",),
                "cupidobj": ("cupidobj_main",),
            }
        ]
        and helper_replacement_shapes
        == [expression_shape("windows_sources.get(tool_name, ())")]
        and helper_loop_compile_shapes
        == [
            (
                expression_shape("runner"),
                expression_shape("stage_two"),
                expression_shape("stage_three"),
                expression_shape("'cupidc'"),
                expression_shape(
                    "['--root', source_root, '-D', '_WIN32=1', '-c', "
                    "f'/toolchain/{source_name}.cc', '-I', '/toolchain', "
                    "'--include-angle', "
                    "'/toolchain/hosted/i386-linux/include', '-o', "
                    "_logical_path(source_root, stage_two_object)]"
                ),
                expression_shape(
                    "['--root', source_root, '-D', '_WIN32=1', '-c', "
                    "f'/toolchain/{source_name}.cc', '-I', '/toolchain', "
                    "'--include-angle', "
                    "'/toolchain/hosted/i386-linux/include', '-o', "
                    "_logical_path(source_root, stage_three_object)]"
                ),
                expression_shape("360"),
            )
        ]
        and len(helper_compile_loops) == 1
        and stable_shape(helper_compile_loops[0])
        == stable_shape(expected_helper_compile_loop)
        and len(helper_link_functions) == 1
        and stable_shape(helper_link_functions[0])
        == stable_shape(expected_helper_link_function)
        and helper_link_result_shapes
        == [stable_shape(expected_helper_link_result)]
        and helper_link_guard_shapes
        == [stable_shape(expected_helper_link_guard)]
        and native_plan_values == [expected_native_plans]
        and native_check_shapes == [expected_native_checks_shape]
        and helper_invocation_count == 1
        and len(native_build_loops) == 1
        and stable_shape(native_build_loops[0])
        == stable_shape(expected_native_build_loop)
        and native_execution_loop_matches
        and all(
            windows_helper_source.count(fragment)
            == (
                2
                if fragment in {'"_WIN32=1"', 'f"/toolchain/{source_name}.cc"'}
                else 1
            )
            for fragment in required_windows_helper_fragments
        )
    )
    if (
        not windows_helper_matches
        or not windows_publication_stage_shapes_match
        or not windows_publication_assignments_match
        or not native_guards_match
        or not native_workloads_match
        or not native_windows_control_flow_matches
    ):
        raise AuditError(
            "Cupid Toolchain fixed-point PE32 behavior differs: "
            f"helper={windows_helper_matches}, guards={native_guards_match}, "
            f"workloads={native_workloads_match}, control_flow={native_windows_control_flow_matches}, "
            f"stage_shapes={windows_publication_stage_shapes_match}, "
            f"assignments={windows_publication_assignments_match}"
        )
    return windows_helper_source


def _missing_behavior_fragments(behavior_source: str) -> list[str]:
    required_windows_behavior_fragments = (
        "toolchain/hosted/i386-windows/start.asm",
        "toolchain/tests/hosted_i386_windows_contract.cc",
        "windows_assembly_result = _run_stage_pair(",
        "windows_compile_result = _run_stage_pair(",
        '"--freestanding",',
        "windows_link_result = _run_stage_pair(",
        '("__imp_ExitProcess", "KERNEL32.dll", "ExitProcess")',
        '("__imp_GetStdHandle", "KERNEL32.dll", "GetStdHandle")',
        '("__imp_WriteFile", "KERNEL32.dll", "WriteFile")',
        "windows_import_selectors = tuple(",
        'f"{slot}={library}:{procedure}"',
        "stage_two_windows_start.read_bytes()\n"
        "        != stage_three_windows_start.read_bytes()",
        "stage_two_windows_contract.read_bytes()\n"
        "        != stage_three_windows_contract.read_bytes()",
        "stage_two_windows_image.read_bytes()\n"
        "        != stage_three_windows_image.read_bytes()",
        "[str(stage_two_windows_image)]",
        "capture_output=True",
        "timeout=10",
        "native_result.returncode != 37",
        'native_result.stdout != b"Cupid-built Windows runtime: ok\\n"',
        "or native_result.stderr",
        'windows_loader: dict[str, object] = {"status": "not-run"}',
        '"return_code": native_result.returncode',
        "windows_tool_compile_result = _run_stage_pair(",
        "windows_tool_assembly_result = _run_stage_pair(",
        "windows_host_adapter_result = _run_stage_pair(",
        "windows_publication_compile_result = _run_stage_pair(",
        "windows_publication_assembly_result = _run_stage_pair(",
        "toolchain/hosted/i386-windows/publication_start.asm",
        '"__imp_DeleteFileA", "KERNEL32.dll", "DeleteFileA"',
        '"__imp_FlushFileBuffers",',
        '"__imp_GetFullPathNameA",',
        '"__imp_MoveFileExA", "KERNEL32.dll", "MoveFileExA"',
        '"_WIN32=1",',
        '"/toolchain/ctool_host.cc",',
        "windows_cupiddis_link_result = _run_stage_pair(",
        "stage_two_windows_cupiddis.read_bytes()\n"
        "        != stage_three_windows_cupiddis.read_bytes()",
        '[str(stage_two_windows_cupiddis), "--help"]',
        '"Cupid-built Windows CupidDis behavior differs"',
        '"cupiddis": {',
        '"stage-four-main": (\n'
        "                            stage_three_windows_cupiddis_main\n"
        "                        )",
        '"stage-three-main": stage_two_windows_cupiddis_main',
        "toolchain/tests/hosted_i386_windows_runtime_contract.cc",
        "windows_runtime_contract_compile_result = _run_stage_pair(",
        "stage_two_windows_runtime_contract.read_bytes()\n"
        "        != stage_three_windows_runtime_contract.read_bytes()",
        "windows_runtime_contract_link_result = _run_stage_pair(",
        "stage_two_windows_runtime_contract_image.read_bytes()\n"
        "        != stage_three_windows_runtime_contract_image.read_bytes()",
        "str(stage_two_windows_runtime_contract_image)",
        '"Cupid-built Windows runtime contract behavior differs"',
        '"runtime_contract": {',
        "_build_windows_tool_image(",
        '"Cupid-built Windows {tool_name} behavior differs"',
        '"Cupid-built Windows CupidLD publication behavior differs"',
        '"native_tools": {',
        'evidence_out["windows_runtime"] = {',
        '"artifacts": _artifact_inventory(',
        '"library": library',
        '"procedure": procedure',
        '"slot": slot',
        '"loader": windows_loader',
        "invalid_import_assembly_result = _run_stage_pair(",
        "call __imp_ExitProcess\\n",
        "stage_two_invalid_import_object.read_bytes()\n"
        "        != stage_three_invalid_import_object.read_bytes()",
        "invalid_import_object.write_bytes(\n"
        "        stage_two_invalid_import_object.read_bytes()\n"
        "    )",
        "invalid_import_result = _run_stage_pair(",
        "stage_two_invalid_import_image.write_bytes(sentinel)",
        "stage_three_invalid_import_image.write_bytes(sentinel)",
        "IAT symbols require an absolute zero-addend relocation",
        "stage_two_invalid_import_image.read_bytes() != sentinel",
        "stage_three_invalid_import_image.read_bytes() != sentinel",
    )
    repeated_windows_behavior_fragments = {
        '("__imp_ExitProcess", "KERNEL32.dll", "ExitProcess")': 2,
        '("__imp_GetStdHandle", "KERNEL32.dll", "GetStdHandle")': 2,
        '("__imp_WriteFile", "KERNEL32.dll", "WriteFile")': 2,
        'f"{slot}={library}:{procedure}"': 2,
        "capture_output=True": 14,
        '"artifacts": _artifact_inventory(': 3,
        '"library": library': 3,
        '"procedure": procedure': 3,
        '"slot": slot': 3,
        "str(stage_two_windows_runtime_contract_image)": 2,
        '"_WIN32=1",': 6,
        '"/toolchain/ctool_host.cc",': 2,
    }
    return [
        (
            f"{fragment} (expected "
            f"{repeated_windows_behavior_fragments.get(fragment, 1)}, "
            f"found {behavior_source.count(fragment)})"
        )
        for fragment in required_windows_behavior_fragments
        if behavior_source.count(fragment)
        != repeated_windows_behavior_fragments.get(fragment, 1)
    ]


def validate(
    bootstrap_tree: ast.Module, bootstrap_source: str,
    behavior_function: Function, behavior_source: str,
) -> None:
    """Check the stage pair, its validator calls and its failed link outputs."""
    def named_stage_pair(name: str) -> tuple[int, ast.Call] | None:
        matches = [
            (index, statement.value)
            for index, statement in enumerate(behavior_function.body)
            if isinstance(statement, ast.Assign)
            and len(statement.targets) == 1
            and isinstance(statement.targets[0], ast.Name)
            and statement.targets[0].id == name
            and isinstance(statement.value, ast.Call)
            and isinstance(statement.value.func, ast.Name)
            and statement.value.func.id == "_run_stage_pair"
        ]
        return matches[0] if len(matches) == 1 else None

    def named_status(name: str, expected: int, label: str) -> int | None:
        matches = [
            index
            for index, statement in enumerate(behavior_function.body)
            if isinstance(statement, ast.Expr)
            and isinstance(statement.value, ast.Call)
            and isinstance(statement.value.func, ast.Name)
            and statement.value.func.id == "_expect_status"
            and len(statement.value.args) == 3
            and not statement.value.keywords
            and isinstance(statement.value.args[0], ast.Name)
            and statement.value.args[0].id == name
            and isinstance(statement.value.args[1], ast.Constant)
            and statement.value.args[1].value == expected
            and isinstance(statement.value.args[2], ast.Constant)
            and statement.value.args[2].value == label
        ]
        return matches[0] if len(matches) == 1 else None

    def command_shape(command: ast.expr) -> tuple[object, ...] | None:
        if not isinstance(command, (ast.List, ast.Tuple)):
            return None
        tokens: list[object] = []
        for token in command.elts:
            if isinstance(token, ast.Constant) and isinstance(
                token.value, str
            ):
                tokens.append(("literal", token.value))
            elif isinstance(token, ast.Name):
                tokens.append(("name", token.id))
            else:
                return None
        return tuple(tokens)

    def stage_pair_commands(
        call: ast.Call,
    ) -> tuple[tuple[object, ...], tuple[object, ...]] | None:
        if (
            len(call.args) != 6
            or call.keywords
            or not isinstance(call.args[0], ast.Name)
            or call.args[0].id != "runner"
            or not isinstance(call.args[1], ast.Name)
            or call.args[1].id != "stage_two"
            or not isinstance(call.args[2], ast.Name)
            or call.args[2].id != "stage_three"
            or not isinstance(call.args[3], ast.Constant)
            or call.args[3].value != "cupidld"
        ):
            return None
        stage_two_command = command_shape(call.args[4])
        stage_three_command = command_shape(call.args[5])
        if stage_two_command is None or stage_three_command is None:
            return None
        return stage_two_command, stage_three_command

    def expected_pe32_command(
        text_address: str, output: str, link_object: str
    ) -> tuple[object, ...]:
        return (
            ("literal", "-m"),
            ("literal", "i386pe"),
            ("literal", "--text-address"),
            ("literal", text_address),
            ("literal", "--entry"),
            ("literal", "_start"),
            ("literal", "-o"),
            ("name", output),
            ("name", link_object),
        )

    def read_bytes_receiver(node: ast.expr) -> str | None:
        if (
            isinstance(node, ast.Call)
            and not node.args
            and not node.keywords
            and isinstance(node.func, ast.Attribute)
            and node.func.attr == "read_bytes"
            and isinstance(node.func.value, ast.Name)
        ):
            return node.func.value.id
        return None

    def result_attributes(test: ast.expr, result_name: str) -> set[str]:
        return {
            node.attr
            for node in ast.walk(test)
            if isinstance(node, ast.Attribute)
            and isinstance(node.value, ast.Name)
            and node.value.id == result_name
        }

    pe32_positive = named_stage_pair("pe32_result")
    pe32_positive_status = named_status(
        "pe32_result", 0, "CupidLD PE32 fixed image"
    )
    pe32_failure = named_stage_pair("invalid_pe32_result")
    pe32_failure_status = named_status(
        "invalid_pe32_result", 1, "CupidLD invalid PE32 text address"
    )
    windows_assembly = named_stage_pair("windows_assembly_result")
    windows_assembly_status = named_status(
        "windows_assembly_result", 0, "CupidASM Windows startup"
    )
    windows_compile = named_stage_pair("windows_compile_result")
    windows_compile_status = named_status(
        "windows_compile_result", 0, "CupidC Windows runtime contract"
    )
    windows_link = named_stage_pair("windows_link_result")
    windows_link_status = named_status(
        "windows_link_result", 0, "CupidLD imported Windows image"
    )
    windows_tool_compile = named_stage_pair("windows_tool_compile_result")
    windows_tool_compile_status = named_status(
        "windows_tool_compile_result", 0, "CupidC Windows tool runtime"
    )
    windows_tool_assembly = named_stage_pair("windows_tool_assembly_result")
    windows_tool_assembly_status = named_status(
        "windows_tool_assembly_result", 0, "CupidASM Windows tool startup"
    )
    windows_host_adapter = named_stage_pair("windows_host_adapter_result")
    windows_host_adapter_status = named_status(
        "windows_host_adapter_result", 0, "CupidC Windows host adapter"
    )
    windows_publication_compile = named_stage_pair(
        "windows_publication_compile_result"
    )
    windows_publication_compile_status = named_status(
        "windows_publication_compile_result",
        0,
        "CupidC Windows publication runtime",
    )
    windows_publication_assembly = named_stage_pair(
        "windows_publication_assembly_result"
    )
    windows_publication_assembly_status = named_status(
        "windows_publication_assembly_result",
        0,
        "CupidASM Windows publication startup",
    )
    windows_cupiddis_link = named_stage_pair("windows_cupiddis_link_result")
    windows_cupiddis_link_status = named_status(
        "windows_cupiddis_link_result", 0, "CupidLD Windows CupidDis"
    )
    windows_runtime_contract_compile = named_stage_pair(
        "windows_runtime_contract_compile_result"
    )
    windows_runtime_contract_compile_status = named_status(
        "windows_runtime_contract_compile_result",
        0,
        "CupidC Windows runtime contract",
    )
    windows_runtime_contract_link = named_stage_pair(
        "windows_runtime_contract_link_result"
    )
    windows_runtime_contract_link_status = named_status(
        "windows_runtime_contract_link_result",
        0,
        "CupidLD Windows runtime contract",
    )
    invalid_import_assembly = named_stage_pair(
        "invalid_import_assembly_result"
    )
    invalid_import_assembly_status = named_status(
        "invalid_import_assembly_result",
        0,
        "CupidASM invalid import fixture",
    )
    invalid_import = named_stage_pair("invalid_import_result")
    invalid_import_status = named_status(
        "invalid_import_result", 1, "CupidLD direct IAT call"
    )
    windows_stage_pairs = (
        (windows_assembly, windows_assembly_status, "cupidasm"),
        (windows_compile, windows_compile_status, "cupidc"),
        (windows_link, windows_link_status, "cupidld"),
        (
            windows_tool_compile,
            windows_tool_compile_status,
            "cupidc",
        ),
        (
            windows_tool_assembly,
            windows_tool_assembly_status,
            "cupidasm",
        ),
        (
            windows_host_adapter,
            windows_host_adapter_status,
            "cupidc",
        ),
        (
            windows_publication_compile,
            windows_publication_compile_status,
            "cupidc",
        ),
        (
            windows_publication_assembly,
            windows_publication_assembly_status,
            "cupidasm",
        ),
        (
            windows_cupiddis_link,
            windows_cupiddis_link_status,
            "cupidld",
        ),
        (
            windows_runtime_contract_compile,
            windows_runtime_contract_compile_status,
            "cupidc",
        ),
        (
            windows_runtime_contract_link,
            windows_runtime_contract_link_status,
            "cupidld",
        ),
        (
            invalid_import_assembly,
            invalid_import_assembly_status,
            "cupidasm",
        ),
        (invalid_import, invalid_import_status, "cupidld"),
    )
    windows_stage_order = [
        pair[0]
        for pair, status, _tool in windows_stage_pairs
        if pair is not None and status is not None and pair[0] < status
    ]
    windows_stage_tools_match = all(
        pair is not None
        and len(pair[1].args) in (6, 7)
        and isinstance(pair[1].args[3], ast.Constant)
        and pair[1].args[3].value == tool
        for pair, _status, tool in windows_stage_pairs
    )
    if (
        pe32_positive is None
        or pe32_positive_status is None
        or pe32_failure is None
        or pe32_failure_status is None
        or pe32_positive[0] >= pe32_positive_status
        or pe32_failure[0] >= pe32_failure_status
        or len(windows_stage_order) != len(windows_stage_pairs)
        or windows_stage_order != sorted(windows_stage_order)
        or not windows_stage_tools_match
    ):
        raise AuditError(
            "Cupid Toolchain fixed-point PE32 behavior differs: "
            "the paired image, Windows runtime, or failure proof is absent"
        )

    def final_command_name(command: ast.expr) -> str | None:
        if (
            isinstance(command, (ast.List, ast.Tuple))
            and command.elts
            and isinstance(command.elts[-1], ast.Name)
        ):
            return command.elts[-1].id
        return None

    invalid_import_assembly_object_names = tuple(
        final_command_name(call.args[argument_index])
        for call in (invalid_import_assembly[1],)
        for argument_index in (4, 5)
        if len(call.args) == 6
    )
    invalid_import_link_object_names = tuple(
        final_command_name(invalid_import[1].args[argument_index])
        for argument_index in (4, 5)
        if len(invalid_import[1].args) == 6
    )
    if invalid_import_assembly_object_names != (
        "stage_two_invalid_import_object",
        "stage_three_invalid_import_object",
    ) or invalid_import_link_object_names != (
        "invalid_import_object",
        "invalid_import_object",
    ):
        raise AuditError(
            "Cupid Toolchain fixed-point PE32 behavior differs: "
            "the direct-IAT object pair or stable diagnostic path differs"
        )
    positive_commands = stage_pair_commands(pe32_positive[1])
    failure_commands = stage_pair_commands(pe32_failure[1])
    expected_positive_commands = (
        expected_pe32_command(
            "0x00401000", "stage_two_pe32", "stage_two_link_object"
        ),
        expected_pe32_command(
            "0x00401000", "stage_three_pe32", "stage_three_link_object"
        ),
    )
    expected_failure_commands = (
        expected_pe32_command(
            "0x00402000",
            "stage_two_pe32_failure",
            "stage_two_link_object",
        ),
        expected_pe32_command(
            "0x00402000",
            "stage_three_pe32_failure",
            "stage_three_link_object",
        ),
    )
    if (
        positive_commands != expected_positive_commands
        or failure_commands != expected_failure_commands
    ):
        raise AuditError(
            "Cupid Toolchain fixed-point PE32 behavior differs: "
            "the staged commands do not retain the fixed PE32 profile"
        )
    positive_checks = [
        (index, statement)
        for index, statement in enumerate(behavior_function.body)
        if index > pe32_positive_status
        if isinstance(statement, ast.If)
        and any(
            isinstance(node, ast.Name) and node.id == "pe32_result"
            for node in ast.walk(statement.test)
        )
    ]
    positive_byte_comparisons = (
        [
            (
                read_bytes_receiver(node.left),
                read_bytes_receiver(node.comparators[0]),
            )
            for node in ast.walk(positive_checks[0][1].test)
            if isinstance(node, ast.Compare)
            and len(node.ops) == 1
            and isinstance(node.ops[0], ast.NotEq)
            and len(node.comparators) == 1
            and read_bytes_receiver(node.left) is not None
            and read_bytes_receiver(node.comparators[0]) is not None
        ]
        if len(positive_checks) == 1
        else []
    )
    positive_result_attributes = (
        result_attributes(positive_checks[0][1].test, "pe32_result")
        if len(positive_checks) == 1
        else set()
    )
    validators = [
        (index, statement.value)
        for index, statement in enumerate(behavior_function.body)
        if isinstance(statement, ast.Expr)
        and isinstance(statement.value, ast.Call)
        and isinstance(statement.value.func, ast.Name)
        and statement.value.func.id == "_validate_static_i386_pe32"
    ]
    _validate_image_reader(bootstrap_tree, bootstrap_source)
    windows_helper_source = _validate_native_runs(
        bootstrap_tree, bootstrap_source, behavior_function,
        windows_publication_compile, windows_publication_assembly,
    )
    missing_windows_behavior_fragments = _missing_behavior_fragments(behavior_source)
    validators_by_image = {
        validator.args[0].id: (index, validator)
        for index, validator in validators
        if validator.args and isinstance(validator.args[0], ast.Name)
    }
    fixed_validator = validators_by_image.get("stage_two_pe32")
    import_validator = validators_by_image.get("stage_two_windows_image")
    cupiddis_validator = validators_by_image.get("stage_two_windows_cupiddis")
    runtime_contract_validator = validators_by_image.get(
        "stage_two_windows_runtime_contract_image"
    )
    if import_validator is not None and len(import_validator[1].args) != 3:
        raise AuditError(
            "Cupid Toolchain fixed-point PE32 behavior differs: "
            "the imported image check needs the image, entry address and import list"
        )
    try:
        import_expectation = (
            ast.literal_eval(import_validator[1].args[2])
            if import_validator is not None
            else None
        )
    except (TypeError, ValueError):
        import_expectation = None
    native_windows_indices = [
        index
        for index, statement in enumerate(behavior_function.body)
        if isinstance(statement, ast.If)
        and stable_shape(statement.test) == expression_shape("os.name == 'nt'")
    ]

    def direct_behavior_assignment(name: str) -> ast.AST | None:
        matches = [
            statement.value
            for statement in behavior_function.body
            if isinstance(statement, ast.Assign)
            and len(statement.targets) == 1
            and isinstance(statement.targets[0], ast.Name)
            and statement.targets[0].id == name
        ]
        return matches[0] if len(matches) == 1 else None

    windows_cupiddis_compile = direct_behavior_assignment(
        "windows_cupiddis_main_compile_result"
    )
    windows_cupiddis_stage_three_replacements = direct_behavior_assignment(
        "stage_two_windows_cupiddis_replacements"
    )
    windows_cupiddis_stage_four_replacements = direct_behavior_assignment(
        "stage_three_windows_cupiddis_replacements"
    )
    windows_cupiddis_profile_matches = (
        windows_cupiddis_compile is not None
        and stable_shape(windows_cupiddis_compile)
        == expression_shape(
            "_run_stage_pair(runner, stage_two, stage_three, 'cupidc', "
            "['--root', source_root, '-D', '_WIN32=1', '-c', "
            "'/toolchain/cupiddis_main.cc', '-I', '/toolchain', "
            "'--include-angle', '/toolchain/hosted/i386-linux/include', "
            "'-o', _logical_path(source_root, "
            "stage_two_windows_cupiddis_main)], ['--root', source_root, "
            "'-D', '_WIN32=1', '-c', '/toolchain/cupiddis_main.cc', "
            "'-I', '/toolchain', '--include-angle', "
            "'/toolchain/hosted/i386-linux/include', '-o', "
            "_logical_path(source_root, "
            "stage_three_windows_cupiddis_main)], 360)"
        )
        and windows_cupiddis_stage_three_replacements is not None
        and stable_shape(windows_cupiddis_stage_three_replacements)
        == expression_shape(
            "{'cupiddis_main': stage_two_windows_cupiddis_main, "
            "'ctool_host': stage_two_windows_host_adapter}"
        )
        and windows_cupiddis_stage_four_replacements is not None
        and stable_shape(windows_cupiddis_stage_four_replacements)
        == expression_shape(
            "{'cupiddis_main': stage_three_windows_cupiddis_main, "
            "'ctool_host': stage_three_windows_host_adapter}"
        )
    )
    behavior_generation_labels_match = (
        "stage-two-" not in behavior_source
        and "stage-three-" in behavior_source
        and "stage-four-" in behavior_source
        and "stage-two-" not in windows_helper_source
        and "stage-three-" in windows_helper_source
        and "stage-four-" in windows_helper_source
    )
    if (
        positive_byte_comparisons != [("stage_two_pe32", "stage_three_pe32")]
        or positive_result_attributes != {"stdout", "stderr"}
        or len(validators) != 4
        or len(positive_checks) != 1
        or fixed_validator is None
        or import_validator is None
        or cupiddis_validator is None
        or runtime_contract_validator is None
        or not (
            pe32_positive_status
            < positive_checks[0][0]
            < fixed_validator[0]
            < import_validator[0]
            < cupiddis_validator[0]
            < runtime_contract_validator[0]
            < pe32_failure[0]
        )
        or len(fixed_validator[1].args) != 2
        or fixed_validator[1].keywords
        or not isinstance(fixed_validator[1].args[1], ast.Constant)
        or fixed_validator[1].args[1].value != 0x00401000
        or import_validator[1].keywords
        or not isinstance(import_validator[1].args[1], ast.Constant)
        or import_validator[1].args[1].value != 0x00401000
        or cupiddis_validator[1].keywords
        or len(cupiddis_validator[1].args) != 3
        or not isinstance(cupiddis_validator[1].args[1], ast.Constant)
        or cupiddis_validator[1].args[1].value != 0x00401000
        or runtime_contract_validator[1].keywords
        or len(runtime_contract_validator[1].args) != 3
        or not isinstance(runtime_contract_validator[1].args[1], ast.Constant)
        or runtime_contract_validator[1].args[1].value != 0x00401000
        or import_expectation
        != (
            (
                "KERNEL32.dll",
                ("ExitProcess", "GetStdHandle", "WriteFile"),
            ),
        )
        or not windows_cupiddis_profile_matches
        or not behavior_generation_labels_match
        or missing_windows_behavior_fragments
        or len(native_windows_indices) != 4
        or not (
            import_validator[0]
            < native_windows_indices[0]
            < cupiddis_validator[0]
            < runtime_contract_validator[0]
            < native_windows_indices[1]
            < native_windows_indices[2]
            < native_windows_indices[3]
            < invalid_import[0]
        )
    ):
        raise AuditError(
            "Cupid Toolchain fixed-point PE32 behavior differs: "
            "the staged image checks differ, "
            f"validators={len(validators)}, "
            f"native_windows={native_windows_indices!r}, "
            f"cupiddis_profile={windows_cupiddis_profile_matches}, "
            f"labels={behavior_generation_labels_match}, "
            f"missing={missing_windows_behavior_fragments!r}"
        )
    sentinel_writes = [
        statement.value.func.value.id
        for index, statement in enumerate(behavior_function.body)
        if index < pe32_failure[0]
        and isinstance(statement, ast.Expr)
        and isinstance(statement.value, ast.Call)
        and not statement.value.keywords
        and len(statement.value.args) == 1
        and isinstance(statement.value.args[0], ast.Name)
        and statement.value.args[0].id == "sentinel"
        and isinstance(statement.value.func, ast.Attribute)
        and statement.value.func.attr == "write_bytes"
        and isinstance(statement.value.func.value, ast.Name)
        and statement.value.func.value.id
        in {"stage_two_pe32_failure", "stage_three_pe32_failure"}
    ]
    failure_checks = [
        statement
        for index, statement in enumerate(behavior_function.body)
        if index > pe32_failure_status
        if isinstance(statement, ast.If)
        and any(
            isinstance(node, ast.Name) and node.id == "invalid_pe32_result"
            for node in ast.walk(statement.test)
        )
    ]
    failure_sentinel_checks = (
        {
            read_bytes_receiver(node.left)
            for node in ast.walk(failure_checks[0].test)
            if isinstance(node, ast.Compare)
            and len(node.ops) == 1
            and isinstance(node.ops[0], ast.NotEq)
            and len(node.comparators) == 1
            and isinstance(node.comparators[0], ast.Name)
            and node.comparators[0].id == "sentinel"
            and read_bytes_receiver(node.left) is not None
        }
        if len(failure_checks) == 1
        else set()
    )
    failure_result_attributes = (
        result_attributes(failure_checks[0].test, "invalid_pe32_result")
        if len(failure_checks) == 1
        else set()
    )
    failure_diagnostic_checks = (
        [
            node
            for node in ast.walk(failure_checks[0].test)
            if isinstance(node, ast.Compare)
            and len(node.ops) == 1
            and isinstance(node.ops[0], ast.NotIn)
            and len(node.comparators) == 1
            and isinstance(node.left, ast.Constant)
            and node.left.value
            == "CupidLD PE32 requires text address 0x00401000"
            and isinstance(node.comparators[0], ast.Attribute)
            and node.comparators[0].attr == "stderr"
            and isinstance(node.comparators[0].value, ast.Name)
            and node.comparators[0].value.id == "invalid_pe32_result"
        ]
        if len(failure_checks) == 1
        else []
    )
    if (
        sentinel_writes
        != ["stage_two_pe32_failure", "stage_three_pe32_failure"]
        or failure_sentinel_checks
        != {"stage_two_pe32_failure", "stage_three_pe32_failure"}
        or failure_result_attributes != {"stdout", "stderr"}
        or len(failure_diagnostic_checks) != 1
        or bootstrap_source.count('"cupidld help omits i386pe"') != 1
    ):
        raise AuditError(
            "Cupid Toolchain fixed-point PE32 behavior differs: "
            "the semantic failure does not diagnose and preserve both outputs"
        )

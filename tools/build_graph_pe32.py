## @file build_graph_pe32.py
#  @brief Check CupidLD and the Windows runtime used by the fixed-point build.
"""Validate PE32 inputs in the staged toolchain tree before comparing stages."""

from __future__ import annotations

import hashlib
from pathlib import Path
import re

if __package__:
    from tools import build_graph_features as source_features
else:
    import build_graph_features as source_features

AuditError = source_features.AuditError


def active_c_source(source: str) -> str:
    source = source_features.mask_c_comments_preserve_literals(source)
    lines = source.splitlines(keepends=True)
    disabled_depth = 0
    active: list[str] = []
    for line in lines:
        directive = re.match(
            r"^\s*#\s*(if|ifdef|ifndef|endif)\b(.*)$", line
        )
        starts_disabled = (
            disabled_depth == 0
            and directive is not None
            and directive.group(1) == "if"
            and re.fullmatch(
                r"\s*(?:0|\(\s*0\s*\))\s*",
                directive.group(2),
            )
            is not None
        )
        if disabled_depth != 0 or starts_disabled:
            active.append(
                "".join("\n" if char == "\n" else " " for char in line)
            )
        else:
            active.append(line)
        if starts_disabled:
            disabled_depth = 1
        elif disabled_depth != 0 and directive is not None:
            if directive.group(1) in {"if", "ifdef", "ifndef"}:
                disabled_depth += 1
            elif directive.group(1) == "endif":
                disabled_depth -= 1
    if disabled_depth != 0:
        raise AuditError(
            "Cupid Toolchain fixed-point PE32 source contract differs: "
            "a disabled preprocessor block is not closed"
        )
    return "".join(active)


def sequence_positions(
    tokens: tuple[str, ...], expected: tuple[str, ...]
) -> list[int]:
    width = len(expected)
    return [
        index
        for index in range(len(tokens) - width + 1)
        if tokens[index : index + width] == expected
    ]


def c_tokens(source: str, path: Path) -> tuple[str, ...]:
    return source_features.normalize_c_preprocessing_tokens(source, str(path), 1)


def brace_depth(tokens: tuple[str, ...], end: int) -> int:
    depth = 0
    for token in tokens[:end]:
        if token == "{":
            depth += 1
        elif token == "}":
            depth -= 1
    return depth


def token_digest(tokens: tuple[str, ...] | None) -> str | None:
    if tokens is None:
        return None
    return hashlib.sha256("\0".join(tokens).encode("utf-8")).hexdigest()


class _CSource:
    """Keep the source and its brace positions together for all function checks."""

    def __init__(self, path: Path):
        self.path = path
        self.active = active_c_source(path.read_text(encoding="utf-8"))
        self.structure = source_features.mask_c_noncode(self.active)

    def function_tokens(self, signature: str) -> tuple[str, ...] | None:
        structure = self.structure
        matches = list(re.finditer(signature, structure, flags=re.MULTILINE))
        if len(matches) != 1:
            return None
        opening = structure.find("{", matches[0].start(), matches[0].end())
        if opening < 0:
            return None
        depth = 0
        closing = -1
        for index in range(opening, len(structure)):
            if structure[index] == "{":
                depth += 1
            elif structure[index] == "}":
                depth -= 1
                if depth == 0:
                    closing = index
                    break
        if closing < 0:
            return None
        return c_tokens(self.active[opening + 1 : closing], self.path)


def _has_live_sequences(
    function_tokens: tuple[str, ...] | None, path: Path, snippets: tuple[str, ...]
) -> bool:
    if function_tokens is None:
        return False
    positions: list[int] = []
    for snippet in snippets:
        expected = c_tokens(snippet, path)
        matches = sequence_positions(function_tokens, expected)
        if (
            len(matches) != 1
            or brace_depth(function_tokens, matches[0]) != 0
        ):
            return False
        positions.append(matches[0])
    return positions == sorted(positions)


def _validate_runtime(root: Path) -> None:
    windows_runtime_contract_path = (
        root / "toolchain/tests/hosted_i386_windows_runtime_contract.cc"
    )
    windows_publication_header_path = (
        root / "toolchain/hosted/i386-linux/include/windows.h"
    )
    windows_publication_runtime_path = (
        root / "toolchain/hosted/i386-windows/publication_runtime.cc"
    )
    windows_publication_start_path = (
        root / "toolchain/hosted/i386-windows/publication_start.asm"
    )
    runtime = _CSource(windows_runtime_contract_path)
    windows_publication_header_source = (
        windows_publication_header_path.read_text(encoding="utf-8")
    )
    windows_publication_runtime_source = (
        windows_publication_runtime_path.read_text(encoding="utf-8")
    )
    windows_publication_start_source = (
        windows_publication_start_path.read_text(encoding="utf-8")
    )
    required_windows_runtime_contract_fragments = (
        "static int allocator_contract(void)",
        "allocation = (unsigned char *)calloc(16u, 1u);",
        "replacement = (unsigned char *)realloc(allocation, 64u);",
        "overflow = calloc(CUPID_RUNTIME_UINT_MAX, 2u);",
        "overflow != (void *)0 || errno != ENOMEM",
        "static int file_contract(const char *output_path,",
        "GENERIC_READ | GENERIC_WRITE | DELETE",
        "FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE",
        'stream = fopen(output_path, "ab");',
        "fseek(stream, 0L, 0) != 0 ||",
        "memcmp(contents, expected, 8u) != 0",
        'fopen_s((FILE **)0, output_path, "rb") != EINVAL',
        'fopen_s(&stream, missing_path, "rb") != ENOENT',
        "static int directory_contract(void)",
        "getcwd(directory, sizeof(directory)) != directory",
        "_getcwd(small, 1) != (char *)0 || errno != ERANGE",
        "getcwd((char *)0, sizeof(directory)) != (char *)0 ||",
        "result = allocator_contract();\n"
        "  if (result == 0) {\n"
        "    result = file_contract(argv[5], argv[6]);\n"
        "  }\n"
        "  if (result == 0) {\n"
        "    result = directory_contract();\n"
        "  }",
    )

    runtime_tokens = c_tokens(runtime.active, runtime.path)
    if any(
        len(sequence_positions(runtime_tokens, c_tokens(fragment, runtime.path))) != 1
        for fragment in required_windows_runtime_contract_fragments
    ):
        raise AuditError(
            "Cupid Toolchain fixed-point Windows runtime contract differs"
        )

    active_windows_publication_header = active_c_source(
        windows_publication_header_source
    )
    active_windows_publication_runtime = active_c_source(
        windows_publication_runtime_source
    )
    windows_publication_asm_lines = tuple(
        " ".join(line.split())
        for raw_line in windows_publication_start_source.splitlines()
        for line in (raw_line.split(";", 1)[0].strip(),)
        if line
    )
    # Bind the active header, runtime, and startup as one Windows ABI surface.
    windows_publication_header_digest = token_digest(
        c_tokens(
            active_windows_publication_header,
            windows_publication_header_path,
        )
    )
    windows_publication_runtime_digest = token_digest(
        c_tokens(
            active_windows_publication_runtime,
            windows_publication_runtime_path,
        )
    )
    windows_publication_start_digest = hashlib.sha256(
        "\n".join(windows_publication_asm_lines).encode("utf-8")
    ).hexdigest()
    windows_publication_sources_match = all(
        (
            windows_publication_header_digest
            == "507b484c5355e7f33fb6e07935f9a8384478c6c2ca335c136c43e612479e6113",
            windows_publication_runtime_digest
            == "536fa0a609ddaf6fe90c3fb0696c8e66823284634b75811f03d275427187ad0c",
            windows_publication_start_digest
            == "c2a891418d97f71b6a8aa42657aa683d578a7500f18a94e39bb7c522a0e6122b",
        )
    )
    if not windows_publication_sources_match:
        raise AuditError(
            "Cupid Toolchain fixed-point Windows publication contract differs"
        )

    windows_runtime_function_contracts = (
        (
            r"\bstatic\s+int\s+allocator_contract\s*"
            r"\(\s*void\s*\)\s*\{",
            "659f1cefcfe89461826d8a0ed85eed854ae523ad9c160c2754c1d426451d33c3",
            (
                "allocation = (unsigned char *)calloc(16u, 1u); "
                "if (allocation == (unsigned char *)0) { return 11; }",
                "for (index = 0u; index < 16u; index++) { "
                "if (allocation[index] != 0u) { free(allocation); "
                "return 12; } allocation[index] = "
                "(unsigned char)(index + 1u); }",
                "replacement = (unsigned char *)realloc(allocation, 64u); "
                "if (replacement == (unsigned char *)0) { "
                "free(allocation); return 13; }",
                "for (index = 0u; index < 16u; index++) { "
                "if (replacement[index] != "
                "(unsigned char)(index + 1u)) { free(replacement); "
                "return 14; } }",
                "free(replacement); errno = 0; overflow = "
                "calloc(CUPID_RUNTIME_UINT_MAX, 2u); "
                "if (overflow != (void *)0 || errno != ENOMEM) { "
                "free(overflow); return 15; } return 0;",
            ),
        ),
        (
            r"\bstatic\s+int\s+file_contract\s*"
            r"\(\s*const\s+char\s*\*\s*output_path\s*,\s*"
            r"const\s+char\s*\*\s*missing_path\s*\)\s*\{",
            "a47ba8934c40554c60affc5a312259eb4bae0e5f2ecac3172ed85db657aad289",
            (
                'if (fopen_s(&stream, output_path, "wb") != 0 || '
                "stream == (FILE *)0) { return 21; }",
                "if (fwrite(first, 1u, 4u, stream) != 4u || "
                "fflush(stream) != 0) { return 22; }",
                "shared_handle = CreateFileA(output_path, "
                "GENERIC_READ | GENERIC_WRITE | DELETE, "
                "FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, "
                "(LPSECURITY_ATTRIBUTES)0, OPEN_EXISTING, "
                "FILE_ATTRIBUTE_NORMAL, (HANDLE)0); "
                "if (shared_handle == INVALID_HANDLE_VALUE || "
                "!CloseHandle(shared_handle)) { "
                "(void)fclose(stream); return 22; }",
                'shared_reader = fopen(output_path, "rb"); '
                "(void)memset(contents, 0, sizeof(contents)); "
                "if (shared_reader == (FILE *)0) { "
                "(void)fclose(stream); return 22; } "
                "if (fread(contents, 1u, 4u, shared_reader) != 4u) { "
                "(void)fclose(shared_reader); (void)fclose(stream); "
                "return 22; } if (fclose(shared_reader) != 0) { "
                "(void)fclose(stream); return 22; } "
                "shared_reader = (FILE *)0; "
                "if (memcmp(contents, first, 4u) != 0 || "
                "fclose(stream) != 0) { return 22; }",
                'stream = fopen(output_path, "ab"); '
                "if (stream == (FILE *)0) { return 23; }",
                "if (fseek(stream, 0L, 0) != 0 || "
                "fwrite(appended, 1u, 4u, stream) != 4u || "
                "fclose(stream) != 0) { return 24; }",
                'stream = fopen(output_path, "rb"); '
                "if (stream == (FILE *)0) { return 25; }",
                "(void)memset(contents, 0, sizeof(contents)); "
                "if (fread(contents, 1u, 8u, stream) != 8u || "
                "fread(contents + 8, 1u, 1u, stream) != 0u || "
                "ferror(stream) != 0 || fclose(stream) != 0 || "
                "memcmp(contents, expected, 8u) != 0) { return 26; }",
                'errno = 0; if (fopen_s((FILE **)0, output_path, "rb") '
                "!= EINVAL || errno != EINVAL) { return 27; }",
                "errno = 0; stream = (FILE *)0; "
                'if (fopen_s(&stream, missing_path, "rb") != ENOENT || '
                "stream != (FILE *)0 || errno != ENOENT) { return 28; } "
                "return 0;",
            ),
        ),
        (
            r"\bstatic\s+int\s+directory_contract\s*"
            r"\(\s*void\s*\)\s*\{",
            "a60288a1df3c5cbe3253073f26a4c22ed72061b58f7959c5350223447fd92716",
            (
                "if (getcwd(directory, sizeof(directory)) != directory || "
                "directory[0] == '\\0') { return 31; }",
                "errno = 0; if (_getcwd(small, 1) != (char *)0 || "
                "errno != ERANGE) { return 32; }",
                "errno = 0; if (getcwd((char *)0, sizeof(directory)) != "
                "(char *)0 || errno != EINVAL) { return 33; } return 0;",
            ),
        ),
    )
    for signature, expected_digest, snippets in windows_runtime_function_contracts:
        tokens = runtime.function_tokens(signature)
        if (
            not _has_live_sequences(tokens, runtime.path, snippets)
            or token_digest(tokens) != expected_digest
        ):
            raise AuditError(
                "Cupid Toolchain fixed-point Windows runtime contract differs"
            )

    windows_runtime_main_tokens = runtime.function_tokens(
        r"\bint\s+main\s*\(\s*int\s+argc\s*,\s*char\s*\*\*\s*argv\s*\)\s*\{",
    )
    windows_runtime_main_sequences = (
        c_tokens(
            "result = allocator_contract();",
            windows_runtime_contract_path,
        ),
        c_tokens(
            "if (result == 0) { result = file_contract(argv[5], argv[6]); }",
            windows_runtime_contract_path,
        ),
        c_tokens(
            "if (result == 0) { result = directory_contract(); }",
            windows_runtime_contract_path,
        ),
    )
    windows_runtime_main_positions = (
        [
            sequence_positions(windows_runtime_main_tokens, sequence)
            for sequence in windows_runtime_main_sequences
        ]
        if windows_runtime_main_tokens is not None
        else []
    )
    if (
        token_digest(windows_runtime_main_tokens)
        != "c6c0bbe07e559de9de38198ad8a921b9539a598ed7a3eee503da11cb47c3ed1f"
        or len(windows_runtime_main_positions) != 3
        or any(
            len(positions) != 1 for positions in windows_runtime_main_positions
        )
        or not all(
            brace_depth(windows_runtime_main_tokens, positions[0]) == 0
            for positions in windows_runtime_main_positions
        )
        or not (
            windows_runtime_main_positions[0][0]
            < windows_runtime_main_positions[1][0]
            < windows_runtime_main_positions[2][0]
        )
    ):
        raise AuditError(
            "Cupid Toolchain fixed-point Windows runtime contract differs"
        )


def _validate_interface(linker_header_path: Path, cli: _CSource) -> None:
    linker_header_active = active_c_source(linker_header_path.read_text(encoding="utf-8"))
    image_enum_matches = re.findall(
        r"\btypedef\s+enum\s*\{([^{}]*)\}\s*"
        r"ctool_ld_image_kind_t\s*;",
        linker_header_active,
        flags=re.DOTALL,
    )
    request_matches = re.findall(
        r"\btypedef\s+struct\s*\{([^{}]*)\}\s*ctool_ld_request_t\s*;",
        linker_header_active,
        flags=re.DOTALL,
    )
    import_matches = re.findall(
        r"\btypedef\s+struct\s*\{([^{}]*)\}\s*"
        r"ctool_ld_pe32_import_t\s*;",
        linker_header_active,
        flags=re.DOTALL,
    )
    result_matches = re.findall(
        r"\btypedef\s+struct\s*\{([^{}]*)\}\s*ctool_ld_result_t\s*;",
        linker_header_active,
        flags=re.DOTALL,
    )
    publication_ops_matches = re.findall(
        r"\btypedef\s+struct\s*\{([^{}]*)\}\s*"
        r"cupidld_publication_ops_t\s*;",
        cli.active,
        flags=re.DOTALL,
    )
    expected_image_enum = (
        "CTOOL_LD_IMAGE_ELF32",
        "=",
        "0",
        ",",
        "CTOOL_LD_IMAGE_PE32_FIXED",
    )
    expected_request_member = (
        "ctool_ld_image_kind_t",
        "image_kind",
        ";",
    )
    expected_import_members = (
        "ctool_string_t",
        "symbol_name",
        ";",
        "ctool_string_t",
        "library_name",
        ";",
        "ctool_string_t",
        "procedure_name",
        ";",
    )
    expected_import_request_members = (
        (
            "const",
            "ctool_ld_pe32_import_t",
            "*",
            "pe32_imports",
            ";",
        ),
        ("ctool_u32", "pe32_import_count", ";"),
    )
    expected_import_result_members = (
        ("ctool_u32", "imported_symbol_count", ";"),
        ("ctool_u32", "imported_library_count", ";"),
    )
    expected_verifier_member = (
        "ctool_status_t",
        "(",
        "*",
        "verify",
        ")",
        "(",
        "const",
        "char",
        "*",
        "candidate",
        ",",
        "ctool_bytes_t",
        "contents",
        ")",
        ";",
    )
    request_tokens = (
        c_tokens(request_matches[0], linker_header_path)
        if len(request_matches) == 1
        else ()
    )
    result_tokens = (
        c_tokens(result_matches[0], linker_header_path)
        if len(result_matches) == 1
        else ()
    )
    if (
        len(image_enum_matches) != 1
        or c_tokens(image_enum_matches[0], linker_header_path)
        != expected_image_enum
        or len(request_matches) != 1
        or len(
            sequence_positions(
                request_tokens,
                expected_request_member,
            )
        )
        != 1
        or len(import_matches) != 1
        or c_tokens(import_matches[0], linker_header_path)
        != expected_import_members
        or any(
            len(sequence_positions(request_tokens, member)) != 1
            for member in expected_import_request_members
        )
        or len(result_matches) != 1
        or any(
            len(sequence_positions(result_tokens, member)) != 1
            for member in expected_import_result_members
        )
        or linker_header_active.count("CTOOL_LD_DIAG_BAD_IMPORT") != 1
    ):
        raise AuditError(
            "Cupid Toolchain fixed-point PE32 source contract differs: "
            "the public image, import, request, or result contract is absent"
        )
    if (
        len(publication_ops_matches) != 1
        or len(
            sequence_positions(
                c_tokens(publication_ops_matches[0], cli.path),
                expected_verifier_member,
            )
        )
        != 1
    ):
        raise AuditError(
            "Cupid Toolchain fixed-point PE32 source contract differs: "
            "the publication verifier operation is absent"
        )


def _validate_cli(cli: _CSource) -> None:
    parse_tokens = cli.function_tokens(
        r"\bstatic\s+int\s+cupidld_parse_cli\s*\([^;{}]*\)\s*\{",
    )
    import_parse_tokens = cli.function_tokens(
        r"\bstatic\s+int\s+cupidld_parse_import\s*\([^;{}]*\)\s*\{",
    )
    main_tokens = cli.function_tokens(
        r"\bint\s+main\s*\([^;{}]*\)\s*\{",
    )
    publication_tokens = cli.function_tokens(
        r"\bstatic\s+ctool_status_t\s+cupidld_publish_output_with_ops\s*"
        r"\([^;{}]*\)\s*\{",
    )
    verifier_tokens = cli.function_tokens(
        r"\bstatic\s+ctool_status_t\s+cupidld_publication_verify\s*"
        r"\([^;{}]*\)\s*\{",
    )
    publication_wrapper_tokens = cli.function_tokens(
        r"\bstatic\s+ctool_status_t\s+cupidld_publish_output\s*"
        r"\([^;{}]*\)\s*\{",
    )
    caller_output_tokens = cli.function_tokens(
        r"\bstatic\s+ctool_status_t\s+cupidld_write_caller_owned_output\s*"
        r"\([^;{}]*\)\s*\{",
    )
    caller_output_selector = c_tokens(
        'if (strcmp(argument, "--caller-owned-output") == 0) { '
        'if (cli->caller_owned_output == CTOOL_TRUE) { return 0; } '
        'cli->caller_owned_output = CTOOL_TRUE; continue; }',
        cli.path,
    )
    caller_output_selector_positions = (
        sequence_positions(parse_tokens, caller_output_selector)
        if parse_tokens is not None
        else []
    )
    accepted_machine = (
        "strcmp",
        "(",
        "cli",
        "->",
        "machine",
        ",",
        '"elf_i386"',
        ")",
        "!=",
        "0",
        "&&",
        "strcmp",
        "(",
        "cli",
        "->",
        "machine",
        ",",
        '"i386pe"',
        ")",
        "!=",
        "0",
    )
    rejected_script = (
        "strcmp",
        "(",
        "cli",
        "->",
        "machine",
        ",",
        '"i386pe"',
        ")",
        "==",
        "0",
        "||",
        "cli",
        "->",
        "have_text_address",
        "==",
        "CTOOL_TRUE",
        "||",
        "cli",
        "->",
        "entry",
        "!=",
        "(",
        "const",
        "char",
        "*",
        ")",
        "0",
    )
    image_kind_assignment = (
        "request",
        ".",
        "image_kind",
        "=",
        "strcmp",
        "(",
        "cli",
        ".",
        "machine",
        ",",
        '"i386pe"',
        ")",
        "==",
        "0",
        "?",
        "CTOOL_LD_IMAGE_PE32_FIXED",
        ":",
        "CTOOL_LD_IMAGE_ELF32",
        ";",
    )
    link_call = (
        "ctool_ld_link",
        "(",
        "job",
        ",",
        "&",
        "request",
        ",",
        "output",
        ",",
        "&",
        "result",
        ")",
    )
    publication_dispatch = c_tokens(
        "status = ctool_ld_link(job, &request, output, &result); "
        "if (status == CTOOL_OK) { "
        "status = cli.caller_owned_output == CTOOL_TRUE "
        "? cupidld_write_caller_owned_output(native_paths[output_native_index], "
        "ctool_buffer_view(output)) "
        ": cupidld_publish_output(native_paths[output_native_index], "
        "ctool_buffer_view(output)); }",
        cli.path,
    )
    accepted_machine_positions = (
        sequence_positions(parse_tokens, accepted_machine)
        if parse_tokens is not None
        else []
    )
    rejected_script_positions = (
        sequence_positions(parse_tokens, rejected_script)
        if parse_tokens is not None
        else []
    )
    parse_is_exact = (
        parse_tokens is not None
        and len(accepted_machine_positions) == 1
        and brace_depth(parse_tokens, accepted_machine_positions[0]) == 0
        and len(rejected_script_positions) == 1
        and brace_depth(parse_tokens, rejected_script_positions[0]) == 1
    )
    assignment_positions = (
        sequence_positions(main_tokens, image_kind_assignment)
        if main_tokens is not None
        else []
    )
    link_positions = (
        sequence_positions(main_tokens, link_call)
        if main_tokens is not None
        else []
    )
    publication_positions = (
        sequence_positions(main_tokens, publication_dispatch)
        if main_tokens is not None
        else []
    )
    import_request_assignment = (
        "request",
        ".",
        "pe32_imports",
        "=",
        "imports",
        ";",
        "request",
        ".",
        "pe32_import_count",
        "=",
        "cli",
        ".",
        "import_count",
        ";",
    )
    import_assignment_positions = (
        sequence_positions(main_tokens, import_request_assignment)
        if main_tokens is not None
        else []
    )
    required_cli_import_fragments = (
        "--import IAT_SYMBOL=LIBRARY:PROCEDURE",
        'cupidld_take_value(argc, argv, &index, argument, "--import",',
        "cli->imports[cli->import_count] = value;",
        "cli->import_count++;",
        'if (cli->import_count != 0u && strcmp(cli->machine, "i386pe") != 0)',
        "equals = strchr(text, '=');",
        ": strchr(equals + 1, ':');",
        "import_out->symbol_name.data = text;",
        "import_out->library_name.data = equals + 1;",
        "import_out->procedure_name.data = colon + 1;",
        "cupidld_parse_import(cli.imports[index], &imports[index]) == 0",
    )
    missing_cli_import_fragments = [
        fragment
        for fragment in required_cli_import_fragments
        if cli.active.count(fragment) != 1
    ]
    if (
        not parse_is_exact
        or import_parse_tokens is None
        or missing_cli_import_fragments
        or len(assignment_positions) != 1
        or len(import_assignment_positions) != 1
        or len(link_positions) != 1
        or len(publication_positions) != 1
        or len(caller_output_selector_positions) != 1
        or brace_depth(parse_tokens, caller_output_selector_positions[0]) != 1
        or token_digest(caller_output_tokens)
        != "680090bcd26c871c8833fcc632e86960a4e73b633ed9479e52b81ceaab9d9c6e"
        or assignment_positions[0] >= link_positions[0]
        or import_assignment_positions[0] >= link_positions[0]
        or brace_depth(main_tokens, assignment_positions[0]) != 0
        or brace_depth(main_tokens, import_assignment_positions[0]) != 0
        or brace_depth(main_tokens, publication_positions[0]) != 0
    ):
        raise AuditError(
            "Cupid Toolchain fixed-point PE32 source contract differs: "
            "the i386pe parser, import dispatch, or publication is absent"
        )

    publication_write = (
        "status",
        "=",
        "ops",
        "->",
        "write_all",
        "(",
        "&",
        "file",
        ",",
        "contents",
        ")",
        ";",
    )
    publication_close = (
        "ctool_status_t",
        "close_status",
        "=",
        "ops",
        "->",
        "close",
        "(",
        "&",
        "file",
        ")",
        ";",
    )
    publication_verify = (
        "if",
        "(",
        "status",
        "==",
        "CTOOL_OK",
        ")",
        "{",
        "status",
        "=",
        "ops",
        "->",
        "verify",
        "(",
        "candidate",
        ",",
        "contents",
        ")",
        ";",
        "}",
    )
    publication_replace = (
        "if",
        "(",
        "status",
        "==",
        "CTOOL_OK",
        ")",
        "{",
        "status",
        "=",
        "ops",
        "->",
        "replace",
        "(",
        "candidate",
        ",",
        "destination",
        ")",
        ";",
        "}",
    )
    publication_discard = (
        "if",
        "(",
        "status",
        "!=",
        "CTOOL_OK",
        ")",
        "{",
        "ops",
        "->",
        "discard",
        "(",
        "candidate",
        ")",
        ";",
        "}",
    )
    publication_wrapper = (
        "static",
        "const",
        "cupidld_publication_ops_t",
        "ops",
        "=",
        "{",
        "cupidld_publication_open",
        ",",
        "cupidld_publication_write_all",
        ",",
        "cupidld_publication_close",
        ",",
        "cupidld_publication_verify",
        ",",
        "cupidld_publication_replace",
        ",",
        "cupidld_publication_discard",
        "}",
        ";",
        "return",
        "cupidld_publish_output_with_ops",
        "(",
        "destination",
        ",",
        "contents",
        ",",
        "&",
        "ops",
        ")",
        ";",
    )
    publication_sequences = (
        publication_write,
        publication_close,
        publication_verify,
        publication_replace,
        publication_discard,
    )
    publication_sequence_positions = (
        [
            sequence_positions(publication_tokens, sequence)
            for sequence in publication_sequences
        ]
        if publication_tokens is not None
        else []
    )
    publication_order = (
        [positions[0] for positions in publication_sequence_positions]
        if len(publication_sequence_positions) == len(publication_sequences)
        and all(
            len(positions) == 1 for positions in publication_sequence_positions
        )
        else []
    )
    verifier_size_check = (
        "file_size",
        "<",
        "0l",
        "||",
        "(",
        "unsigned",
        "long",
        ")",
        "file_size",
        "!=",
        "contents",
        ".",
        "size",
    )
    verifier_read = (
        "fread",
        "(",
        "buffer",
        ",",
        "1u",
        ",",
        "(",
        "size_t",
        ")",
        "request",
        ",",
        "file",
        ")",
    )
    verifier_compare = (
        "memcmp",
        "(",
        "buffer",
        ",",
        "contents",
        ".",
        "data",
        "+",
        "total",
        ",",
        "count",
        ")",
        "!=",
        "0",
    )
    verifier_close = (
        "if",
        "(",
        "fclose",
        "(",
        "file",
        ")",
        "!=",
        "0",
        ")",
        "{",
        "status",
        "=",
        "CTOOL_ERR_IO",
        ";",
        "}",
        "return",
        "status",
        ";",
    )
    verifier_requirements = (
        verifier_size_check,
        verifier_read,
        verifier_compare,
        verifier_close,
    )
    verifier_positions = (
        [
            sequence_positions(verifier_tokens, requirement)
            for requirement in verifier_requirements
        ]
        if verifier_tokens is not None
        else []
    )
    verifier_order = (
        [positions[0] for positions in verifier_positions]
        if len(verifier_positions) == len(verifier_requirements)
        and all(len(positions) == 1 for positions in verifier_positions)
        else []
    )
    verifier_top_level_returns = (
        [
            index
            for index, token in enumerate(verifier_tokens)
            if token == "return" and brace_depth(verifier_tokens, index) == 0
        ]
        if verifier_tokens is not None
        else []
    )
    publication_top_level_returns = (
        [
            index
            for index, token in enumerate(publication_tokens)
            if token == "return"
            and brace_depth(publication_tokens, index) == 0
        ]
        if publication_tokens is not None
        else []
    )
    verified_replace_positions = (
        sequence_positions(
            publication_tokens,
            publication_verify + publication_replace,
        )
        if publication_tokens is not None
        else []
    )
    wrapper_positions = (
        sequence_positions(publication_wrapper_tokens, publication_wrapper)
        if publication_wrapper_tokens is not None
        else []
    )
    if (
        publication_tokens is None
        or publication_order != sorted(publication_order)
        or len(publication_order) != len(publication_sequences)
        or brace_depth(publication_tokens, publication_order[0]) != 0
        or brace_depth(publication_tokens, publication_order[1]) != 1
        or any(
            brace_depth(publication_tokens, position) != 0
            for position in publication_order[2:]
        )
        or len(verified_replace_positions) != 1
        or brace_depth(publication_tokens, verified_replace_positions[0]) != 0
        or len(publication_top_level_returns) != 1
        or publication_tokens[
            publication_top_level_returns[0] : publication_top_level_returns[0]
            + 3
        ]
        != ("return", "status", ";")
        or len(sequence_positions(publication_tokens, ("ops", "->", "verify")))
        != 2
        or len(
            sequence_positions(publication_tokens, ("ops", "->", "replace"))
        )
        != 2
        or len(verifier_positions) != len(verifier_requirements)
        or any(len(positions) != 1 for positions in verifier_positions)
        or verifier_order != sorted(verifier_order)
        or len(verifier_order) != len(verifier_requirements)
        or [
            brace_depth(verifier_tokens, position)
            for position in verifier_order
        ]
        != [0, 1, 1, 0]
        or len(verifier_top_level_returns) != 1
        or verifier_tokens[
            verifier_top_level_returns[0] : verifier_top_level_returns[0] + 3
        ]
        != ("return", "status", ";")
        or verifier_tokens.count("CTOOL_OK") != 4
        or len(wrapper_positions) != 1
        or brace_depth(publication_wrapper_tokens, wrapper_positions[0]) != 0
        or re.findall(
            r"\bcupidld_publication_verify\b",
            cli.structure,
        ).count("cupidld_publication_verify")
        != 2
        or re.findall(
            r"\bcupidld_publication_replace\b",
            cli.structure,
        ).count("cupidld_publication_replace")
        != 2
    ):
        raise AuditError(
            "Cupid Toolchain fixed-point PE32 source contract differs: "
            "publication does not verify the candidate before replacement"
        )


def _validate_serializer(core: _CSource, linker_tokens: tuple[str, ...] | None) -> None:
    serializer_tokens = core.function_tokens(
        r"\bstatic\s+ctool_status_t\s+ld_serialize_pe32_fixed\s*"
        r"\([^;{}]*\)\s*\{",
    )
    image_rva_limit_guard = (
        "if",
        "(",
        "image_size",
        ">",
        "LD_PE_NAME_RVA_LIMIT",
        ")",
        "{",
        "status",
        "=",
        "ld_diagnostic",
        "(",
        "link",
        "->",
        "job",
        ",",
        "CTOOL_LD_DIAG_LIMIT",
        ",",
        "ctool_string",
        "(",
        '""',
        ")",
        ",",
        "0u",
        ",",
        "0u",
        ",",
        '"CupidLD PE32 image exceeds the 2 GiB RVA range"',
        ",",
        "CTOOL_ERR_LIMIT",
        ")",
        ";",
        "goto",
        "done",
        ";",
        "}",
    )
    serializer_requirements = (
        (
            "link",
            "->",
            "request",
            "->",
            "layout",
            ".",
            "kind",
            "!=",
            "CTOOL_LD_LAYOUT_FIXED_TEXT",
        ),
        (
            "link",
            "->",
            "request",
            "->",
            "layout",
            ".",
            "as",
            ".",
            "fixed_text",
            ".",
            "base_address",
            "!=",
            "LD_PE_TEXT_ADDRESS",
        ),
        ('"CupidLD PE32 requires text address 0x00401000"',),
        image_rva_limit_guard,
        ("ld_put_pe32_dos_header", "(", "output", ")"),
        (
            "ld_put_pe32_optional_header",
            "(",
        ),
        (
            "ld_put_pe32_section_header",
            "(",
        ),
        (
            "result_out",
            "->",
            "bytes",
            "=",
            "ctool_buffer_view",
            "(",
            "output",
            ")",
            ".",
            "size",
            ";",
        ),
    )
    emitted_count_initialization = (
        "ctool_u32",
        "emitted_section_count",
        "=",
        "0u",
        ";",
    )
    emitted_count_loop = (
        "for",
        "(",
        "index",
        "=",
        "0u",
        ";",
        "index",
        "<",
        "link",
        "->",
        "output_count",
        ";",
        "index",
        "++",
        ")",
        "{",
        "if",
        "(",
        "link",
        "->",
        "outputs",
        "[",
        "index",
        "]",
        ".",
        "size",
        "!=",
        "0u",
        ")",
        "{",
        "emitted_section_count",
        "++",
        ";",
        "}",
        "}",
    )
    emitted_count_guard = (
        "if",
        "(",
        "emitted_section_count",
        "==",
        "0u",
        "||",
        "emitted_section_count",
        ">",
        "5u",
        ")",
    )
    emitted_header_overflow = (
        "ld_multiply_overflows",
        "(",
        "emitted_section_count",
        ",",
        "LD_PE_SECTION_HEADER_SIZE",
        ")",
        "==",
        "CTOOL_TRUE",
    )
    emitted_header_extent = (
        "headers_end",
        "=",
        "LD_PE_DOS_HEADER_SIZE",
        "+",
        "LD_PE_SIGNATURE_SIZE",
        "+",
        "LD_PE_COFF_HEADER_SIZE",
        "+",
        "LD_PE_OPTIONAL_HEADER_SIZE",
        "+",
        "emitted_section_count",
        "*",
        "LD_PE_SECTION_HEADER_SIZE",
        ";",
    )
    zero_size_layout_skip = (
        "if",
        "(",
        "section",
        "->",
        "size",
        "==",
        "0u",
        ")",
        "{",
        "if",
        "(",
        "section",
        "->",
        "file_size",
        "!=",
        "0u",
        ")",
        "{",
        "status",
        "=",
        "CTOOL_ERR_INTERNAL",
        ";",
        "goto",
        "done",
        ";",
        "}",
        "section",
        "->",
        "file_offset",
        "=",
        "0u",
        ";",
        "continue",
        ";",
        "}",
    )
    emitted_overlap_check = (
        "if",
        "(",
        "have_previous_section",
        "==",
        "CTOOL_TRUE",
        "&&",
        "section",
        "->",
        "address",
        "<",
        "previous_section_end",
        ")",
        "{",
        "status",
        "=",
        "CTOOL_ERR_INPUT",
        ";",
        "goto",
        "done",
        ";",
        "}",
        "previous_section_end",
        "=",
        "end",
        ";",
        "have_previous_section",
        "=",
        "CTOOL_TRUE",
        ";",
    )
    emitted_coff_count = (
        "ctool_buffer_put_le16",
        "(",
        "output",
        ",",
        "(",
        "ctool_u16",
        ")",
        "emitted_section_count",
        ")",
    )
    zero_size_header_skip = (
        "if",
        "(",
        "section",
        "->",
        "size",
        "==",
        "0u",
        ")",
        "{",
        "continue",
        ";",
        "}",
    )
    emitted_result_count = (
        "result_out",
        "->",
        "output_section_count",
        "=",
        "emitted_section_count",
        ";",
    )
    emitted_section_requirements = (
        emitted_count_initialization,
        emitted_count_loop,
        emitted_count_guard,
        emitted_header_overflow,
        emitted_header_extent,
        zero_size_layout_skip,
        emitted_overlap_check,
        emitted_coff_count,
        zero_size_header_skip,
        emitted_result_count,
    )
    request_validation = (
        "request",
        "->",
        "image_kind",
        "!=",
        "CTOOL_LD_IMAGE_ELF32",
        "&&",
        "request",
        "->",
        "image_kind",
        "!=",
        "CTOOL_LD_IMAGE_PE32_FIXED",
    )
    serializer_dispatch = (
        "if",
        "(",
        "request",
        "->",
        "image_kind",
        "==",
        "CTOOL_LD_IMAGE_PE32_FIXED",
        ")",
        "{",
        "status",
        "=",
        "ld_serialize_pe32_fixed",
        "(",
        "&",
        "link",
        ",",
        "output",
        ",",
        "&",
        "result",
        ")",
        ";",
        "}",
        "else",
        "{",
        "status",
        "=",
        "ld_serialize_elf32_exec",
        "(",
        "&",
        "link",
        ",",
        "output",
        ",",
        "&",
        "result",
        ")",
        ";",
        "}",
    )
    serialization_guard = (
        "if",
        "(",
        "status",
        "==",
        "CTOOL_OK",
        ")",
        "{",
        "phase",
        "=",
        '"CupidLD executable serialization failed"',
        ";",
        *serializer_dispatch,
        "}",
    )
    core_identifiers = re.findall(
        r"\b[A-Za-z_][A-Za-z0-9_]*\b", core.structure
    )
    serializer_is_exact = serializer_tokens is not None and all(
        len(sequence_positions(serializer_tokens, requirement)) == 1
        for requirement in serializer_requirements
    )
    emitted_section_positions = (
        [
            sequence_positions(serializer_tokens, requirement)
            for requirement in emitted_section_requirements
        ]
        if serializer_tokens is not None
        else []
    )
    emitted_section_order = (
        [positions[0] for positions in emitted_section_positions]
        if len(emitted_section_positions) == len(emitted_section_requirements)
        and all(len(positions) == 1 for positions in emitted_section_positions)
        else []
    )
    emitted_sections_are_exact = (
        serializer_tokens is not None
        and emitted_section_order == sorted(emitted_section_order)
        and len(emitted_section_order) == len(emitted_section_requirements)
        and [
            brace_depth(serializer_tokens, position)
            for position in emitted_section_order
        ]
        == [0, 0, 0, 0, 0, 1, 1, 1, 1, 1]
        and serializer_tokens.count("emitted_section_count") == 9
        and len(
            sequence_positions(
                serializer_tokens,
                (
                    "emitted_section_count",
                    "*",
                    "LD_PE_SECTION_HEADER_SIZE",
                ),
            )
        )
        == 2
        and len(
            sequence_positions(
                serializer_tokens,
                ("result_out", "->", "output_section_count"),
            )
        )
        == 1
    )
    validation_positions = (
        sequence_positions(linker_tokens, request_validation)
        if linker_tokens is not None
        else []
    )
    serialization_positions = (
        sequence_positions(linker_tokens, serialization_guard)
        if linker_tokens is not None
        else []
    )
    dispatch_is_exact = (
        linker_tokens is not None
        and len(validation_positions) == 1
        and brace_depth(linker_tokens, validation_positions[0]) == 0
        and len(serialization_positions) == 1
        and brace_depth(linker_tokens, serialization_positions[0]) == 0
        and core_identifiers.count("ld_serialize_pe32_fixed") == 2
        and core_identifiers.count("CTOOL_LD_IMAGE_PE32_FIXED") == 3
    )
    if (
        not serializer_is_exact
        or not emitted_sections_are_exact
        or not dispatch_is_exact
    ):
        raise AuditError(
            "Cupid Toolchain fixed-point PE32 source contract differs: "
            "the fixed serializer, emitted sections, or dispatch differ"
        )


def _validate_imports(core: _CSource, linker_tokens: tuple[str, ...] | None) -> None:
    linker_core_preprocessing_tokens = c_tokens(core.active, core.path)
    import_builder_tokens = core.function_tokens(
        r"\bstatic\s+ctool_status_t\s+ld_prepare_pe32_imports\s*"
        r"\([^;{}]*\)\s*\{",
    )
    import_compare_tokens = core.function_tokens(
        r"\bstatic\s+ctool_i32\s+ld_pe32_import_compare\s*"
        r"\([^;{}]*\)\s*\{",
    )
    relocation_tokens = core.function_tokens(
        r"\bstatic\s+ctool_status_t\s+ld_apply_relocations\s*"
        r"\([^;{}]*\)\s*\{",
    )
    optional_header_tokens = core.function_tokens(
        r"\bstatic\s+ctool_status_t\s+ld_put_pe32_optional_header\s*"
        r"\([^;{}]*\)\s*\{",
    )
    import_pipeline = (
        (
            "status",
            "=",
            "ld_prepare_pe32_imports",
            "(",
            "&",
            "link",
            ")",
            ";",
        ),
        (
            "status",
            "=",
            "ld_finalize_globals",
            "(",
            "&",
            "link",
            ")",
            ";",
        ),
        (
            "status",
            "=",
            "ld_apply_relocations",
            "(",
            "&",
            "link",
            ")",
            ";",
        ),
    )
    import_pipeline_positions = (
        [sequence_positions(linker_tokens, step) for step in import_pipeline]
        if linker_tokens is not None
        else []
    )
    import_pipeline_order = (
        [positions[0] for positions in import_pipeline_positions]
        if len(import_pipeline_positions) == len(import_pipeline)
        and all(len(positions) == 1 for positions in import_pipeline_positions)
        else []
    )
    import_sort_call = (
        "ld_pe32_import_sort",
        "(",
        "link",
        "->",
        "pe32_imports",
        ",",
        "import_count",
        ")",
        ";",
    )
    import_sort_positions = (
        sequence_positions(import_builder_tokens, import_sort_call)
        if import_builder_tokens is not None
        else []
    )
    import_duplicate_guard = (
        "if",
        "(",
        "global",
        "->",
        "import_selected",
        "==",
        "CTOOL_TRUE",
        ")",
        "{",
        "return",
        "ld_pe32_import_error",
        "(",
        "link",
        ",",
        "index",
        ",",
        '"CupidLD PE32 imports contain the same IAT symbol twice"',
        ")",
        ";",
        "}",
    )
    import_duplicate_guard_positions = (
        sequence_positions(import_builder_tokens, import_duplicate_guard)
        if import_builder_tokens is not None
        else []
    )
    import_selected_assignment = (
        "global",
        "->",
        "import_selected",
        "=",
        "CTOOL_TRUE",
        ";",
    )
    import_selected_assignment_positions = (
        sequence_positions(import_builder_tokens, import_selected_assignment)
        if import_builder_tokens is not None
        else []
    )
    name_rva_limit_definition = (
        "#",
        "define",
        "LD_PE_NAME_RVA_LIMIT",
        "0x80000000u",
    )
    name_rva_limit_definition_positions = sequence_positions(
        linker_core_preprocessing_tokens, name_rva_limit_definition
    )
    import_table_rva_guard = (
        "if",
        "(",
        "address",
        "<",
        "LD_PE_IMAGE_BASE",
        "||",
        "address",
        "-",
        "LD_PE_IMAGE_BASE",
        ">=",
        "LD_PE_NAME_RVA_LIMIT",
        "||",
        "import_payload_size",
        ">",
        "LD_PE_NAME_RVA_LIMIT",
        "-",
        "(",
        "address",
        "-",
        "LD_PE_IMAGE_BASE",
        ")",
        ")",
        "{",
        "return",
        "ld_pe32_import_error",
        "(",
        "link",
        ",",
        "0u",
        ",",
        '"CupidLD PE32 import table exceeds the name RVA range"',
        ")",
        ";",
        "}",
    )
    import_table_rva_guard_positions = (
        sequence_positions(import_builder_tokens, import_table_rva_guard)
        if import_builder_tokens is not None
        else []
    )
    import_thunk_rva_guard = (
        "if",
        "(",
        "hint_rva",
        ">=",
        "LD_PE_NAME_RVA_LIMIT",
        ")",
        "{",
        "return",
        "ld_pe32_import_error",
        "(",
        "link",
        ",",
        "import_index",
        ",",
        '"CupidLD PE32 import thunk has the ordinal flag set"',
        ")",
        ";",
        "}",
    )
    import_thunk_rva_guard_positions = (
        sequence_positions(import_builder_tokens, import_thunk_rva_guard)
        if import_builder_tokens is not None
        else []
    )
    required_core_import_fragments = (
        "request->pe32_import_count != 0u &&",
        "request->pe32_imports == (const ctool_ld_pe32_import_t *)0",
        "CupidLD imports require the fixed PE32 image profile",
        'ld_begin_output(link, ctool_string(".idata"), address,',
        "section->flags = CTOOL_ELF32_SHF_ALLOC | CTOOL_ELF32_SHF_WRITE;",
        "global->rank = LD_DEFINITION_IMPORT;",
        "global->value = address + import->iat_offset;",
        "link->pe32_import_directory_size = descriptor_size;",
        "link->pe32_iat_directory_rva =",
        "link->globals[global_index].rank == LD_DEFINITION_IMPORT &&",
        "relocation->type != CTOOL_ELF32_R_386_32 ||",
        "relocation->addend != 0",
        "CupidLD IAT symbols require an absolute zero-addend relocation",
        "if (directory == LD_PE_IMPORT_DIRECTORY)",
        "else if (directory == LD_PE_IAT_DIRECTORY)",
        "result_out->imported_symbol_count = link->pe32_import_count;",
        "result_out->imported_library_count = link->pe32_library_count;",
        "CupidLD PE32 imports use inconsistent library spelling",
        "CupidLD PE32 imports contain the same IAT symbol twice",
        "CupidLD PE32 imports contain the same procedure twice",
    )
    missing_core_import_fragments = [
        fragment
        for fragment in required_core_import_fragments
        if core.active.count(fragment) < 1
    ]
    if (
        import_builder_tokens is None
        or import_compare_tokens is None
        or relocation_tokens is None
        or optional_header_tokens is None
        or missing_core_import_fragments
        or len(import_sort_positions) != 1
        or len(import_duplicate_guard_positions) != 1
        or len(import_selected_assignment_positions) != 1
        or len(name_rva_limit_definition_positions) != 1
        or len(import_table_rva_guard_positions) != 1
        or len(import_thunk_rva_guard_positions) != 1
        or import_duplicate_guard_positions[0]
        >= import_selected_assignment_positions[0]
        or import_pipeline_order != sorted(import_pipeline_order)
        or len(import_pipeline_order) != len(import_pipeline)
        or any(
            brace_depth(linker_tokens, position) != 1
            for position in import_pipeline_order
        )
    ):
        raise AuditError(
            "Cupid Toolchain fixed-point PE32 import contract differs: "
            "canonical construction, relocation safety, or staged dispatch "
            "is absent"
        )


def validate(root: Path) -> None:
    """Reject changes to the runtime, linker interface or PE32 output rules."""
    toolchain = root / "toolchain"
    try:
        _validate_runtime(root)
        cli = _CSource(toolchain / "cupidld_main.cc")
        _validate_interface(toolchain / "cupidld.h", cli)
        _validate_cli(cli)
        core = _CSource(toolchain / "cupidld.cc")
    except OSError as exc:
        raise AuditError("Cupid Toolchain fixed-point contract is unavailable") from exc

    linker_tokens = core.function_tokens(
        r"\bctool_status_t\s+ctool_ld_link\s*\([^;{}]*\)\s*\{",
    )
    _validate_serializer(core, linker_tokens)
    _validate_imports(core, linker_tokens)

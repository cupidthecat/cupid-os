## @file build_graph_fixed_point.py
#  @brief Check the source lists and build steps for the hosted toolchain.
"""Compare the bootstrap plans, behavior checks and publication inputs."""

from __future__ import annotations

import ast
import re
from pathlib import Path

if __package__:
    from tools import build_graph_ast as python_ast
    from tools import build_graph_behavior as behavior
    from tools import build_graph_features as source_features
    from tools import build_graph_pe32 as pe32
    from tools import build_graph_publication as publication
    from tools.build_graph_features import AuditError
else:
    import build_graph_ast as python_ast
    import build_graph_behavior as behavior
    import build_graph_features as source_features
    import build_graph_pe32 as pe32
    import build_graph_publication as publication
    from build_graph_features import AuditError


def validate(
    root: Path, publication_inputs: tuple[str, ...],
) -> dict[str, object]:
    test_path = root / "tests" / "test_toolchain_cupidc_object.py"
    driver_path = root / "toolchain" / "cupidc_main.cc"
    bootstrap_path = root / "tools" / "bootstrap_toolchain.py"
    try:
        test_source = test_path.read_text(encoding="utf-8")
        host_inputs = (root / "bootstrap/host/inputs.inc").read_text(encoding="utf-8")
        driver_source = driver_path.read_text(encoding="utf-8")
        bootstrap_source = bootstrap_path.read_text(encoding="utf-8")
        test_tree = ast.parse(test_source, filename=str(test_path))
        bootstrap_tree = ast.parse(
            bootstrap_source, filename=str(bootstrap_path)
        )
    except (OSError, SyntaxError) as exc:
        raise AuditError(
            "Cupid Toolchain fixed-point contract is unavailable"
        ) from exc

    host_paths = re.findall(r'^ *\{"([^"]+)",', host_inputs, re.MULTILINE)
    if not host_paths or host_paths != sorted(set(host_paths)):
        raise AuditError("Hosted SDK source paths must be sorted and unique")

    pe32.validate(root)

    assignments: dict[str, object] = {}
    for node in test_tree.body:
        if not isinstance(node, ast.Assign) or len(node.targets) != 1:
            continue
        target = node.targets[0]
        if not isinstance(target, ast.Name):
            continue
        if target.id not in {
            "CUPIDC_FIXED_POINT_SOURCES",
            "CUPIDC_FIXED_POINT_INCLUDE_ARGUMENTS",
            "CUPIDC_FIXED_POINT_LINK_ORDER",
            "CUPID_TOOLCHAIN_FIXED_POINT_SOURCES",
            "CUPID_TOOLCHAIN_FIXED_POINT_LINKS",
        }:
            continue
        try:
            assignments[target.id] = ast.literal_eval(node.value)
        except (TypeError, ValueError) as exc:
            raise AuditError(
                f"Cupid Toolchain fixed-point manifest is not literal: {target.id}"
            ) from exc

    expected_compiler_sources = (
        ("ctool", "/toolchain/ctool.cc", False),
        ("ctool_host", "/toolchain/ctool_host.cc", False),
        ("cupidc_pp", "/toolchain/cupidc_pp.cc", False),
        ("cupidc_pp_lex", "/toolchain/cupidc_pp_lex.cc", False),
        ("cupidc_pp_expand", "/toolchain/cupidc_pp_expand.cc", False),
        ("cupidc_pp_condition", "/toolchain/cupidc_pp_condition.cc", False),
        ("cupidc_pp_directives", "/toolchain/cupidc_pp_directives.cc", False),
        ("cupidc_type", "/toolchain/cupidc_type.cc", False),
        ("cupidc_frontend", "/toolchain/cupidc_frontend.cc", False),
        ("cupidc_frontend_addresses", "/toolchain/cupidc_frontend_addresses.cc", False),
        ("cupidc_frontend_assembly_operands", "/toolchain/cupidc_frontend_assembly_operands.cc", False),
        ("cupidc_frontend_assembly_validation", "/toolchain/cupidc_frontend_assembly_validation.cc", False),
        ("cupidc_frontend_attributes", "/toolchain/cupidc_frontend_attributes.cc", False),
        ("cupidc_frontend_bindings", "/toolchain/cupidc_frontend_bindings.cc", False),
        ("cupidc_frontend_composite", "/toolchain/cupidc_frontend_composite.cc", False),
        ("cupidc_frontend_constant_expression", "/toolchain/cupidc_frontend_constant_expression.cc", False),
        ("cupidc_frontend_conversions", "/toolchain/cupidc_frontend_conversions.cc", False),
        ("cupidc_frontend_declarations", "/toolchain/cupidc_frontend_declarations.cc", False),
        ("cupidc_frontend_declarators", "/toolchain/cupidc_frontend_declarators.cc", False),
        ("cupidc_frontend_definitions", "/toolchain/cupidc_frontend_definitions.cc", False),
        ("cupidc_frontend_floating_constants", "/toolchain/cupidc_frontend_floating_constants.cc", False),
        ("cupidc_frontend_initializers", "/toolchain/cupidc_frontend_initializers.cc", False),
        ("cupidc_frontend_layout_queries", "/toolchain/cupidc_frontend_layout_queries.cc", False),
        ("cupidc_frontend_literals", "/toolchain/cupidc_frontend_literals.cc", False),
        ("cupidc_frontend_operators", "/toolchain/cupidc_frontend_operators.cc", False),
        ("cupidc_frontend_postfix", "/toolchain/cupidc_frontend_postfix.cc", False),
        ("cupidc_frontend_publish", "/toolchain/cupidc_frontend_publish.cc", False),
        ("cupidc_frontend_statements", "/toolchain/cupidc_frontend_statements.cc", False),
        ("cupidc_frontend_static_values", "/toolchain/cupidc_frontend_static_values.cc", False),
        ("cupidc_frontend_syntax_nodes", "/toolchain/cupidc_frontend_syntax_nodes.cc", False),
        ("cupidc_frontend_types", "/toolchain/cupidc_frontend_types.cc", False),
        ("cupidc_ir", "/toolchain/cupidc_ir.cc", False),
        ("cupidc_ir_assembly", "/toolchain/cupidc_ir_assembly.cc", False),
        ("cupidc_ir_types", "/toolchain/cupidc_ir_types.cc", False),
        ("cupidc_ir_stack", "/toolchain/cupidc_ir_stack.cc", False),
        ("cupidc_ir_expressions", "/toolchain/cupidc_ir_expressions.cc", False),
        ("cupidc_ir_arithmetic", "/toolchain/cupidc_ir_arithmetic.cc", False),
        ("cupidc_ir_stores", "/toolchain/cupidc_ir_stores.cc", False),
        ("cupidc_ir_initializers", "/toolchain/cupidc_ir_initializers.cc", False),
        ("cupidc_ir_control", "/toolchain/cupidc_ir_control.cc", False),
        ("cupidc_ir_functions", "/toolchain/cupidc_ir_functions.cc", False),
        ("cupidc_emit", "/toolchain/cupidc_emit.cc", False),
        ("cupidc_emit_asm", "/toolchain/cupidc_emit_asm.cc", False),
        ("cupidc_emit_asm_registers", "/toolchain/cupidc_emit_asm_registers.cc", False),
        ("cupidc_emit_asm_x87", "/toolchain/cupidc_emit_asm_x87.cc", False),
        ("cupidc_emit_calls", "/toolchain/cupidc_emit_calls.cc", False),
        ("cupidc_emit_data", "/toolchain/cupidc_emit_data.cc", False),
        ("cupidc_emit_file_assembly", "/toolchain/cupidc_emit_file_assembly.cc", False),
        ("cupidc_emit_float", "/toolchain/cupidc_emit_float.cc", False),
        ("cupidc_emit_functions", "/toolchain/cupidc_emit_functions.cc", False),
        ("cupidc_emit_instructions", "/toolchain/cupidc_emit_instructions.cc", False),
        ("cupidc_emit_types", "/toolchain/cupidc_emit_types.cc", False),
        ("cupidc_emit_wide", "/toolchain/cupidc_emit_wide.cc", False),
        ("cupidc_emit_x86", "/toolchain/cupidc_emit_x86.cc", False),
        ("elf32", "/toolchain/elf32.cc", False),
        ("x86", "/toolchain/x86.cc", False),
        ("x86_decode", "/toolchain/x86_decode.cc", False),
        ("x86_encode", "/toolchain/x86_encode.cc", False),
        ("cupidc_main", "/toolchain/cupidc_main.cc", False),
        (
            "runtime",
            "/toolchain/hosted/i386-linux/runtime.cc",
            True,
        ),
    )
    expected_toolchain_sources = (
        (
            "runtime",
            "/toolchain/hosted/i386-linux/runtime.cc",
            True,
        ),
        ("ctool", "/toolchain/ctool.cc", False),
        ("ctool_host", "/toolchain/ctool_host.cc", False),
        ("elf32", "/toolchain/elf32.cc", False),
        ("x86", "/toolchain/x86.cc", False),
        ("x86_decode", "/toolchain/x86_decode.cc", False),
        ("x86_encode", "/toolchain/x86_encode.cc", False),
        ("cupidasm", "/toolchain/cupidasm.cc", False),
        ("cupidasm_elf", "/toolchain/cupidasm_elf.cc", False),
        ("cupidasm_expr", "/toolchain/cupidasm_expr.cc", False),
        ("cupidasm_layout", "/toolchain/cupidasm_layout.cc", False),
        ("cupidasm_lex", "/toolchain/cupidasm_lex.cc", False),
        ("cupidasm_parse", "/toolchain/cupidasm_parse.cc", False),
        ("cupidasm_raw", "/toolchain/cupidasm_raw.cc", False),
        ("cupidasm_main", "/toolchain/cupidasm_main.cc", False),
        ("cupiddis", "/toolchain/cupiddis.cc", False),
        ("cupiddis_order", "/toolchain/cupiddis_order.cc", False),
        ("cupiddis_policy", "/toolchain/cupiddis_policy.cc", False),
        ("cupiddis_raw", "/toolchain/cupiddis_raw.cc", False),
        ("cupiddis_render_code", "/toolchain/cupiddis_render_code.cc", False),
        ("cupiddis_render_metadata", "/toolchain/cupiddis_render_metadata.cc", False),
        ("cupiddis_main", "/toolchain/cupiddis_main.cc", False),
        ("cupidobj", "/toolchain/cupidobj.cc", False),
        ("cupidobj_main", "/toolchain/cupidobj_main.cc", False),
        ("iso_fixture_bundle", "/toolchain/iso_fixture_bundle.cc", False),
        ("cupidld", "/toolchain/cupidld.cc", False),
        ("cupidld_main", "/toolchain/cupidld_main.cc", False),
        ("cupidc_pp", "/toolchain/cupidc_pp.cc", False),
        ("cupidc_pp_lex", "/toolchain/cupidc_pp_lex.cc", False),
        ("cupidc_pp_expand", "/toolchain/cupidc_pp_expand.cc", False),
        ("cupidc_pp_condition", "/toolchain/cupidc_pp_condition.cc", False),
        ("cupidc_pp_directives", "/toolchain/cupidc_pp_directives.cc", False),
        ("cupidc_type", "/toolchain/cupidc_type.cc", False),
        ("cupidc_frontend", "/toolchain/cupidc_frontend.cc", False),
        ("cupidc_frontend_addresses", "/toolchain/cupidc_frontend_addresses.cc", False),
        ("cupidc_frontend_assembly_operands", "/toolchain/cupidc_frontend_assembly_operands.cc", False),
        ("cupidc_frontend_assembly_validation", "/toolchain/cupidc_frontend_assembly_validation.cc", False),
        ("cupidc_frontend_attributes", "/toolchain/cupidc_frontend_attributes.cc", False),
        ("cupidc_frontend_bindings", "/toolchain/cupidc_frontend_bindings.cc", False),
        ("cupidc_frontend_composite", "/toolchain/cupidc_frontend_composite.cc", False),
        ("cupidc_frontend_constant_expression", "/toolchain/cupidc_frontend_constant_expression.cc", False),
        ("cupidc_frontend_conversions", "/toolchain/cupidc_frontend_conversions.cc", False),
        ("cupidc_frontend_declarations", "/toolchain/cupidc_frontend_declarations.cc", False),
        ("cupidc_frontend_declarators", "/toolchain/cupidc_frontend_declarators.cc", False),
        ("cupidc_frontend_definitions", "/toolchain/cupidc_frontend_definitions.cc", False),
        ("cupidc_frontend_floating_constants", "/toolchain/cupidc_frontend_floating_constants.cc", False),
        ("cupidc_frontend_initializers", "/toolchain/cupidc_frontend_initializers.cc", False),
        ("cupidc_frontend_layout_queries", "/toolchain/cupidc_frontend_layout_queries.cc", False),
        ("cupidc_frontend_literals", "/toolchain/cupidc_frontend_literals.cc", False),
        ("cupidc_frontend_operators", "/toolchain/cupidc_frontend_operators.cc", False),
        ("cupidc_frontend_postfix", "/toolchain/cupidc_frontend_postfix.cc", False),
        ("cupidc_frontend_publish", "/toolchain/cupidc_frontend_publish.cc", False),
        ("cupidc_frontend_statements", "/toolchain/cupidc_frontend_statements.cc", False),
        ("cupidc_frontend_static_values", "/toolchain/cupidc_frontend_static_values.cc", False),
        ("cupidc_frontend_syntax_nodes", "/toolchain/cupidc_frontend_syntax_nodes.cc", False),
        ("cupidc_frontend_types", "/toolchain/cupidc_frontend_types.cc", False),
        ("cupidc_ir", "/toolchain/cupidc_ir.cc", False),
        ("cupidc_ir_assembly", "/toolchain/cupidc_ir_assembly.cc", False),
        ("cupidc_ir_types", "/toolchain/cupidc_ir_types.cc", False),
        ("cupidc_ir_stack", "/toolchain/cupidc_ir_stack.cc", False),
        ("cupidc_ir_expressions", "/toolchain/cupidc_ir_expressions.cc", False),
        ("cupidc_ir_arithmetic", "/toolchain/cupidc_ir_arithmetic.cc", False),
        ("cupidc_ir_stores", "/toolchain/cupidc_ir_stores.cc", False),
        ("cupidc_ir_initializers", "/toolchain/cupidc_ir_initializers.cc", False),
        ("cupidc_ir_control", "/toolchain/cupidc_ir_control.cc", False),
        ("cupidc_ir_functions", "/toolchain/cupidc_ir_functions.cc", False),
        ("cupidc_emit", "/toolchain/cupidc_emit.cc", False),
        ("cupidc_emit_asm", "/toolchain/cupidc_emit_asm.cc", False),
        ("cupidc_emit_asm_registers", "/toolchain/cupidc_emit_asm_registers.cc", False),
        ("cupidc_emit_asm_x87", "/toolchain/cupidc_emit_asm_x87.cc", False),
        ("cupidc_emit_calls", "/toolchain/cupidc_emit_calls.cc", False),
        ("cupidc_emit_data", "/toolchain/cupidc_emit_data.cc", False),
        ("cupidc_emit_file_assembly", "/toolchain/cupidc_emit_file_assembly.cc", False),
        ("cupidc_emit_float", "/toolchain/cupidc_emit_float.cc", False),
        ("cupidc_emit_functions", "/toolchain/cupidc_emit_functions.cc", False),
        ("cupidc_emit_instructions", "/toolchain/cupidc_emit_instructions.cc", False),
        ("cupidc_emit_types", "/toolchain/cupidc_emit_types.cc", False),
        ("cupidc_emit_wide", "/toolchain/cupidc_emit_wide.cc", False),
        ("cupidc_emit_x86", "/toolchain/cupidc_emit_x86.cc", False),
        ("cupidc_main", "/toolchain/cupidc_main.cc", False),
    )
    expected_include_arguments = (
        "-I",
        "/toolchain",
        "--include-angle",
        "/toolchain/hosted/i386-linux/include",
    )
    expected_link_order = (
        "start",
        "cupidc_main",
        "cupidc_emit",
        "cupidc_emit_asm",
        "cupidc_emit_asm_registers",
        "cupidc_emit_asm_x87",
        "cupidc_emit_calls",
        "cupidc_emit_data",
        "cupidc_emit_file_assembly",
        "cupidc_emit_float",
        "cupidc_emit_functions",
        "cupidc_emit_instructions",
        "cupidc_emit_types",
        "cupidc_emit_wide",
        "cupidc_emit_x86",
        "cupidc_ir",
        "cupidc_ir_assembly",
        "cupidc_ir_types",
        "cupidc_ir_stack",
        "cupidc_ir_expressions",
        "cupidc_ir_arithmetic",
        "cupidc_ir_stores",
        "cupidc_ir_initializers",
        "cupidc_ir_control",
        "cupidc_ir_functions",
        "cupidc_frontend",
        "cupidc_frontend_addresses",
        "cupidc_frontend_assembly_operands",
        "cupidc_frontend_assembly_validation",
        "cupidc_frontend_attributes",
        "cupidc_frontend_bindings",
        "cupidc_frontend_composite",
        "cupidc_frontend_constant_expression",
        "cupidc_frontend_conversions",
        "cupidc_frontend_declarations",
        "cupidc_frontend_declarators",
        "cupidc_frontend_definitions",
        "cupidc_frontend_floating_constants",
        "cupidc_frontend_initializers",
        "cupidc_frontend_layout_queries",
        "cupidc_frontend_literals",
        "cupidc_frontend_operators",
        "cupidc_frontend_postfix",
        "cupidc_frontend_publish",
        "cupidc_frontend_statements",
        "cupidc_frontend_static_values",
        "cupidc_frontend_syntax_nodes",
        "cupidc_frontend_types",
        "cupidc_type",
        "cupidc_pp",
        "cupidc_pp_lex",
        "cupidc_pp_expand",
        "cupidc_pp_condition",
        "cupidc_pp_directives",
        "ctool_host",
        "ctool",
        "elf32",
        "x86",
        "x86_decode",
        "x86_encode",
        "runtime",
    )
    expected_toolchain_links = (
        (
            "cupidasm",
            (
                "start",
                "cupidasm_main",
                "cupidasm",
                "cupidasm_elf",
                "cupidasm_expr",
                "cupidasm_layout",
                "cupidasm_lex",
                "cupidasm_parse",
                "cupidasm_raw",
                "ctool_host",
                "ctool",
                "elf32",
                "x86",
                "x86_decode",
                "x86_encode",
                "runtime",
            ),
        ),
        (
            "cupiddis",
            (
                "start",
                "cupiddis_main",
                "cupiddis",
                "cupiddis_order",
                "cupiddis_policy",
                "cupiddis_raw",
                "cupiddis_render_code",
                "cupiddis_render_metadata",
                "ctool_host",
                "ctool",
                "elf32",
                "x86",
                "x86_decode",
                "x86_encode",
                "runtime",
            ),
        ),
        (
            "cupidld",
            (
                "start",
                "cupidld_main",
                "cupidld",
                "ctool_host",
                "ctool",
                "elf32",
                "runtime",
            ),
        ),
        (
            "cupidobj",
            (
                "start",
                "cupidobj_main",
                "cupidobj",
                "iso_fixture_bundle",
                "ctool_host",
                "ctool",
                "elf32",
                "runtime",
            ),
        ),
        ("cupidc", expected_link_order),
    )
    expected_assignments = {
        "CUPIDC_FIXED_POINT_SOURCES": expected_compiler_sources,
        "CUPIDC_FIXED_POINT_INCLUDE_ARGUMENTS": expected_include_arguments,
        "CUPIDC_FIXED_POINT_LINK_ORDER": expected_link_order,
        "CUPID_TOOLCHAIN_FIXED_POINT_SOURCES": expected_toolchain_sources,
        "CUPID_TOOLCHAIN_FIXED_POINT_LINKS": expected_toolchain_links,
    }
    for name, expected in expected_assignments.items():
        if assignments.get(name) != expected:
            raise AuditError(
                f"Cupid Toolchain fixed-point manifest differs: {name}"
            )

    iso_publication_toolchain_sources = expected_toolchain_sources + (
        ("cupidbuild", "/toolchain/cupidbuild.cc", False),
        ("cupidbuild_host", "/toolchain/cupidbuild_host.cc", False),
        ("cupidbuild_main", "/toolchain/cupidbuild_main.cc", False),
        ("seed_manifest", "/toolchain/seed_manifest.cc", False),
        ("seed_release", "/toolchain/seed_release.cc", False),
        ("contract_parse_internal", "/toolchain/contract_parse_internal.cc", False),
        ("cupidbuild_artifacts", "/toolchain/cupidbuild_artifacts.cc", False),
        ("artifact_size_policy", "/toolchain/artifact_size_policy.cc", False),
        ("user_syscall_abi", "/toolchain/user_syscall_abi.cc", False),
        ("cupidbuild_user_abi", "/toolchain/cupidbuild_user_abi.cc", False),
        ("cupidbuild_iso", "/toolchain/cupidbuild_iso.cc", False),
        ("cupidbuild_iso_capture", "/toolchain/cupidbuild_iso_capture.cc", False),
        ("cupidbuild_iso_image", "/toolchain/cupidbuild_iso_image.cc", False),
        ("cupidbuild_iso_publication", "/toolchain/cupidbuild_iso_publication.cc", False),
    )
    disk_foundation_sources = (
        ("fat16_stage", "/toolchain/fat16_stage.cc", False),
        ("fat16_names", "/toolchain/fat16_names.cc", False),
        ("disk_image", "/toolchain/disk_image.cc", False),
    )
    source_owner_sources = (
        ("cupidbuild_source_path", "/toolchain/cupidbuild_source_path.cc", False),
        ("cupidbuild_source_file", "/toolchain/cupidbuild_source_file.cc", False),
        ("cupidbuild_source_stage", "/toolchain/cupidbuild_source_stage.cc", False),
        ("cupidbuild_disk_integer", "/toolchain/cupidbuild_disk_integer.cc", False),
        ("cupidbuild_disk_options", "/toolchain/cupidbuild_disk_options.cc", False),
        ("cupidbuild_disk_input_discovery", "/toolchain/cupidbuild_disk_input_discovery.cc", False),
        ("path_encoding", "/toolchain/path_encoding.cc", False),
    )
    candidate_toolchain_sources = (
        iso_publication_toolchain_sources + disk_foundation_sources + source_owner_sources
    )
    iso_publication_toolchain_links = expected_toolchain_links + (
        (
            "cupidbuild",
            (
                "start",
                "cupidbuild_main",
                "cupidbuild",
                "cupidbuild_host",
                "ctool_host",
                "ctool",
                "elf32",
                "seed_manifest",
                "seed_release",
                "contract_parse_internal",
                "cupidbuild_artifacts",
                "artifact_size_policy",
                "user_syscall_abi",
                "cupidbuild_user_abi",
                "iso_fixture_bundle",
                "cupidbuild_iso",
                "cupidbuild_iso_capture",
                "cupidbuild_iso_image",
                "cupidbuild_iso_publication",
                "runtime",
            ),
        ),
    )
    iso_publication_cupidbuild_link = iso_publication_toolchain_links[-1][1]
    disk_foundation_cupidbuild_link = (*iso_publication_cupidbuild_link[:-1],
        "fat16_stage", "fat16_names", "disk_image", "runtime")
    candidate_toolchain_links = expected_toolchain_links + (
        (
            "cupidbuild",
            (*disk_foundation_cupidbuild_link[:-1],
             "cupidbuild_source_path", "cupidbuild_source_file", "cupidbuild_source_stage",
             "cupidbuild_disk_integer", "cupidbuild_disk_options", "cupidbuild_disk_input_discovery",
             "path_encoding", "runtime"),
        ),
    )

    _validate_driver(driver_source, test_source)
    source = python_ast.SourceText(bootstrap_source)
    expected_behavior_matrix = behavior.validate(
        root, bootstrap_tree, source, candidate_toolchain_links,
    )

    required_bootstrap_helper_fragments = (
        "def freeze_source_inputs(",
        "destination = snapshot_root / name",
        "if frozen_data != data:",
        "def require_source_closures(",
        "require_frozen_source_snapshot(source_inputs, plan)",
        "live_source_root, plan, source_inputs.inventory",
        "def require_live_seed_inputs(",
        "manifest_bytes != captured.manifest_bytes",
        "live_bytes != expected_bytes",
    )
    missing_bootstrap_fragments = [
        f"helper: {fragment}"
        for fragment in required_bootstrap_helper_fragments
        if bootstrap_source.count(fragment) != 1
    ]

    bootstrap_parents = {
        child: parent
        for parent in ast.walk(bootstrap_tree)
        for child in ast.iter_child_nodes(parent)
    }

    def is_live_module_node(node: ast.AST) -> bool:
        current = node
        while current is not bootstrap_tree and current in bootstrap_parents:
            parent = bootstrap_parents[current]
            if isinstance(
                parent,
                (
                    ast.FunctionDef,
                    ast.AsyncFunctionDef,
                    ast.Lambda,
                    ast.ClassDef,
                ),
            ):
                return False
            current = parent
        return not python_ast.is_statically_dead(
            node, bootstrap_tree, bootstrap_parents
        )

    # Every constant below belongs to the same parsed module.
    live_nodes = [
        node for node in ast.walk(bootstrap_tree)
        if isinstance(node, (ast.Name, ast.Assign, ast.AnnAssign)) and is_live_module_node(node)
    ]

    def bootstrap_assignment(
        name: str, evaluating: frozenset[str] = frozenset()
    ) -> object | None:
        if name in evaluating:
            return None
        writes = [
            node
            for node in live_nodes
            if isinstance(node, ast.Name)
            and isinstance(node.ctx, ast.Store)
            and node.id == name
        ]
        matches = [
            node.value
            for node in live_nodes
            if isinstance(node, (ast.Assign, ast.AnnAssign))
            and (
                isinstance(node, ast.AnnAssign)
                and isinstance(node.target, ast.Name)
                and node.target.id == name
                and node.value is not None
                or isinstance(node, ast.Assign)
                and len(node.targets) == 1
                and isinstance(node.targets[0], ast.Name)
                and node.targets[0].id == name
            )
        ]
        if len(writes) != 1 or len(matches) != 1:
            return None
        value = matches[0]

        def static_value(expression: ast.expr) -> object:
            try:
                return ast.literal_eval(expression)
            except (TypeError, ValueError):
                pass
            if isinstance(expression, ast.Name):
                return bootstrap_assignment(
                    expression.id, evaluating | {name}
                )
            if isinstance(expression, ast.Tuple):
                members = []
                for member in expression.elts:
                    if isinstance(member, ast.Starred):
                        expanded = static_value(member.value)
                        if not isinstance(expanded, tuple):
                            raise ValueError("bootstrap expansion is not a tuple")
                        members.extend(expanded)
                    else:
                        members.append(static_value(member))
                return tuple(members)
            if (
                isinstance(expression, ast.Subscript)
                and isinstance(expression.slice, ast.Slice)
                and expression.slice.lower is None
                and expression.slice.step is None
                and expression.slice.upper is not None
                and ast.dump(expression.slice.upper, include_attributes=False)
                == ast.dump(ast.parse("-1", mode="eval").body,
                            include_attributes=False)
            ):
                sequence = static_value(expression.value)
                if isinstance(sequence, tuple):
                    return sequence[:-1]
            raise ValueError("bootstrap constant expression is not supported")

        try:
            if (
                isinstance(value, ast.Call)
                and isinstance(value.func, ast.Name)
                and value.func.id == "frozenset"
                and len(value.args) == 1
                and not value.keywords
            ):
                return frozenset(ast.literal_eval(value.args[0]))
            return static_value(value)
        except (TypeError, ValueError):
            return None

    if bootstrap_assignment("BOOTSTRAP_PUBLICATION_NAMES") != (
        "stage-two",
        "stage-three",
        "stage-four",
        "behavior",
        "bootstrap-report.json",
    ):
        missing_bootstrap_fragments.append(
            "publication must carry stages two through four"
        )
    iso_publication_sources = tuple(
        iso_publication_toolchain_sources[-14:-4]
    ) + (("iso_fixture_bundle", "/toolchain/iso_fixture_bundle.cc", False),) + tuple(
        iso_publication_toolchain_sources[-4:]
    )
    if (
        bootstrap_assignment("ISO_PUBLICATION_SOURCES") != iso_publication_sources
        or bootstrap_assignment("DISK_FOUNDATION_SOURCES") != disk_foundation_sources
        or bootstrap_assignment("CANDIDATE_SOURCES")
        != iso_publication_sources + disk_foundation_sources + source_owner_sources
        or bootstrap_assignment("SOURCE_OWNER_SOURCES") != source_owner_sources
        or bootstrap_assignment("PROMOTED_SOURCES") != iso_publication_sources + disk_foundation_sources
    ):
        missing_bootstrap_fragments.append(
            "candidate source constants must match the audited inventory"
        )
    if (
        bootstrap_assignment("ISO_PUBLICATION_CUPIDBUILD_LINK")
        != iso_publication_cupidbuild_link
        or bootstrap_assignment("CANDIDATE_CUPIDBUILD_LINK")
        != (candidate_toolchain_links[-1][1])
        or bootstrap_assignment("PROMOTED_CUPIDBUILD_LINK") != disk_foundation_cupidbuild_link
    ):
        missing_bootstrap_fragments.append(
            "CupidBuild link constants must match the audited plan"
        )
    if bootstrap_assignment("ISO_BUNDLE_CUPIDBUILD_LINK") != (
        *iso_publication_cupidbuild_link[:-6], "runtime"
    ):
        missing_bootstrap_fragments.append(
            "earlier bundle CupidBuild link constants must match the audited plan"
        )
    if bootstrap_assignment("WINDOWS_COMPILE_DEFINES") != frozenset(
        {
            "ctool_host",
            "cupidasm_main",
            "cupidc_main",
            "cupiddis_main",
            "cupidld_main",
            "cupidobj_main",
            "cupidbuild",
            "cupidbuild_host",
            "publication_runtime",
        }
    ):
        missing_bootstrap_fragments.append(
            "native Windows compile definitions must cover every driver"
        )
    if "WINDOWS_LINKS" in bootstrap_source:
        missing_bootstrap_fragments.append(
            "native Windows links must come from the verified Linux plan"
        )
    _check_bootstrap_stages(bootstrap_tree, source, missing_bootstrap_fragments)
    publication_input_count = publication.validate(
        root, bootstrap_tree, publication_inputs, missing_bootstrap_fragments
    )
    return {
        "status": "pass",
        "platform": "i386-linux",
        "tool_c_sources": len(candidate_toolchain_sources),
        "compiler_c_sources": len(expected_compiler_sources),
        "strict_c_sources": sum(
            1 for _name, _path, gnu in candidate_toolchain_sources if not gnu
        ),
        "gnu_c_sources": sum(
            1 for _name, _path, gnu in candidate_toolchain_sources if gnu
        ),
        "include_roots": [
            {
                "path": "/toolchain",
                "forms": ["quoted", "angle"],
            },
            {
                "path": "/toolchain/hosted/i386-linux/include",
                "forms": ["angle"],
            },
        ],
        "link_objects": [
            {"tool": name, "objects": len(objects)}
            for name, objects in candidate_toolchain_links
        ],
        "tool_images": len(candidate_toolchain_links),
        "producer_tools": ["cupidc", "cupidasm", "cupidld"],
        "executed_tools": [
            name for name, _objects in candidate_toolchain_links
        ],
        "compared_c_objects": len(candidate_toolchain_sources),
        "compared_startup_objects": 1,
        "compared_tool_images": len(candidate_toolchain_links),
        "help_cases": expected_behavior_matrix["help_cases"],
        "success_behavior_cases": expected_behavior_matrix["success_cases"],
        "failure_behavior_cases": expected_behavior_matrix["failure_cases"],
        "windows_help_cases": 7,
        "windows_success_behavior_cases": 60,
        "windows_failure_behavior_cases": 54,
        "user_abi_behavior_inputs": 6,
        "user_abi_behavior_sha256": source_features.source_digest(root / "tools/bootstrap_user_abi.py"),
        "user_abi_success_cases": 11,
        "user_abi_failure_cases": 11,
        "contract_manifest_inputs": publication_input_count,
        "sdk_contract_generation_owner": "CupidBuild",
        "sdk_publication_staging_owner": "CupidBuild",
        "sdk_author_request_owner": "CupidBuild",
        "sdk_linux_author_execution_owner": "CupidBuild",
        "sdk_windows_author_execution_owner": "CupidBuild",
        "sdk_checked_comparison_owner": "CupidBuild",
        "source_head_capabilities": [
            "cupid.cupidbuild_native_user_abi",
            "cupid.cupidbuild_checked_cupidc_runner",
            "cupid.cupidbuild_checked_cupidobj_runner",
            "cupid.cupidbuild_guarded_object_transaction",
            "cupid.cupidbuild_guarded_raw_transaction",
            "cupid.cupidbuild_typed_jpeg_transaction",
            "cupid.cupidbuild_typed_ksyms_transaction",
            "cupid.cupidbuild_typed_profile_transaction",
            "cupiddis.candidate_image_certification",
            "cupiddis.elf32_code_anchors",
            "cupidld.pe32_fixed_image",
            "cupidld.pe32_imports",
            "cupid.windows_cupidasm",
            "cupid.windows_cupidc",
            "cupid.windows_cupiddis",
            "cupid.windows_cupidld",
            "cupid.windows_cupidobj",
            "cupid.windows_runtime_contract",
            "cupid.windows_runtime_probe",
        ],
        "stages": [
            "generation-one",
            "stage-two",
            "stage-three",
            "stage-four",
        ],
        "checked_seed_source_root": "private-captured",
        "checked_seed_source_boundary_checks": 5,
        "checked_seed_publication": "complete-bundle",
    }


def _validate_driver(driver_source: str, test_source: str) -> None:
    required_driver_fragments = (
        "[--include-angle PATH]",
        "[-include FILE]",
        'if (strcmp(argument, "--include-angle") == 0)',
        "cli->include_forms[cli->include_count] = CTOOL_C_PP_INCLUDE_ANGLE;",
        '"-include", &value);',
        "context->include_roots[index].forms = context->include_forms[index];",
        "pp_request.forced_includes = context->forced_includes;",
        "pp_request.forced_include_count = context->forced_include_count;",
        "cupidc: --root requires logical include paths",
        "cupidc: --root requires logical forced include paths",
    )
    missing_driver_fragments = [
        fragment
        for fragment in required_driver_fragments
        if driver_source.count(fragment) != 1
    ]
    if missing_driver_fragments:
        raise AuditError(
            "Cupid Toolchain fixed-point driver does not retain its exact "
            f"include contract: {missing_driver_fragments!r}"
        )
    if (
        driver_source.count(
            "CTOOL_C_PP_INCLUDE_QUOTED | CTOOL_C_PP_INCLUDE_ANGLE"
        )
        != 1
    ):
        raise AuditError(
            "Cupid Toolchain fixed-point driver does not retain one "
            "quoted-and-angle -I form"
        )

    required_test_fragments = (
        "with ThreadPoolExecutor(max_workers=min(8, os.cpu_count() or 1)) as executor:",
        'producers["cupidc"], arguments, timeout=900',
        "assembled = self.run_cupid_linux_tool(\n"
        '                    producers["cupidasm"],',
        "linked_stage = self.run_cupid_linux_tool(\n"
        '                        producers["cupidld"],',
        "stage_two_objects, stage_two_tools = build_stage(\n"
        '                generation_one_producers, "stage-two"\n'
        "            )",
        "stage_three_objects, stage_three_tools = build_stage(\n"
        '                stage_two_producers, "stage-three"\n'
        "            )",
        'stage_producers["stage-three"][producer_name],',
        "stage_three_objects[name].read_bytes(),\n"
        "                    stage_two_objects[name].read_bytes(),",
        'stage_three_objects["start"].read_bytes(),\n'
        '                stage_two_objects["start"].read_bytes(),',
        "stage_two_tools[tool_name].read_bytes(),\n"
        "                    generation_one_tool.read_bytes(),",
        "stage_three_tools[tool_name].read_bytes(),\n"
        "                    stage_two_tools[tool_name].read_bytes(),",
        "def run_stage_pair(",
        "stage_two_run = self.run_cupid_linux_tool(\n"
        "                    stage_two_tools[tool_name],",
        "stage_three_run = self.run_cupid_linux_tool(\n"
        "                    stage_three_tools[tool_name],",
        "stage_three_run.returncode,\n                    stage_two_run.returncode,",
        "stage_three_run.stdout,\n                    stage_two_run.stdout,",
        "stage_three_run.stderr,\n                    stage_two_run.stderr,",
        "for tool_name in generation_one_tools:\n"
        "                stage_two_help, _stage_three_help = run_stage_pair(\n"
        '                    tool_name, ["--help"]\n'
        "                )",
        "stage_three_valid.read_bytes(),\n"
        "                stage_two_valid.read_bytes(),",
        "stage_three_invalid_run.stderr,\n"
        "                stage_two_invalid_run.stderr,",
        "stage_three_failure.read_bytes(), failure_sentinel",
        "stage_two_assembly, _stage_three_assembly = run_stage_pair(",
        "stage_two_report, _stage_three_report = run_stage_pair(",
        "stage_two_nm, _stage_three_nm = run_stage_pair(",
        "stage_two_wrap, _stage_three_wrap = run_stage_pair(",
        "stage_two_text_wrap, _stage_three_text_wrap = run_stage_pair(",
        "stage_two_flat_run, _stage_three_flat_run = run_stage_pair(",
        "stage_two_ksyms_run, _stage_three_ksyms_run = run_stage_pair(",
        "invalid_ksyms_run, _invalid_ksyms_stage_three = run_stage_pair(",
        '"address is outside i386", invalid_ksyms_run.stderr',
        "stage_two_link, _stage_three_link = run_stage_pair(",
        "stage_two_script_link, _stage_three_script_link = run_stage_pair(",
        "invalid_asm_run, _invalid_asm_stage_three = run_stage_pair(",
        '"unknown Cupid ASM instruction mnemonic",\n'
        "                invalid_asm_run.stderr,",
        "missing_dis_run, _missing_dis_stage_three = run_stage_pair(",
        '"cupiddis: cannot load ", missing_dis_run.stderr',
        "malformed_dis_run, _malformed_dis_stage_three = run_stage_pair(",
        "malformed_link_run, _malformed_link_stage_three = run_stage_pair(",
        "missing_obj_run, _missing_obj_stage_three = run_stage_pair(",
        '"cupidobj: cannot load ", missing_obj_run.stderr',
    )
    missing_test_fragments = [
        fragment
        for fragment in required_test_fragments
        if test_source.count(fragment) != 1
    ]
    if missing_test_fragments:
        raise AuditError(
            "Cupid Toolchain fixed-point staged comparison differs: "
            f"{missing_test_fragments!r}"
        )


def _check_bootstrap_stages(
    bootstrap_tree: ast.Module,
    source: python_ast.SourceText,
    missing_bootstrap_fragments: list[str],
) -> None:
    fixed_point_functions = {
        name: [
            statement
            for statement in bootstrap_tree.body
            if isinstance(statement, (ast.FunctionDef, ast.AsyncFunctionDef))
            and statement.name == name
        ]
        for name in (
            "_bootstrap_from_frozen_seed",
            "_bootstrap_windows_from_frozen_seed",
        )
    }
    if any(
        len(functions) != 1 for functions in fixed_point_functions.values()
    ):
        missing_bootstrap_fragments.append(
            "the Linux and Windows fixed-point drivers must each be unique"
        )
        linux_bootstrap_function = None
        windows_bootstrap_function = None
        linux_bootstrap_source = ""
        windows_bootstrap_source = ""
    else:
        linux_bootstrap_function = fixed_point_functions[
            "_bootstrap_from_frozen_seed"
        ][0]
        windows_bootstrap_function = fixed_point_functions[
            "_bootstrap_windows_from_frozen_seed"
        ][0]
        linux_bootstrap_source = source.segment(linux_bootstrap_function) or ""
        windows_bootstrap_source = source.segment(windows_bootstrap_function) or ""

    live = python_ast.LiveFunctions()

    def has_exact_live_expression_assignment(
        function: ast.FunctionDef | ast.AsyncFunctionDef | None,
        target_name: str,
        expression_source: str,
    ) -> bool:
        values = live.assignment_values(function, target_name)
        expected = ast.parse(expression_source, mode="eval").body
        return (
            len(live.writes(function, target_name)) == 1
            and len(values) == 1
            and ast.dump(values[0], include_attributes=False)
            == ast.dump(expected, include_attributes=False)
        )

    def calls_use_named_argument(
        function: ast.FunctionDef | ast.AsyncFunctionDef | None,
        function_name: str,
        argument_index: int,
        argument_name: str,
        expected_count: int,
    ) -> bool:
        calls = live.calls(function, function_name)
        return len(calls) == expected_count and all(
            len(call.args) > argument_index
            and isinstance(call.args[argument_index], ast.Name)
            and call.args[argument_index].id == argument_name
            for call in calls
        )

    if not has_exact_live_expression_assignment(
        linux_bootstrap_function,
        "plan",
        "_checkout_build_plan(checked_plan, include_sdk_verifier=include_sdk_verifier)",
    ):
        missing_bootstrap_fragments.append(
            "Linux driver: one live candidate-plan assignment"
        )
    if not calls_use_named_argument(
        linux_bootstrap_function,
        "freeze_source_inputs",
        1,
        "plan",
        1,
    ) or not calls_use_named_argument(
        linux_bootstrap_function,
        "_build_stage",
        4,
        "plan",
        3,
    ):
        missing_bootstrap_fragments.append(
            "Linux driver: candidate plan must reach freezing and all stages"
        )
    if not has_exact_live_expression_assignment(
        windows_bootstrap_function,
        "linux_plan",
        "_checkout_build_plan(checked_linux_plan, include_sdk_verifier=include_sdk_verifier)",
    ) or not has_exact_live_expression_assignment(
        windows_bootstrap_function,
        "native_plan",
        "_windows_build_plan(linux_plan, utf8=True, long_paths=windows_long_paths, user_link_aliases=windows_user_link_aliases, observer_workers=True)",
    ):
        missing_bootstrap_fragments.append(
            "Windows driver: one live candidate and native plan chain"
        )
    sdk_verifier_guard = ast.dump(ast.parse(
        "if include_sdk_verifier and not prepare_stages and release_request is None:\n"
        "    raise BootstrapError('SDK verifier build requires stage preparation or a reviewed release')\n"
    ).body[0], include_attributes=False)

    def sdk_verifier_defaults_to_false(function: ast.FunctionDef | ast.AsyncFunctionDef) -> bool:
        return any(
            arg.arg == "include_sdk_verifier"
            and isinstance(default, ast.Constant)
            and default.value is False
            for arg, default in zip(function.args.kwonlyargs, function.args.kw_defaults)
        )

    for label, driver in (("Linux", linux_bootstrap_function), ("Windows", windows_bootstrap_function)):
        if (
            driver is None
            or not sdk_verifier_defaults_to_false(driver)
            or not any(
                ast.dump(node, include_attributes=False) == sdk_verifier_guard for node in driver.body
            )
        ):
            missing_bootstrap_fragments.append(f"{label} driver: SDK verifier requires preparation or a release")
    if not calls_use_named_argument(
        windows_bootstrap_function,
        "freeze_source_inputs",
        1,
        "linux_plan",
        1,
    ) or not calls_use_named_argument(
        windows_bootstrap_function,
        "_build_windows_stage",
        4,
        "native_plan",
        3,
    ):
        missing_bootstrap_fragments.append(
            "Windows driver: candidate plan must reach freezing and all stages"
        )
    if not all(has_exact_live_expression_assignment(windows_bootstrap_function, role, predecessor)
               for role, predecessor in (("stage_two_producers", "stage_two.tools"),
                                         ("stage_three_producers", "stage_three.tools"))):
        missing_bootstrap_fragments.append(
            "Windows driver: the native scheduler must use each preceding stage's tools"
        )

    candidate_helpers = [
        statement
        for statement in bootstrap_tree.body
        if isinstance(statement, (ast.FunctionDef, ast.AsyncFunctionDef))
        and statement.name == "_candidate_build_plan"
    ]
    if len(candidate_helpers) != 1:
        missing_bootstrap_fragments.append(
            "candidate-plan helper must be unique"
        )
    else:
        candidate_helper = candidate_helpers[0]
        candidate_body = candidate_helper.body
        if (
            candidate_body
            and isinstance(candidate_body[0], ast.Expr)
            and isinstance(candidate_body[0].value, ast.Constant)
            and isinstance(candidate_body[0].value.value, str)
        ):
            candidate_body = candidate_body[1:]
        expected_candidate_body = ast.parse(
            "if type(include_sdk_verifier) is not bool:\n"
            "    raise BootstrapError('SDK verifier selection must be Boolean')\n"
            "raw_sources = _require_list(\n"
            "    checked_plan.get('sources'), 'build_plan.sources'\n"
            ")\n"
            "sources = [\n"
            "    dict(_require_object(source, 'build source'))\n"
            "    for source in raw_sources\n"
            "]\n"
            "sdk_source = {\n"
            "    'name': CUPIDBUILD_SDK_SOURCE_NAME,\n"
            "    'path': CUPIDBUILD_SDK_SOURCE_PATH,\n"
            "    'gnu_extensions': False,\n"
            "}\n"
            "sdk_sources = [\n"
            "    source for source in sources\n"
            "    if source.get('name') == CUPIDBUILD_SDK_SOURCE_NAME\n"
            "    or source.get('path') == CUPIDBUILD_SDK_SOURCE_PATH\n"
            "]\n"
            "if sdk_sources:\n"
            "    if sdk_sources != [sdk_source]:\n"
            "        raise BootstrapError('Linux build plan uses a reserved SDK verifier source')\n"
            "    if _build_plan_sha256(checked_plan) != CUPIDBUILD_SDK_LINUX_PLAN_SHA256:\n"
            "        raise BootstrapError('checked SDK build plan differs')\n"
            "    return deepcopy(checked_plan)\n"
            "sources_by_name = {\n"
            "    str(source.get('name')): source for source in sources\n"
            "}\n"
            "for name, path, gnu_extensions in CANDIDATE_SOURCES:\n"
            "    expected = {\n"
            "        'gnu_extensions': gnu_extensions,\n"
            "        'name': name,\n"
            "        'path': path,\n"
            "    }\n"
            "    actual = sources_by_name.get(name)\n"
            "    if actual is not None and actual != expected:\n"
            "        raise BootstrapError(\n"
            "            'Linux build plan uses the reserved candidate source ' "
            "f'name: {name}'\n"
            "        )\n"
            "    if actual is None:\n"
            "        sources.append(expected)\n"
            "raw_links = _require_object(\n"
            "    checked_plan.get('links'), 'build_plan.links'\n"
            ")\n"
            "if set(raw_links) not in (\n"
            "    set(TOOL_NAMES), set(CANDIDATE_TOOL_NAMES)\n"
            "):\n"
            "    raise BootstrapError('checked build plan tool links differ')\n"
            "links = {\n"
            "    name: [\n"
            "        str(item)\n"
            "        for item in _require_list(\n"
            "            raw_links.get(name), f'build_plan.links.{name}'\n"
            "        )\n"
            "    ]\n"
            "    for name in TOOL_NAMES\n"
            "}\n"
            "if tuple(links['cupidobj']) not in (EXPECTED_LINKS['cupidobj'], CANDIDATE_CUPIDOBJ_LINK):\n"
            "    raise BootstrapError('Linux build plan candidate link differs: cupidobj')\n"
            "links['cupidobj'] = list(CANDIDATE_CUPIDOBJ_LINK)\n"
            "raw_cupidbuild = raw_links.get('cupidbuild')\n"
            "if raw_cupidbuild is None:\n"
            "    links['cupidbuild'] = list(CANDIDATE_CUPIDBUILD_LINK)\n"
            "else:\n"
            "    cupidbuild_link = [\n"
            "        str(item)\n"
            "        for item in _require_list(\n"
            "            raw_cupidbuild, 'build_plan.links.cupidbuild'\n"
            "        )\n"
            "    ]\n"
            "    if tuple(cupidbuild_link) not in (EARLIER_PROMOTED_CUPIDBUILD_LINK, ISO_BUNDLE_CUPIDBUILD_LINK, ISO_PUBLICATION_CUPIDBUILD_LINK, PROMOTED_CUPIDBUILD_LINK, CANDIDATE_CUPIDBUILD_LINK):\n"
            "        raise BootstrapError(\n"
            "            'Linux build plan candidate link differs: cupidbuild'\n"
            "        )\n"
            "    links['cupidbuild'] = list(CANDIDATE_CUPIDBUILD_LINK)\n"
            "if include_sdk_verifier:\n"
            "    sources.append(sdk_source)\n"
            "    links['cupidbuild'].append(CUPIDBUILD_SDK_SOURCE_NAME)\n"
            "candidate = dict(checked_plan)\n"
            "candidate['sources'] = sources\n"
            "candidate['links'] = links\n"
            "return candidate\n"
        ).body
        helper_is_exact = len(candidate_body) == len(
            expected_candidate_body
        ) and all(
            ast.dump(actual, include_attributes=False)
            == ast.dump(expected, include_attributes=False)
            for actual, expected in zip(
                candidate_body, expected_candidate_body
            )
        )
        if not helper_is_exact or not sdk_verifier_defaults_to_false(candidate_helper):
            missing_bootstrap_fragments.append(
                "candidate-plan helper must defensively upgrade or preserve "
                "the audited plan"
            )
    source_input_helpers = [
        node for node in bootstrap_tree.body
        if isinstance(node, ast.FunctionDef) and node.name == "_source_input_paths"
    ]
    expected_table_capture = ast.parse(
        'if logical_path == "/toolchain/fat16_names.cc":\n'
        '    paths.append(source_root / "toolchain/fat16_name_profiles.inc")\n'
    ).body[0]
    table_captures = []
    if len(source_input_helpers) == 1:
        nodes, parents = live.nodes(source_input_helpers[0])
        table_captures = [
            node for node in nodes if isinstance(node, ast.If)
            and ast.dump(node, include_attributes=False)
            == ast.dump(expected_table_capture, include_attributes=False)
            and isinstance(parents.get(node), ast.For)
            and ast.unparse(parents[node].target) == "raw_source"
            and ast.unparse(parents[node].iter) == "raw_sources"
        ]
    if len(table_captures) != 1:
        missing_bootstrap_fragments.append(
            "disk name source must explicitly capture its Unicode table"
        )
    linux_stage_calls = sorted(live.calls(linux_bootstrap_function, "_build_stage"), key=lambda node: node.lineno)
    expected_stage_calls = []
    for stage, producers in (
        ("two", "seed_producers"), ("three", "stage_two_producers"), ("four", "stage_three_producers"),
    ):
        expected_stage_calls.append(ast.parse(
            f'_build_stage(runner, private_source_root, private_source_root / "stage-{stage}", '
            f'{producers}, plan, "stage {stage}")', mode="eval",
        ).body)
    scheduled_seed = ast.parse(
        'if "cupidbuild" in seed_tools:\n'
        '    seed_producers["cupidbuild"] = seed_tools["cupidbuild"]\n'
    ).body[0]
    linux_nodes, _linux_parents = live.nodes(linux_bootstrap_function)
    seed_scheduler_bindings = [
        node for node in linux_nodes if isinstance(node, ast.If)
        and ast.dump(node, include_attributes=False) == ast.dump(scheduled_seed, include_attributes=False)
    ]
    if ([ast.dump(call, include_attributes=False) for call in linux_stage_calls]
            != [ast.dump(call, include_attributes=False) for call in expected_stage_calls]
            or len(seed_scheduler_bindings) != 1
            or seed_scheduler_bindings[0].lineno >= linux_stage_calls[0].lineno
            or not has_exact_live_expression_assignment(linux_bootstrap_function,
                                                        "stage_two_producers", "stage_two.tools")
            or not has_exact_live_expression_assignment(linux_bootstrap_function,
                                                        "stage_three_producers", "stage_three.tools")):
        missing_bootstrap_fragments.append("Linux driver: generation worker and producer stage order differ")

    linux_stage_builder = next((node for node in bootstrap_tree.body
                                if isinstance(node, ast.FunctionDef) and node.name == "_build_stage"), None)
    native_dispatch = live.calls(linux_stage_builder, "_build_native_sdk_generation")
    _nodes, stage_parents = live.nodes(linux_stage_builder)
    dispatch_return = stage_parents.get(native_dispatch[0]) if len(native_dispatch) == 1 else None
    dispatch_guard = stage_parents.get(dispatch_return)
    if (not isinstance(dispatch_return, ast.Return) or not isinstance(dispatch_guard, ast.If)
            or ast.unparse(dispatch_guard.test) != "generation_worker is not None"
            or not has_exact_live_expression_assignment(linux_stage_builder, "generation_worker",
                                                        "_sdk_generation_worker(runner, producers, plan)")):
        missing_bootstrap_fragments.append("Linux driver: native generation dispatch differs")

    required_linux_bootstrap_fragments = (
        "windows_utf8=True,",
        "windows_long_paths=windows_long_paths,",
        'if type(windows_long_paths) is not bool:',
        'if type(windows_user_link_aliases) is not bool:',
        '**({"windows_user_link_aliases": True} if windows_user_link_aliases else {}),',
        "source_inputs = freeze_source_inputs(",
        "private_source_root = source_inputs.root",
        "runner = ToolRunner(private_source_root)",
        "comparisons = (\n"
        "            _compare_stages(stage_three, stage_four, source_names)\n"
        "            if compare_fixed_point\n"
        "            else None\n"
        "        )",
        "behavior_evidence: dict[str, object] = {}",
        "behavior = _run_behavior_checks(\n"
        "            runner,\n"
        "            private_source_root,\n"
        "            private_source_root,\n"
        "            stage_three,\n"
        "            stage_four,",
        "            seed_inputs,\n",
        "            behavior_evidence,\n"
        "            source_root,\n"
        "        )",
        '"behavior_generations": ["stage-three", "stage-four"],',
        '"stage-four": {\n'
        '                    "objects": _artifact_inventory(stage_four.objects),\n'
        '                    "producer_generation": "stage-three",',
        '"status": (\n'
        '                "pass"\n'
        "                if compare_fixed_point\n"
        '                else "pending-fixed-point-author"\n'
        "            ),",
        'windows_runtime = behavior_evidence.get("windows_runtime")',
        'windows_cupiddis = windows_runtime.get("cupiddis")',
        'windows_runtime_contract = windows_runtime.get("runtime_contract")',
        'windows_native_tools = windows_runtime.get("native_tools")',
        ') != {"cupidasm", "cupidc", "cupidld", "cupidobj"}:',
        'for tool_name in ("cupidasm", "cupidc", "cupidld", "cupidobj"):',
        'report_path = private_source_root / "bootstrap-report.json"',
        '"windows_cupiddis": windows_cupiddis["loader"]',
        '"windows_cupidld": windows_native_tools["cupidld"]["loader"]',
        '"windows_cupidasm": windows_native_tools["cupidasm"]',
        '"windows_cupidc": windows_native_tools["cupidc"]["loader"]',
        '"windows_loader": windows_loader,',
        '"windows_cupidobj": windows_native_tools["cupidobj"]',
        '"windows_runtime_contract": (',
        '"windows_runtime": windows_runtime,',
        'publication_root = private_workspace / "publication"',
        "for name in BOOTSTRAP_PUBLICATION_NAMES:",
        "(private_source_root / name).replace(",
        "publish_bootstrap_outputs(publication_root, output_root)",
    )
    missing_bootstrap_fragments.extend(
        f"Linux driver: {fragment}"
        for fragment in required_linux_bootstrap_fragments
        if linux_bootstrap_source.count(fragment) != 1
    )
    required_windows_bootstrap_fragments = (
        'native_plan = _windows_build_plan(linux_plan, utf8=True, long_paths=windows_long_paths,\n        user_link_aliases=windows_user_link_aliases, observer_workers=True)',
        "windows_utf8=True,",
        "windows_long_paths=windows_long_paths,",
        'if type(windows_long_paths) is not bool:',
        'if type(windows_user_link_aliases) is not bool:',
        '**({"windows_user_link_aliases": True} if windows_user_link_aliases else {}),',
        "source_inputs = freeze_source_inputs(",
        "private_source_root = source_inputs.root",
        "runner = ToolRunner(private_source_root)",
        'private_source_root / "stage-two",',
        'private_source_root / "stage-three",',
        'private_source_root / "stage-four",',
        "stage_two = _build_windows_stage(",
        "stage_three = _build_windows_stage(",
        "stage_four = _build_windows_stage(",
        "comparisons = _compare_windows_stages(",
        "behavior = _run_native_windows_behavior_checks(",
        '"behavior_generations": ["stage-three", "stage-four"],',
        '"schema": WINDOWS_REPORT_SCHEMA,',
        'report_path = private_source_root / "bootstrap-report.json"',
        'publication_root = private_workspace / "publication"',
        "for name in BOOTSTRAP_PUBLICATION_NAMES:",
        "(private_source_root / name).replace(",
        "publish_bootstrap_outputs(publication_root, output_root)",
        "stage_two = _build_windows_stage(\n"
        "            runner,\n"
        "            private_source_root,\n"
        '            private_source_root / "stage-two",',
        "stage_three = _build_windows_stage(\n"
        "            runner,\n"
        "            private_source_root,\n"
        '            private_source_root / "stage-three",',
        "stage_four = _build_windows_stage(\n"
        "            runner,\n"
        "            private_source_root,\n"
        '            private_source_root / "stage-four",\n'
        "            stage_three_producers,\n"
        "            native_plan,\n"
        '            "stage four",\n'
        "        )",
        "comparisons = _compare_windows_stages(\n"
        "            stage_three,\n"
        "            stage_four,\n"
        "            c_source_names,\n"
        "            assembly_names,\n"
        "            CANDIDATE_TOOL_NAMES,\n"
        "        )",
        "behavior = _run_native_windows_behavior_checks(\n"
        "            runner,\n"
        "            private_source_root,\n"
        "            stage_three,\n"
        "            stage_four,\n"
        "            native_plan,\n"
        "            seed_inputs,\n"
        "            plan_inputs,\n"
        "            source_root,\n"
        "        )",
        '"stage-four": {\n'
        '                    "objects": _artifact_inventory(stage_four.objects),\n'
        '                    "producer_generation": "native-stage-three",',
    )
    missing_bootstrap_fragments.extend(
        f"Windows driver: {fragment}"
        for fragment in required_windows_bootstrap_fragments
        if windows_bootstrap_source.count(fragment) != 1
    )
    windows_inventory_guard = (
        "if tuple(tool_names) != tuple(expected_tool_names):\n"
        "        raise BootstrapError(\n"
        '            "native Windows stage-three tool inventory differs"\n'
        "        )"
    )
    if source.text.count(windows_inventory_guard) != 1:
        missing_bootstrap_fragments.append(
            "Windows comparator: expected tool inventory guard"
        )

    def named_assignment_values(
        function: ast.FunctionDef | ast.AsyncFunctionDef | None,
        name: str,
    ) -> list[ast.expr]:
        if function is None:
            return []
        values: list[ast.expr] = []
        for node in ast.walk(function):
            if (
                isinstance(node, ast.Assign)
                and len(node.targets) == 1
                and isinstance(node.targets[0], ast.Name)
                and node.targets[0].id == name
            ):
                values.append(node.value)
            elif (
                isinstance(node, ast.AnnAssign)
                and isinstance(node.target, ast.Name)
                and node.target.id == name
                and node.value is not None
            ):
                values.append(node.value)
        return values

    expected_linux_comparison = ast.parse(
        "_compare_stages(stage_three, stage_four, source_names) "
        "if compare_fixed_point else None",
        mode="eval",
    ).body
    linux_comparison_values = named_assignment_values(
        linux_bootstrap_function, "comparisons"
    )
    linux_keyword_defaults = (
        {
            argument.arg: default
            for argument, default in zip(
                linux_bootstrap_function.args.kwonlyargs,
                linux_bootstrap_function.args.kw_defaults,
            )
        }
        if linux_bootstrap_function is not None
        else {}
    )
    if (
        len(linux_comparison_values) != 1
        or ast.dump(linux_comparison_values[0], include_attributes=False)
        != ast.dump(expected_linux_comparison, include_attributes=False)
        or "compare_fixed_point" not in linux_keyword_defaults
        or linux_keyword_defaults["compare_fixed_point"] is not None
    ):
        missing_bootstrap_fragments.append(
            "Linux driver: fixed-point comparison must remain an "
            "explicit internal policy"
        )

    bootstrap_policy_functions = {
        name: [
            statement
            for statement in bootstrap_tree.body
            if isinstance(statement, (ast.FunctionDef, ast.AsyncFunctionDef))
            and statement.name == name
        ]
        for name in (
            "_bootstrap_from_seed_with_policy",
            "bootstrap_from_seed",
            "_bootstrap_for_manifest_author",
        )
    }
    if any(
        len(functions) != 1
        for functions in bootstrap_policy_functions.values()
    ):
        missing_bootstrap_fragments.append(
            "bootstrap policy drivers must each be unique"
        )
    else:
        seed_policy = bootstrap_policy_functions[
            "_bootstrap_from_seed_with_policy"
        ][0]
        public_bootstrap = bootstrap_policy_functions["bootstrap_from_seed"][0]
        author_bootstrap = bootstrap_policy_functions[
            "_bootstrap_for_manifest_author"
        ][0]
        seed_policy_defaults = {
            argument.arg: default
            for argument, default in zip(
                seed_policy.args.kwonlyargs,
                seed_policy.args.kw_defaults,
            )
        }

        def fixed_point_policy_call(
            function: ast.FunctionDef | ast.AsyncFunctionDef,
            callee: str,
        ) -> tuple[bool, ast.expr | None]:
            calls = [
                node
                for node in ast.walk(function)
                if isinstance(node, ast.Call)
                and isinstance(node.func, ast.Name)
                and node.func.id == callee
            ]
            if len(calls) != 1:
                return False, None
            policy_keywords = [
                keyword.value
                for keyword in calls[0].keywords
                if keyword.arg == "compare_fixed_point"
            ]
            return (
                len(policy_keywords) == 1,
                policy_keywords[0] if len(policy_keywords) == 1 else None,
            )

        forwards_policy, forwarded_value = fixed_point_policy_call(
            seed_policy, "_bootstrap_from_frozen_seed"
        )
        public_policy, public_value = fixed_point_policy_call(
            public_bootstrap, "_bootstrap_from_seed_with_policy"
        )
        author_policy, author_value = fixed_point_policy_call(
            author_bootstrap, "_bootstrap_from_seed_with_policy"
        )
        public_argument_names = {
            argument.arg
            for argument in (
                *public_bootstrap.args.posonlyargs,
                *public_bootstrap.args.args,
                *public_bootstrap.args.kwonlyargs,
            )
        }
        if (
            seed_policy_defaults.get("compare_fixed_point", False) is not None
            or not forwards_policy
            or not isinstance(forwarded_value, ast.Name)
            or forwarded_value.id != "compare_fixed_point"
            or "compare_fixed_point" in public_argument_names
            or not public_policy
            or not isinstance(public_value, ast.Constant)
            or public_value.value is not True
            or not author_policy
            or not isinstance(author_value, ast.Constant)
            or author_value.value is not False
        ):
            missing_bootstrap_fragments.append(
                "public bootstrap must finalize while the private author "
                "bootstrap stays pending"
            )

    def source_closure_call_count(
        function: ast.FunctionDef | ast.AsyncFunctionDef | None,
        plan_name: str,
    ) -> int:
        if function is None:
            return 0
        count = 0
        for node in ast.walk(function):
            if not isinstance(node, ast.Call):
                continue
            if not isinstance(node.func, ast.Name):
                continue
            if (
                node.func.id != "require_source_closures"
                or len(node.args) != 3
            ):
                continue
            names = [
                argument.id if isinstance(argument, ast.Name) else None
                for argument in node.args
            ]
            if names == ["source_inputs", "source_root", plan_name]:
                count += 1
        return count

    if source_closure_call_count(linux_bootstrap_function, "plan") != 5:
        missing_bootstrap_fragments.append(
            "Linux driver: five live and frozen closure checks"
        )
    if (
        source_closure_call_count(windows_bootstrap_function, "linux_plan")
        != 5
    ):
        missing_bootstrap_fragments.append(
            "Windows driver: five live and frozen closure checks"
        )

    def live_seed_call_count(
        function: ast.FunctionDef | ast.AsyncFunctionDef | None,
        expected_names: list[str],
    ) -> int:
        if function is None:
            return 0
        return sum(
            1
            for node in ast.walk(function)
            if isinstance(node, ast.Call)
            and isinstance(node.func, ast.Name)
            and node.func.id == "require_live_seed_inputs"
            and [
                argument.id if isinstance(argument, ast.Name) else None
                for argument in node.args
            ]
            == expected_names
        )

    if live_seed_call_count(linux_bootstrap_function, ["seed_inputs"]) != 5:
        missing_bootstrap_fragments.append(
            "Linux driver: five live seed cohort checks"
        )
    if (
        live_seed_call_count(
            windows_bootstrap_function, ["seed_inputs", "plan_inputs"]
        )
        != 5
    ):
        missing_bootstrap_fragments.append(
            "Windows driver: five live execution and plan seed checks"
        )

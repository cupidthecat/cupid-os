## @file build_graph_publication.py
#  @brief Check the toolchain inputs and the SDK publication protocol.
"""Audit the captured sources, stage comparisons and manifest author."""

from __future__ import annotations

import ast
import re
from pathlib import Path

if __package__:
    from tools.build_graph_ast import LiveFunctions, is_statically_dead
    from tools.build_graph_features import AuditError, normalize_c_preprocessing_tokens
    from tools.build_graph_pe32 import active_c_source
else:
    from build_graph_ast import LiveFunctions, is_statically_dead
    from build_graph_features import AuditError, normalize_c_preprocessing_tokens
    from build_graph_pe32 import active_c_source


_WORKER = "toolchain/hosted/sdk_stage_link.cc"


def _assignment(tree: ast.Module, name: str) -> ast.expr:
    matches = [
        statement.value for statement in tree.body
        if isinstance(statement, ast.Assign) and len(statement.targets) == 1
        and isinstance(statement.targets[0], ast.Name) and statement.targets[0].id == name
    ]
    if len(matches) != 1:
        raise AuditError(f"Cupid Toolchain SDK contract requires one {name} assignment")
    return matches[0]


def _literal(tree: ast.Module, name: str) -> object:
    try:
        return ast.literal_eval(_assignment(tree, name))
    except (TypeError, ValueError) as exc:
        raise AuditError(f"Cupid Toolchain SDK contract requires a literal {name}") from exc


def _check_table(source: str, name: str, rows: list[str]) -> None:
    matches = re.findall(rf"\b{name}\s*\[\s*\]\s*=\s*\{{(.*?)\}}\s*;", source, re.S)
    if len(matches) != 1:
        raise AuditError(f"Cupid Toolchain SDK contract requires one {name} table")
    actual = normalize_c_preprocessing_tokens(matches[0], _WORKER, 1)
    expected = normalize_c_preprocessing_tokens(",".join(rows), _WORKER, 1)
    if actual not in (expected, (*expected, ",")):
        raise AuditError(f"Cupid Toolchain SDK contract differs in {name}")


def _validate_worker(root: Path, tree: ast.Module) -> tuple[str, ...]:
    """Compare both worker tables with the publisher without executing it."""
    plans = _assignment(tree, "CONTRACT_PLANS")
    if (
        not isinstance(plans, ast.Tuple) or not plans.elts
        or _literal(tree, "SDK_STAGE_LINK_SOURCE") != _WORKER
        or _literal(tree, "ORDINARY_COMPILE_TIMEOUT") != 900
    ):
        raise AuditError("Cupid Toolchain SDK contract settings differ")
    modules = _literal(tree, "CONTRACT_MODULES")
    headers = _literal(tree, "CONTRACT_MODULE_HEADERS")
    if modules != {
        "cupiddis-images": "toolchain/tests/cupiddis/images_contract.cc",
        "cupiddis-raw": "toolchain/tests/cupiddis/raw_contract.cc",
        "cupidc-object-aggregates": "toolchain/tests/cupidc_object/aggregates.cc",
        "cupidc-object-attributes": "toolchain/tests/cupidc_object/attributes.cc",
        "cupidc-object-automatic": "toolchain/tests/cupidc_object/automatic.cc",
        "cupidc-object-bit-fields": "toolchain/tests/cupidc_object/bit_fields.cc",
        "cupidc-object-bridges": "toolchain/tests/cupidc_object/bridges.cc",
        "cupidc-object-control": "toolchain/tests/cupidc_object/control.cc",
        "cupidc-object-conversions": "toolchain/tests/cupidc_object/conversions.cc",
        "cupidc-object-declarations": "toolchain/tests/cupidc_object/declarations.cc",
        "cupidc-object-descriptors": "toolchain/tests/cupidc_object/descriptors.cc",
        "cupidc-object-entry": "toolchain/tests/cupidc_object/entry.cc",
        "cupidc-object-execution": "toolchain/tests/cupidc_object/execution.cc",
        "cupidc-object-extended": "toolchain/tests/cupidc_object/extended.cc",
        "cupidc-object-file-fabs": "toolchain/tests/cupidc_object/file_fabs.cc",
        "cupidc-object-file-math": "toolchain/tests/cupidc_object/file_math.cc",
        "cupidc-object-floating-math": "toolchain/tests/cupidc_object/floating_math.cc",
        "cupidc-object-hosted": "toolchain/tests/cupidc_object/hosted.cc",
        "cupidc-object-inline-asm": "toolchain/tests/cupidc_object/inline_asm.cc",
        "cupidc-object-integer": "toolchain/tests/cupidc_object/integer.cc",
        "cupidc-object-literals": "toolchain/tests/cupidc_object/literals.cc",
        "cupidc-object-narrow": "toolchain/tests/cupidc_object/narrow.cc",
        "cupidc-object-pointers": "toolchain/tests/cupidc_object/pointers.cc",
        "cupidc-object-ports": "toolchain/tests/cupidc_object/ports.cc",
        "cupidc-object-powers": "toolchain/tests/cupidc_object/powers.cc",
        "cupidc-object-returns": "toolchain/tests/cupidc_object/returns.cc",
        "cupidc-object-scalars": "toolchain/tests/cupidc_object/scalars.cc",
        "cupidc-object-simd": "toolchain/tests/cupidc_object/simd.cc",
        "cupidc-object-static-checks": "toolchain/tests/cupidc_object/static_checks.cc",
        "cupidc-object-static-data": "toolchain/tests/cupidc_object/static_data.cc",
        "cupidc-object-support": "toolchain/tests/cupidc_object/support.cc",
        "cupidc-object-transcendentals": "toolchain/tests/cupidc_object/transcendentals.cc",
        "cupidc-object-transport": "toolchain/tests/cupidc_object/transport.cc",
        "cupidc-object-wide-calls": "toolchain/tests/cupidc_object/wide_calls.cc",
        "cupidc-object-wide-ops": "toolchain/tests/cupidc_object/wide_ops.cc",
        "cupidc-object-wide-values": "toolchain/tests/cupidc_object/wide_values.cc",
    } or headers != (
        "toolchain/tests/cupiddis/contract.h",
        "toolchain/tests/cupidc_object/contract.h",
        "toolchain/tests/cupidc_object/floating.h",
        "toolchain/tests/cupidc_object/machine.h",
        "toolchain/tests/cupidc_object/modes.h",
        "toolchain/tests/cupidc_object/symbolic.h",
        "toolchain/tests/cupidc_object/validation.h",
    ):
        raise AuditError("Cupid Toolchain SDK contract modules differ")
    compiles = ['{"as_elf", "/kernel/lang/as_elf.cc", "/kernel/lang", 360000u, 0}']
    links = []
    sources = []
    for plan in plans.elts:
        if (
            not isinstance(plan, ast.Call)
            or not isinstance(plan.func, ast.Name) or plan.func.id != "ContractPlan"
            or len(plan.args) != 3
        ):
            raise AuditError("Cupid Toolchain SDK contract plan shape differs")
        try:
            role, source, objects = map(ast.literal_eval, plan.args)
            options = {kw.arg: ast.literal_eval(kw.value) for kw in plan.keywords}
        except (TypeError, ValueError) as exc:
            raise AuditError("Cupid Toolchain SDK contract plan must use literals") from exc
        if (
            not isinstance(role, str) or not isinstance(source, str)
            or not isinstance(objects, tuple) or not all(isinstance(obj, str) for obj in objects)
            or objects[:2] != ("start", "contract") or objects[-1:] != ("runtime",)
            or len(options) != len(plan.keywords)
        ):
            raise AuditError("Cupid Toolchain SDK contract links differ")
        # ADR 0282 gives the object test an exclusive slot and twice the budget.
        heavy = role == "cupidc-object"
        if options != ({"compile_timeout": 1800, "exclusive_compile": True} if heavy else {}):
            raise AuditError(f"Cupid Toolchain SDK contract admission differs for {role}")
        include = '"/toolchain/tests"' if role == "x86" else (
            '"/kernel/lang"' if role == "cupidasm-kernel-elf" else "NULL"
        )
        timeout = 1800000 if heavy else 900000
        compiles.append(f'{{"{role}", "/{source}", {include}, {timeout}u, 0}}')
        attached = tuple(obj for obj in objects if obj in modules)
        if attached != tuple(name for name in modules if name.startswith(role + "-")):
            raise AuditError("Cupid Toolchain SDK contract module links differ")
        dependencies = ", ".join(
            f'"{obj}-contract.o"' if obj in modules else f'"{obj}.o"'
            for obj in objects[2:-1]
        )
        links.append(f'{{"{role}", "{role}-contract.elf", {{{dependencies}}}}}')
        sources.append(source)

    for role, source in modules.items():
        compiles.append(f'{{"{role}", "/{source}", NULL, 900000u, 0}}')
    sources.extend(modules.values())
    sources.extend(headers)
    compiles.append(
        '{"runtime", "/toolchain/tests/hosted_i386_runtime_contract.cc", NULL, 360000u, SDK_COMPILE_GNU}'
    )
    links.append('{"runtime", "cupidc-runtime-contract.elf", {NULL}}')
    try:
        worker = active_c_source((root / _WORKER).read_text(encoding="utf-8"))
    except OSError as exc:
        raise AuditError("Cupid Toolchain SDK contract worker is unavailable") from exc
    _check_table(worker, "sdk_contract_compiles", compiles)
    _check_table(worker, "sdk_contract_links", links)
    return tuple(sources)


def validate(
    root: Path,
    bootstrap_tree: ast.Module,
    expected_inputs: tuple[str, ...],
    missing_bootstrap_fragments: list[str],
) -> int:
    """Return the size of the checked publication input set."""
    publisher = root / "tools/cupidc_toolchain_contracts.py"
    try:
        contract_publisher_source = publisher.read_text(encoding="utf-8")
        contract_publisher_tree = ast.parse(contract_publisher_source, filename=str(publisher))
    except (OSError, SyntaxError) as exc:
        raise AuditError("Cupid Toolchain fixed-point contract is unavailable") from exc

    source_input_functions = [
        statement
        for statement in bootstrap_tree.body
        if isinstance(statement, (ast.FunctionDef, ast.AsyncFunctionDef))
        and statement.name == "_source_input_paths"
    ]
    source_input_strings = (
        [
            node.value
            for node in ast.walk(source_input_functions[0])
            if isinstance(node, ast.Constant) and isinstance(node.value, str)
        ]
        if len(source_input_functions) == 1
        else []
    )
    required_windows_source_inputs = (
        "toolchain/hosted/i386-windows/cupidbuild_start.asm",
        "toolchain/hosted/i386-windows/final_path_start.asm",
        "toolchain/hosted/i386-windows/observer_thread.asm",
        "toolchain/hosted/i386-windows/publication_runtime.cc",
        "toolchain/hosted/i386-windows/publication_start.asm",
        "toolchain/hosted/i386-windows/runtime.cc",
        "toolchain/hosted/i386-windows/start.asm",
        "toolchain/hosted/i386-windows/tool_start.asm",
        "toolchain/hosted/i386-windows/utf8_tool_start.asm",
        "toolchain/hosted/i386-windows/utf8_publication_start.asm",
        "toolchain/hosted/i386-windows/utf8_long_path_start.asm",
        "toolchain/hosted/i386-windows/utf8_cupidbuild_start.asm",
        "toolchain/hosted/i386-windows/windows_utf8.cc",
        "toolchain/path_encoding.cc",
        "toolchain/tests/hosted_i386_windows_contract.cc",
        "toolchain/tests/hosted_i386_windows_runtime_contract.cc",
    )
    required_windows_publisher_inputs = (
        "toolchain/hosted/i386-linux/include/windows.h",
        *required_windows_source_inputs,
    )
    required_contract_control_inputs = (
        "tools/__init__.py",
        "tools/bootstrap_stage_release.py",
        "tools/bootstrap_user_abi.py",
        "tools/seed_release_identity.py",
        "toolchain/Makefile",
        "toolchain/contract_parse_internal.cc",
        "toolchain/contract_parse_internal.h",
        "toolchain/tests/toolchain_manifest_contract.cc",
        "tools/bootstrap_toolchain.py",
        "tools/cupidc_toolchain_contracts.py",
        "tools/user_syscall_abi.py",
    )
    required_user_abi_inputs = (
        "kernel/core/types.h",
        "kernel/core/syscall.h",
        "kernel/core/syscall.cc",
        "kernel/fs/vfs.h",
        "kernel/network/socket.h",
        "user/cupid.h",
    )
    windows_source_inputs_are_exact = all(
        source_input_strings.count(path) == 1
        for path in (*required_windows_source_inputs,
                     "toolchain/cupidbuild_sdk_generation_windows.inc",
                     "toolchain/hosted/i386-windows/generation_clock.asm")
    )
    publisher_input_functions = [
        statement
        for statement in contract_publisher_tree.body
        if isinstance(statement, (ast.FunctionDef, ast.AsyncFunctionDef))
        and statement.name == "_contract_input_paths"
    ]
    expected_publication_path_source = """
paths = {root / plan.source for plan in CONTRACT_PLANS}
paths.update(root / path for path in CONTRACT_MODULES.values())
paths.update(root / path for path in CONTRACT_MODULE_HEADERS)
paths.update(root / path for path in CONTRACT_CONTROL_INPUTS)
if include_sdk_link_worker:
    paths.add(root / SDK_STAGE_LINK_SOURCE)
paths.update(root / path for path in WINDOWS_RUNTIME_INPUTS)
paths.update(root / path for path in USER_SYSCALL_ABI_INPUTS)
paths.add(root / "toolchain/tests/hosted_i386_runtime_contract.cc")
paths.add(root / "kernel/lang/as_elf.cc")
paths.add(root / "kernel/lang/as_elf.h")
paths.add(root / "toolchain/x86.cc")
paths.update((root / "toolchain").glob("*.h"))
paths.update((root / "toolchain/tests").glob("*.inc"))
paths.update((root / "toolchain/tests").glob("*.h"))
paths.update((root / "toolchain/tests/cupiddis").glob("*.inc"))
paths.update((root / "toolchain/tests/cupiddis").glob("*.h"))
paths.update((root / "toolchain/tests/cupidc_object").glob("*.inc"))
paths.update((root / "toolchain/tests/cupidc_object").glob("*.h"))
paths.update((root / "toolchain/hosted/i386-linux/include").glob("*.h"))
missing = sorted(
    path.relative_to(root).as_posix()
    for path in paths
    if not path.is_file() or path.is_symlink()
)
return tuple(
    sorted(paths, key=lambda path: path.relative_to(root).as_posix())
)
"""
    expected_publication_path_statements = [
        ast.dump(statement, include_attributes=False)
        for statement in ast.parse(expected_publication_path_source).body
    ]

    def statement_references_paths(statement: ast.stmt) -> bool:
        return any(
            isinstance(node, ast.Name) and node.id == "paths"
            for node in ast.walk(statement)
        )

    publisher_path_statements = (
        [
            ast.dump(statement, include_attributes=False)
            for statement in publisher_input_functions[0].body
            if statement_references_paths(statement)
        ]
        if len(publisher_input_functions) == 1
        else []
    )
    _validate_protocol(contract_publisher_tree, contract_publisher_source)
    if (
        missing_bootstrap_fragments
        or not windows_source_inputs_are_exact
        or _literal(contract_publisher_tree, "CONTRACT_CONTROL_INPUTS") != required_contract_control_inputs
        or _literal(contract_publisher_tree, "WINDOWS_RUNTIME_INPUTS") != required_windows_publisher_inputs
        or _literal(contract_publisher_tree, "USER_SYSCALL_ABI_INPUTS") != required_user_abi_inputs
    ):
        raise AuditError(
            "Cupid Toolchain fixed-point source freeze differs: "
            f"{missing_bootstrap_fragments!r}"
        )
    if publisher_path_statements != expected_publication_path_statements:
        raise AuditError(
            "Cupid Toolchain fixed-point publication input closure differs"
        )

    publisher_plan_sources = _validate_worker(root, contract_publisher_tree)
    publication_paths = {
        root / path
        for path in (
            *publisher_plan_sources,
            *required_contract_control_inputs,
            *required_windows_publisher_inputs,
            *required_user_abi_inputs,
            "toolchain/tests/hosted_i386_runtime_contract.cc",
            "kernel/lang/as_elf.cc",
            "kernel/lang/as_elf.h",
            "toolchain/x86.cc",
        )
    }
    publication_paths.update((root / "toolchain").glob("*.h"))
    publication_paths.update((root / "toolchain/tests").glob("*.inc"))
    publication_paths.update((root / "toolchain/tests").glob("*.h"))
    publication_paths.update((root / "toolchain/tests/cupiddis").glob("*.inc"))
    publication_paths.update((root / "toolchain/tests/cupiddis").glob("*.h"))
    publication_paths.update((root / "toolchain/tests/cupidc_object").glob("*.inc"))
    publication_paths.update((root / "toolchain/tests/cupidc_object").glob("*.h"))
    publication_paths.update(
        (root / "toolchain/hosted/i386-linux/include").glob("*.h")
    )
    invalid_publication_paths = sorted(
        path.relative_to(root).as_posix()
        for path in publication_paths
        if not path.is_file() or path.is_symlink()
    )
    publication_inputs = tuple(
        sorted(path.relative_to(root).as_posix() for path in publication_paths)
    )
    if (
        invalid_publication_paths
        or publication_inputs != expected_inputs
    ):
        raise AuditError(
            "Cupid Toolchain fixed-point publication input closure differs"
        )

    return len(publication_inputs)


def _validate_protocol(contract_publisher_tree: ast.Module, contract_publisher_source: str) -> None:
    live = LiveFunctions()
    publisher_protocol_errors: list[str] = []
    publisher_functions = {
        name: [
            statement
            for statement in contract_publisher_tree.body
            if isinstance(statement, (ast.FunctionDef, ast.AsyncFunctionDef))
            and statement.name == name
        ]
        for name in (
            "_build_native_contract_cohort",
            "_checked_manifest_author_bytes",
            "_stage_sdk_author_request",
            "_capture_stage_pairs",
            "_capture_regular_stage_file",
            "_stage_file_identity",
            "build_contracts",
            "verify_publication_inputs",
            "publish_directory",
            "ensure_contracts",
            "_capture_behavior_request",
            "_require_behavior_request_live",
            "_require_sdk_oracle_agreement",
            "_bind_native_sdk_manifest",
            "_publish_prepared_sdk",
        )
    }
    if any(len(functions) != 1 for functions in publisher_functions.values()):
        publisher_protocol_errors.append(
            "publisher protocol functions must each be unique"
        )
    else:
        build_function = publisher_functions["build_contracts"][0]
        build_nodes, build_parents = live.nodes(build_function)

        def live_build_calls(name: str) -> list[ast.Call]:
            return live.calls(build_function, name)

        bootstrap_calls = live_build_calls("_bootstrap_for_manifest_author")
        public_bootstrap_calls = live_build_calls("bootstrap_from_seed")
        if len(bootstrap_calls) != 1 or public_bootstrap_calls:
            publisher_protocol_errors.append(
                "publisher must use the private pending bootstrap"
            )

        native_contract_builds = live_build_calls("_build_native_contract_cohort")
        legacy_contract_builds = live_build_calls("_build_contract_stage")
        source_requests = live_build_calls("_write_sdk_source_bundle_request")
        source_assignment = build_parents.get(source_requests[0]) if len(source_requests) == 1 else None
        native_assignment = build_parents.get(native_contract_builds[0]) if len(native_contract_builds) == 1 else None
        generation_choice = build_parents.get(native_assignment) if native_assignment else None
        cohort_function = publisher_functions["_build_native_contract_cohort"][0]
        worker_calls = live.calls(cohort_function, "_run_clean")
        if not (
            isinstance(generation_choice, ast.If)
            and ast.unparse(generation_choice.test) == "include_sdk_verifier"
            and native_assignment in generation_choice.body
            and isinstance(source_assignment, ast.Assign)
            and [ast.unparse(target) for target in source_assignment.targets] == ["request_digest"]
            and source_assignment in generation_choice.body
            and generation_choice.body.index(source_assignment) < generation_choice.body.index(native_assignment)
            and len(native_contract_builds[0].args) == 4
            and ast.unparse(native_contract_builds[0].args[2]) == "request_digest"
            and [ast.unparse(k.value) for k in native_contract_builds[0].keywords if k.arg == "checkout"] == ["root"]
            and len(live_build_calls("_freeze_contract_inputs")) == 1
            and build_parents.get(live_build_calls("_freeze_contract_inputs")[0]) in generation_choice.orelse
            and len(legacy_contract_builds) == 2
            and all(build_parents.get(call) in generation_choice.orelse for call in legacy_contract_builds)
            and len(worker_calls) == 1 and len(worker_calls[0].args) >= 3
            and ast.unparse(worker_calls[0].args[2])
            == "('build-cohort', workspace, request_digest, str(workers), *((checkout,) if checkout else ()))"
            and any(argument.arg == "capture_stdout" and isinstance(argument.value, ast.Constant)
                    and argument.value.value is True for argument in worker_calls[0].keywords)
        ):
            publisher_protocol_errors.append(
                "the current SDK must capture its sources and build both contract generations through one CupidBuild worker"
            )

        def has_request_forward(call: ast.Call, keyword: str) -> bool:
            expected = ast.parse(
                '{"' + keyword + '": behavior_request} '
                'if behavior_request is not None else {}', mode="eval"
            ).body
            return any(
                argument.arg is None
                and ast.dump(argument.value, include_attributes=False)
                == ast.dump(expected, include_attributes=False)
                for argument in call.keywords
            )

        capture_calls = live_build_calls("_capture_behavior_request")
        live_release_calls = sorted(
            live_build_calls("_require_behavior_request_live"),
            key=lambda call: call.lineno,
        )
        publication_calls = live_build_calls("publish_directory")
        publication_tool_calls = live_build_calls(
            "_require_behavior_publication_tools"
        )
        release_author_calls = live_build_calls("_checked_manifest_author_bytes")
        legacy_staging_choices = [
            node for node in build_nodes if isinstance(node, ast.If)
            and ast.unparse(node.test) == "not include_sdk_verifier"
        ]
        copy_calls = {
            node for node in build_nodes
            if isinstance(node, ast.Call) and ast.unparse(node.func) == "shutil.copyfile"
        }
        legacy_staging = (
            {node for statement in legacy_staging_choices[0].body for node in ast.walk(statement)}
            if len(legacy_staging_choices) == 1 else set()
        )
        if not (
            isinstance(generation_choice, ast.If)
            and len(live_release_calls) == 3 and len(release_author_calls) == 1
            and len(legacy_staging_choices) == 1
            and generation_choice.lineno < live_release_calls[1].lineno
            < legacy_staging_choices[0].lineno < release_author_calls[0].lineno
            and len(copy_calls) == 3 and copy_calls <= legacy_staging
        ):
            publisher_protocol_errors.append(
                "the current SDK must stage publication through CupidBuild before authoring"
            )
        capture_values = live.assignment_values(
            build_function, "behavior_request"
        )
        expected_capture = ast.parse(
            "_capture_behavior_request(root, manifest, behavior_release)",
            mode="eval",
        ).body
        if not (
            len(capture_calls) == len(capture_values) == len(bootstrap_calls) == 1
            and ast.dump(capture_values[0], include_attributes=False)
            == ast.dump(expected_capture, include_attributes=False)
            and len(live_release_calls) == 3
            and all(
                ast.unparse(call) == "_require_behavior_request_live(behavior_request)"
                for call in live_release_calls
            )
            and len(publication_calls) == len(publication_tool_calls)
            == len(release_author_calls) == 1
            and ast.unparse(publication_tool_calls[0])
            == "_require_behavior_publication_tools(report, behavior_request)"
            and capture_calls[0].lineno < bootstrap_calls[0].lineno
            < live_release_calls[0].lineno < live_release_calls[1].lineno
            < release_author_calls[0].lineno < publication_tool_calls[0].lineno
            < live_release_calls[2].lineno < publication_calls[0].lineno
            and has_request_forward(bootstrap_calls[0], "release_request")
            and has_request_forward(publication_calls[0], "behavior_request")
        ):
            publisher_protocol_errors.append(
                "reviewed behavior release must remain captured and live "
                "through bootstrap, authoring and publication"
            )

        publish_function = publisher_functions["publish_directory"][0]
        publish_guards = live.calls(
            publish_function, "_require_behavior_request_live"
        )
        output_checks = live.calls(
            publish_function, "_validate_output_target"
        )
        replace_calls = [
            node for node in ast.walk(publish_function)
            if isinstance(node, ast.Call) and isinstance(node.func, ast.Attribute)
            and node.func.attr == "replace"
        ]
        if not (
            len(publish_guards) == len(output_checks) == 1
            and ast.unparse(publish_guards[0])
            == "_require_behavior_request_live(behavior_request)"
            and replace_calls
            and output_checks[0].lineno < publish_guards[0].lineno
            < min(call.lineno for call in replace_calls)
        ):
            publisher_protocol_errors.append(
                "reviewed behavior release must be rechecked after output "
                "validation and before the first replacement"
            )

        ensure_function = publisher_functions["ensure_contracts"][0]
        ensure_captures = live.calls(
            ensure_function, "_capture_behavior_request"
        )
        ensure_guards = live.calls(
            ensure_function, "_require_behavior_request_live"
        )
        ensure_tools = live.calls(
            ensure_function, "_require_behavior_publication_tools"
        )
        ensure_builds = live.calls(ensure_function, "build_contracts")
        if not (
            len(ensure_captures) == len(ensure_tools) == len(ensure_builds) == 1
            and len(ensure_guards) == 2
            and ensure_captures[0].lineno < ensure_tools[0].lineno
            < min(call.lineno for call in ensure_guards)
            and max(call.lineno for call in ensure_guards)
            < ensure_builds[0].lineno
        ):
            publisher_protocol_errors.append(
                "cached publication must retain reviewed behavior authority "
                "and exact tool identity checks"
            )

        capture_function = publisher_functions["_capture_behavior_request"][0]
        checked_captures = live.calls(
            capture_function, "capture_seed_behavior_release"
        )
        if not (
            len(checked_captures) == 1
            and ast.unparse(checked_captures[0])
            == "capture_seed_behavior_release(path, verify_seed_inputs(manifest))"
        ):
            publisher_protocol_errors.append(
                "reviewed behavior authority must capture the selected "
                "release and checked Linux seed"
            )
        live_function = publisher_functions["_require_behavior_request_live"][0]
        live_nodes, _ = live.nodes(live_function)
        live_checks = [
            node for node in live_nodes
            if isinstance(node, ast.Call)
            and ast.unparse(node) == "request.require_live()"
        ]
        if len(live_checks) != 1:
            publisher_protocol_errors.append(
                "reviewed behavior lifetime helper must recheck the request"
            )

        verify_inputs_function = publisher_functions[
            "verify_publication_inputs"
        ][0]
        recapture_values = live.assignment_values(
            verify_inputs_function, "live_bootstrap_inputs"
        )
        sdk_selection_values = live.assignment_values(verify_inputs_function, "include_sdk_verifier")
        expected_sdk_selection = ast.parse(
            'bootstrap["build_plan_sha256"] in SDK_PRODUCER_PLANS', mode="eval"
        ).body
        plan_selector = live.assignment_values(verify_inputs_function, "plan_for_sources")
        expected_selector = ast.parse(
            "_checkout_build_plan if _split_preprocessor(bootstrap) else _candidate_build_plan",
            mode="eval",
        ).body
        live_plan_values = live.assignment_values(verify_inputs_function, "live_plan")
        expected_live_plan = ast.parse(
            "plan_for_sources(build_plan, include_sdk_verifier=include_sdk_verifier)", mode="eval"
        ).body
        expected_recapture = ast.parse(
            'capture_source_snapshot(root, live_plan, windows_utf8=True, windows_long_paths=("toolchain/hosted/i386-windows/utf8_long_path_start.asm" in bootstrap["source_inputs"]["files"]), windows_user_link_aliases=("toolchain/hosted/i386-windows/final_path_start.asm" in bootstrap["source_inputs"]["files"]), windows_observer_workers=True)',
            mode="eval",
        ).body
        if (
            len(live.writes(verify_inputs_function, "include_sdk_verifier")) != 1
            or len(sdk_selection_values) != 1
            or ast.dump(sdk_selection_values[0], include_attributes=False)
            != ast.dump(expected_sdk_selection, include_attributes=False)
            or len(live.writes(verify_inputs_function, "plan_for_sources")) != 1
            or len(plan_selector) != 1
            or ast.dump(plan_selector[0], include_attributes=False)
            != ast.dump(expected_selector, include_attributes=False)
            or len(live.writes(verify_inputs_function, "live_plan")) != 1
            or len(live_plan_values) != 1
            or ast.dump(live_plan_values[0], include_attributes=False)
            != ast.dump(expected_live_plan, include_attributes=False)
            or len(
                live.writes(
                    verify_inputs_function, "live_bootstrap_inputs"
                )
            )
            != 1
            or len(recapture_values) != 1
            or ast.dump(recapture_values[0], include_attributes=False)
            != ast.dump(expected_recapture, include_attributes=False)
        ):
            publisher_protocol_errors.append(
                "publication verification must recapture the candidate plan"
            )

        author_calls = live_build_calls("_checked_manifest_author_bytes")
        author = publisher_functions["_checked_manifest_author_bytes"][0]
        native_author_paths = [
            node for node in author.body
            if isinstance(node, ast.If) and ast.unparse(node.test) == "stage_worker is not None"
        ]
        native_author = native_author_paths[0] if len(native_author_paths) == 1 else None
        staged_author_request = publisher_functions["_stage_sdk_author_request"][0]

        def author_protocol_calls(nodes: list[ast.stmt], name: str) -> list[ast.Call]:
            return [
                node for statement in nodes for node in ast.walk(statement)
                if isinstance(node, ast.Call) and ast.unparse(node.func) == name
                and not is_statically_dead(node, author, author_parents)
            ]

        author_nodes, author_parents = live.nodes(author)
        stage_request_calls = [
            node for node in staged_author_request.body
            if isinstance(node, ast.Expr) and isinstance(node.value, ast.Call)
            and ast.unparse(node.value.func) == "_run_clean"
            and len(node.value.args) >= 3
            and [ast.unparse(argument) for argument in node.value.args[:3]] == [
                "ToolRunner(workspace)", "worker",
                "('stage-author-request', workspace, hashlib.sha256(payload).hexdigest(), "
                "*((checkout,) if checkout else ()))",
            ]
        ]
        worker_sources = live.assignment_values(build_function, "worker")
        if not (
            len(worker_sources) == 2
            and [ast.unparse(value) for value in worker_sources] == [
                "None",
                "_build_sdk_stage_link_worker(private_root, bootstrap_output / CONVERGED_GENERATIONS[1], "
                "private_root / 'sdk-stage-link', root, source_snapshot)",
            ]
            and len(author_calls) == 1
            and [ast.unparse(keyword.value) for keyword in author_calls[0].keywords
                 if keyword.arg == "stage_worker"] == ["worker"]
            and [ast.unparse(keyword.value) for keyword in author_calls[0].keywords
                 if keyword.arg == "checkout"] == ["root if include_sdk_verifier else None"]
            and native_author is not None
            and len(stage_request_calls) == 1
            and len(author_protocol_calls(author.body, "_stage_sdk_author_request")) == 1
            and [ast.unparse(call) for call in author_protocol_calls(
                native_author.body, "_stage_sdk_author_request"
            )] == [
                "_stage_sdk_author_request(workspace, stage_worker, prefix, observations, "
                "source_inputs.get('sha256'), manifest_relative, lanes, checkout=checkout)"
            ]
            and [ast.unparse(value) for value in live.assignment_values(
                author, "observations"
            )] == ["(sorted((path.name for path in artifacts)), sorted(inputs), sorted(bootstrap_files))"]
            and author_protocol_calls(author.body, "_manifest_author_bootstrap_snapshot")
            == author_protocol_calls(native_author.orelse, "_manifest_author_bootstrap_snapshot")
            and len(author_protocol_calls(native_author.orelse, "_manifest_author_bootstrap_snapshot")) == 1
            and author_protocol_calls(author.body, "_capture_stage_pairs")
            == author_protocol_calls(native_author.orelse, "_capture_stage_pairs")
            and len(author_protocol_calls(native_author.orelse, "_capture_stage_pairs")) == 1
            and not author_protocol_calls(author.body, "_append_author_tail")
            and not author_protocol_calls(native_author.body, "hashlib.sha256")
            and len(author_protocol_calls(native_author.orelse, "hashlib.sha256")) == 1
        ):
            publisher_protocol_errors.append(
                "the current SDK author request must capture stage pairs and file observations through CupidBuild"
            )
        native_author_invocations = [
            node for node in author_nodes
            if isinstance(node, ast.If)
            and node is not native_author
            and ast.unparse(node.test) == "stage_worker is not None"
        ]
        if len(native_author_invocations) != 1 or [
            [ast.unparse(argument) for argument in call.args[:3]]
            for call in author_protocol_calls(native_author_invocations[0].body, "_run_clean")
        ] != [["ToolRunner(workspace)", "author_runner", "('run-author', workspace)"]]:
            publisher_protocol_errors.append(
                "the current SDK must run the manifest author through CupidBuild"
            )
        windows_author_paths = [
            node for invocation in native_author_invocations for node in invocation.body
            if isinstance(node, ast.If) and ast.unparse(node.test) == "_is_windows_host()"
        ]
        if (
            [ast.unparse(value) for value in live.assignment_values(author, "author_runner")]
            != ["stage_worker", "_build_windows_sdk_author_runner(workspace, stage_worker, source_bundle, inputs, workers, checkout=checkout)"]
            or len(windows_author_paths) != 1
            or len(author_protocol_calls(windows_author_paths[0].body, "_build_windows_sdk_author_runner")) != 1
        ):
            publisher_protocol_errors.append(
                "the current Windows SDK must start its native CupidBuild author runner"
            )
        def guarded_build_call(call: ast.Call, guard: str) -> bool:
            statement = build_parents.get(call)
            choice = build_parents.get(statement)
            return isinstance(choice, ast.If) and ast.unparse(choice.test) == guard and statement in choice.body

        oracle = publisher_functions["_require_sdk_oracle_agreement"][0]
        oracle_calls = live_build_calls("_require_sdk_oracle_agreement")
        comparisons = live.calls(oracle, "_compare_stage_files")
        python_summaries = live.calls(oracle, "_tool_fixed_point_record")
        native_bindings = live_build_calls("_bind_native_sdk_manifest")
        native_publishes = live_build_calls("_publish_prepared_sdk")
        keyword_defaults = dict(zip(
            (arg.arg for arg in build_function.args.kwonlyargs), build_function.args.kw_defaults,
        ))
        oracle_default = keyword_defaults.get("compare_oracle")
        if not (
            isinstance(oracle_default, ast.Constant) and oracle_default.value is False
            and [ast.unparse(value) for value in live.assignment_values(build_function, "native_publication")]
            == ["worker is not None and behavior_request is not None"]
            and [ast.unparse(value) for value in live.assignment_values(build_function, "need_oracle")]
            == ["compare_oracle or not native_publication"]
            and not live_build_calls("_compare_stage_files")
            and not live_build_calls("_tool_fixed_point_record")
            and len(author_calls) == len(oracle_calls) == len(native_bindings) == len(native_publishes) == 1
            and guarded_build_call(oracle_calls[0], "need_oracle")
            and guarded_build_call(native_bindings[0], "native_publication")
            and guarded_build_call(native_publishes[0], "native_publication")
            and ast.unparse(native_bindings[0])
            == "_bind_native_sdk_manifest(authored_report, bootstrap_record, snapshot, runtime_digest)"
            and author_calls[0].lineno < oracle_calls[0].lineno < native_bindings[0].lineno < native_publishes[0].lineno
            and len(comparisons) == 4 and len(python_summaries) == 1
            and max(call.lineno for call in comparisons) < python_summaries[0].lineno
        ):
            publisher_protocol_errors.append(
                "CupidBuild must author and install the checked SDK with the Python comparison optional"
            )

        comparison_guards = []
        for node in build_nodes:
            if (
                not isinstance(node, ast.Compare)
                or not isinstance(node.left, ast.Constant)
                or node.left.value != "comparisons"
                or len(node.ops) != 1
                or not isinstance(node.ops[0], ast.In)
                or len(node.comparators) != 1
                or not isinstance(node.comparators[0], ast.Name)
                or node.comparators[0].id != "bootstrap_report"
            ):
                continue
            parent = build_parents.get(node)
            while parent is not None and not isinstance(parent, ast.If):
                parent = build_parents.get(parent)
            if parent is not None and any(
                isinstance(descendant, ast.Raise)
                for statement in parent.body
                for descendant in ast.walk(statement)
            ):
                comparison_guards.append(node)
        if (
            len(comparison_guards) != 1
            or len(author_calls) != 1
            or comparison_guards[0].lineno >= author_calls[0].lineno
        ):
            publisher_protocol_errors.append(
                "publisher must reject a precomputed bootstrap comparison"
            )

        pending_status_guards = []
        for node in build_nodes:
            if (
                not isinstance(node, ast.Compare)
                or not isinstance(node.left, ast.Call)
                or not isinstance(node.left.func, ast.Attribute)
                or not isinstance(node.left.func.value, ast.Name)
                or node.left.func.value.id != "bootstrap_report"
                or node.left.func.attr != "get"
                or len(node.left.args) != 1
                or not isinstance(node.left.args[0], ast.Constant)
                or node.left.args[0].value != "status"
                or len(node.ops) != 1
                or not isinstance(node.ops[0], ast.NotEq)
                or len(node.comparators) != 1
                or not isinstance(node.comparators[0], ast.Constant)
                or node.comparators[0].value != "pending-fixed-point-author"
            ):
                continue
            parent = build_parents.get(node)
            while parent is not None and not isinstance(parent, ast.If):
                parent = build_parents.get(parent)
            if parent is not None and any(
                isinstance(descendant, ast.Raise)
                for statement in parent.body
                for descendant in ast.walk(statement)
            ):
                pending_status_guards.append(node)
        if (
            len(pending_status_guards) != 1
            or len(author_calls) != 1
            or pending_status_guards[0].lineno >= author_calls[0].lineno
        ):
            publisher_protocol_errors.append(
                "publisher must require the pending bootstrap status"
            )

        capture_pairs = publisher_functions["_capture_stage_pairs"][0]
        capture_pair_calls = live.calls(capture_pairs, "_capture_regular_stage_file")
        capture_pair_reads_paths = any(
            isinstance(node, ast.Call)
            and isinstance(node.func, ast.Attribute)
            and node.func.attr == "read_bytes"
            for node in ast.walk(capture_pairs)
        )
        if len(capture_pair_calls) != 2 or capture_pair_reads_paths:
            publisher_protocol_errors.append(
                "each stage pair must use two checked regular-file captures"
            )

        capture_regular = publisher_functions["_capture_regular_stage_file"][0]
        capture_nodes, _ = live.nodes(capture_regular)

        def live_capture_call_count(base: str, name: str) -> int:
            return sum(
                1
                for node in capture_nodes
                if isinstance(node, ast.Call)
                and isinstance(node.func, ast.Attribute)
                and isinstance(node.func.value, ast.Name)
                and node.func.value.id == base
                and node.func.attr == name
            )

        nofollow_calls = [
            node
            for node in capture_nodes
            if isinstance(node, ast.Call)
            and isinstance(node.func, ast.Name)
            and node.func.id == "getattr"
            and len(node.args) == 3
            and isinstance(node.args[0], ast.Name)
            and node.args[0].id == "os"
            and isinstance(node.args[1], ast.Constant)
            and node.args[1].value == "O_NOFOLLOW"
            and isinstance(node.args[2], ast.Constant)
            and node.args[2].value == 0
        ]
        identity_calls = live.calls(capture_regular, "_stage_file_identity")
        regular_capture_is_pinned = (
            live_capture_call_count("path", "lstat") == 2
            and live_capture_call_count("stat", "S_ISREG") == 3
            and live_capture_call_count("os", "open") == 1
            and live_capture_call_count("os", "fstat") == 2
            and live_capture_call_count("os", "read") == 1
            and live_capture_call_count("os", "close") == 1
            and len(nofollow_calls) == 1
            and len(identity_calls) == 6
        )
        if not regular_capture_is_pinned:
            publisher_protocol_errors.append(
                "stage evidence must retain descriptor-pinned regular-file "
                "identity checks"
            )

        identity_function = publisher_functions["_stage_file_identity"][0]
        identity_source = (
            ast.get_source_segment(
                contract_publisher_source, identity_function
            )
            or ""
        )
        for field in (
            "value.st_dev",
            "value.st_ino",
            "stat.S_IFMT(value.st_mode)",
            "value.st_size",
            "value.st_mtime_ns",
        ):
            if identity_source.count(field) != 1:
                publisher_protocol_errors.append(
                    f"stage-file identity omits {field}"
                )

    if publisher_protocol_errors:
        raise AuditError(
            "Cupid Toolchain manifest author decision order differs: "
            f"{publisher_protocol_errors!r}"
        )

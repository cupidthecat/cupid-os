## @file build_graph_behavior.py
#  @brief Check the behavior cases that compare successive tool generations.
"""Check the live test calls, expected results and Windows command lines."""

from __future__ import annotations

import ast
import collections
import functools
from pathlib import Path
from typing import Callable

if __package__:
    from tools import build_graph_ast as python_ast
    from tools import build_graph_windows as windows_behavior
    from tools.build_graph_features import AuditError
else:
    import build_graph_ast as python_ast
    import build_graph_windows as windows_behavior
    from build_graph_features import AuditError


CallCount = Callable[[python_ast.Function, str], int]
LINKED_CODE_POLICY_HELPERS = (
    "_check_relocatable_local_target_behavior",
    "_check_executable_local_target_behavior",
    "_check_executable_code_anchor_behavior",
)


def validate(
    root: Path,
    bootstrap_tree: ast.Module,
    source: python_ast.SourceText,
    candidate_toolchain_links: tuple,
) -> dict[str, int]:
    """Return the checked counts for help, successful runs and failed runs."""
    behavior_functions = [
        node
        for node in bootstrap_tree.body
        if isinstance(node, (ast.FunctionDef, ast.AsyncFunctionDef))
        and node.name == "_run_behavior_checks"
    ]
    if len(behavior_functions) != 1:
        raise AuditError(
            "Cupid Toolchain fixed-point profile behavior differs: "
            "_run_behavior_checks is not unique"
        )
    behavior_function = behavior_functions[0]

    @functools.cache
    def live_policy_calls(
        function: ast.FunctionDef | ast.AsyncFunctionDef,
    ) -> collections.Counter[str]:
        parents = {
            child: parent
            for parent in ast.walk(function)
            for child in ast.iter_child_nodes(parent)
        }
        return collections.Counter(
            node.func.id
            for node in parents
            if isinstance(node, ast.Call)
            and isinstance(node.func, ast.Name)
            and not python_ast.is_statically_dead(node, function, parents)
        )

    def live_call_count(
        function: ast.FunctionDef | ast.AsyncFunctionDef, helper_name: str,
    ) -> int:
        return live_policy_calls(function)[helper_name]

    _validate_compile_commands(root, bootstrap_tree, source, live_call_count)
    _validate_certification(bootstrap_tree, source, behavior_function, live_call_count)
    _validate_build_commands(bootstrap_tree, source, behavior_function, live_call_count)
    expected_behavior_matrix = _validate_profile_results(behavior_function, candidate_toolchain_links)
    behavior_source = source.segment(behavior_function) or ""
    windows_behavior.validate(bootstrap_tree, source.text, behavior_function, behavior_source)
    _validate_windows_commands(bootstrap_tree, source, live_call_count)
    return expected_behavior_matrix


def _validate_compile_commands(
    root: Path,
    bootstrap_tree: ast.Module,
    source: python_ast.SourceText,
    live_call_count: CallCount,
) -> None:
    compile_helpers = [
        node for node in bootstrap_tree.body
        if isinstance(node, ast.FunctionDef)
        and node.name == "_check_cupidbuild_compile_kernel_behavior"
    ]
    compile_fragments = (
        '_materialize_behavior_seed(seed_inputs, roots[0], "seed", stage_two)',
        '_materialize_behavior_seed(seed_inputs, roots[1], "seed", stage_three)',
        '"compile-kernel", "--seed-manifest", manifests[index]',
        '"--root", roots[index], "--source", source',
        '"--output", Path(source).with_suffix(".o").as_posix()',
        '610 if source == data_source else 190',
        'expected_code = success(code_source)',
        'success(data_source)',
        'has_code != (source == code_source)',
        'failure("closure cannot be captured")',
        '"kernel/core/live-only.h"',
        'any(output.read_bytes() != sentinel for output in outputs)',
        'tuple(output.stat().st_mtime_ns for output in outputs) != before',
        'success(code_source, expected=expected_code)',
        'tuple(output.stat().st_mtime_ns for output in code_outputs) != replay_times',
        'path.name.endswith(".cupidbuild.lock")',
        'path.name.startswith(".cupidbuild-")',
        'check_cleanup()',
    )
    compile_helper_source = (
        source.segment(compile_helpers[0]) or ""
        if len(compile_helpers) == 1 else ""
    )
    if any(fragment not in compile_helper_source for fragment in compile_fragments):
        raise AuditError(
            "Cupid Toolchain fixed-point kernel compile behavior differs"
        )
    for matrix_name in ("_run_behavior_checks", "_run_native_windows_behavior_checks"):
        matrices = [node for node in bootstrap_tree.body
                    if isinstance(node, ast.FunctionDef) and node.name == matrix_name]
        if len(matrices) != 1 or live_call_count(
            matrices[0], "_check_cupidbuild_compile_kernel_behavior"
        ) != 1:
            raise AuditError(
                "Cupid Toolchain fixed-point kernel compile behavior differs: "
                f"{matrix_name} must call the shared gate once in live code"
            )
    doom_helpers = [node for node in bootstrap_tree.body
                    if isinstance(node, ast.FunctionDef)
                    and node.name == "_check_cupidbuild_compile_doom_behavior"]
    doom_source = (source.segment(doom_helpers[0]) or ""
                   if len(doom_helpers) == 1 else "")
    doom_fragments = (
        'stages = (stage_two, stage_three)',
        'zip(roots, stages)',
        '_materialize_behavior_seed(seed_inputs, root, "seed", stage)',
        '_materialize_cupidbuild_profile_behavior_root(source_root, root)',
        '"compile-doom", "--seed-manifest", manifests[index]',
        'arguments(0, source), arguments(1, source), 190',
        'expected_compat = success(compat_source)',
        'expected_tree = success(tree_source)',
        'success(compat_source, expected_compat)',
        'success(tree_source, expected_tree)',
        'contents != outputs[1].read_bytes()',
        'contents != expected',
        'tuple(output.stat().st_mtime_ns for output in compat_outputs) != replay_times',
        'tuple(output.stat().st_mtime_ns for output in outputs) != timestamps',
        'any(output.read_bytes() != sentinel for output in outputs)',
        'not result.stderr',
        'path.name.startswith(".cupidbuild-")',
        'path.name.endswith(".cupidbuild.lock")',
        'absent-stage-doom.h',
        'kernel/doom/legacy.c',
        '(root / forced_header).unlink()',
        '(root / tree_source).rename(',
        'failure(tree_source, "checked CupidC failed")',
    )
    if any(fragment not in doom_source for fragment in doom_fragments):
        raise AuditError("Cupid Toolchain fixed-point Doom compile behavior differs")
    for matrix_name in ("_run_behavior_checks", "_run_native_windows_behavior_checks"):
        matrix = next(node for node in bootstrap_tree.body
                      if isinstance(node, ast.FunctionDef) and node.name == matrix_name)
        if live_call_count(
            matrix, "_check_cupidbuild_compile_doom_behavior"
        ) != 1:
            raise AuditError("Cupid Toolchain fixed-point Doom compile behavior differs: "
                             f"{matrix_name} must call the shared gate once in live code")
    production_helpers = [node for node in bootstrap_tree.body
                          if isinstance(node, ast.FunctionDef)
                          and node.name == "_check_cupidbuild_compile_production_behavior"]
    production_source = (source.segment(production_helpers[0]) or ""
                         if len(production_helpers) == 1 else "")
    production_fragments = (
        'zip(roots, (stage_two, stage_three))',
        '_materialize_behavior_seed(seed_inputs, root, "seed", stage_entry)',
        '("bin", "demos", "docs")',
        '"drivers/serial.h", "kernel/core/types.h", "kernel/fs/homefs.h"',
        '"kernel/fs/ramfs.h", "kernel/fs/vfs.h"',
        '"compile-production", "--seed-manifest", manifests[index]',
        'arguments[0], arguments[1], 190',
        'DEBUG != 1', 'DOOM_PORT_CUPIDOS', '__FILE__',
        'expected = {source: success(source) for source in sources}',
        'success(sources[0], expected[sources[0]])',
        'success(source, expected[source])',
        'payload != paths[1].read_bytes()', 'payload != expected',
        '_validate_i386_relocatable(path)',
        'tuple(path.stat().st_mtime_ns for path in replay_outputs) != replay_times',
        'tuple(path.stat().st_mtime_ns for path in paths) != old_times',
        'any(path.read_bytes() != sentinel for path in paths)',
        'not result.stderr', 'diagnostic not in result.stderr',
        'path.name.startswith(".cupidbuild-")',
        'path.name.endswith(".cupidbuild.lock")',
        'production-live-only.h', '(root / headers[0]).unlink()',
        'failure(sources[0], "closure cannot be captured")',
        'failure("kernel/util/unapproved_gen.cc", "")',
        'failure(sources[0], "", sources[1])',
    )
    if any(fragment not in production_source for fragment in production_fragments):
        raise AuditError("Cupid Toolchain fixed-point production compile behavior differs")
    for matrix_name in ("_run_behavior_checks", "_run_native_windows_behavior_checks"):
        matrix = next(node for node in bootstrap_tree.body
                      if isinstance(node, ast.FunctionDef) and node.name == matrix_name)
        if live_call_count(
            matrix, "_check_cupidbuild_compile_production_behavior"
        ) != 1:
            raise AuditError("Cupid Toolchain fixed-point production compile behavior differs: "
                             f"{matrix_name} must call the shared gate once in live code")
    user_helpers = [node for node in bootstrap_tree.body
                    if isinstance(node, ast.FunctionDef)
                    and node.name == "_check_cupidbuild_compile_user_behavior"]
    user_source = (source.segment(user_helpers[0]) or ""
                   if len(user_helpers) == 1 else "")
    user_fragments = (
        'zip(roots, (stage_two, stage_three))',
        '_materialize_behavior_seed(seed_inputs, root, "seed", user_stage)',
        '("cat", "hello", "ls")', 'user/cupid.h',
        '"compile-user", "--seed-manifest", manifests[index]',
        'arguments[0], arguments[1], 190',
        'defined(DEBUG) || defined(__GNUC__) || defined(DOOM_PORT_CUPIDOS)',
        '__FILE__', 'b"/user/examples/" + Path(source).name.encode("ascii") + b"\\0"',
        'expected = {source: success(source) for source in sources}',
        'success(sources[0], expected[sources[0]])',
        'success(user_source, expected[user_source])',
        'payload != paths[1].read_bytes()', 'payload != expected',
        '_validate_i386_relocatable(path)',
        'tuple(path.stat().st_mtime_ns for path in replay_outputs) != replay_times',
        'tuple(path.stat().st_mtime_ns for path in user_paths) != user_old_times',
        'any(path.read_bytes() != sentinel for path in user_paths)',
        'not result.stderr', 'diagnostic not in result.stderr',
        'path.name.startswith(".cupidbuild-")', 'path.name.endswith(".cupidbuild.lock")',
        './user/.staged objects/unused/../nested/',
        '(root / "user/.staged objects/unused").exists()',
        'user-live-only.h', '(root / "user/cupid.h").unlink()',
        'failure(sources[0], "closure cannot be captured")',
        'failure("user/examples/unapproved.cc", "")',
        'failure(sources[0], "", sources[1])',
        'failure(sources[0], "", output_name="user/examples/cat.o")',
        'failure(sources[0], "", output_name="user/staged-rejected/../../cat.o")',
        'failure(sources[0], "usage:", extra=("--gnu",), status=2)',
        '(root / "user/staged-rejected").exists()',
        '(root / "user/examples/cat.o").exists()', '(root / "cat.o").exists()',
    )
    if any(fragment not in user_source for fragment in user_fragments):
        raise AuditError("Cupid Toolchain fixed-point user compile behavior differs")
    for matrix_name in ("_run_behavior_checks", "_run_native_windows_behavior_checks"):
        matrix = next(node for node in bootstrap_tree.body
                      if isinstance(node, ast.FunctionDef) and node.name == matrix_name)
        if live_call_count(
            matrix, "_check_cupidbuild_compile_user_behavior"
        ) != 1:
            raise AuditError("Cupid Toolchain fixed-point user compile behavior differs: "
                             f"{matrix_name} must call the shared gate once in live code")
    abi_helpers = [node for node in bootstrap_tree.body
                   if isinstance(node, ast.FunctionDef)
                   and node.name == "_check_cupidbuild_user_abi_behavior"]
    abi_wrapper = (source.segment(abi_helpers[0]) or ""
                   if len(abi_helpers) == 1 else "")
    if ("from tools.bootstrap_user_abi import check_behavior" not in abi_wrapper or
            "check_behavior(runner, source_root, behavior_root, stage_two, stage_three, label_prefix)"
            not in abi_wrapper or live_call_count(abi_helpers[0], "check_behavior") != 1):
        raise AuditError("Cupid Toolchain fixed-point user ABI behavior differs: shared gate is unavailable")
    for matrix_name in ("_run_behavior_checks", "_run_native_windows_behavior_checks"):
        matrix = next(node for node in bootstrap_tree.body
                      if isinstance(node, ast.FunctionDef) and node.name == matrix_name)
        calls = [node for node in ast.walk(matrix) if isinstance(node, ast.Call)
                 and isinstance(node.func, ast.Name)
                 and node.func.id == "_check_cupidbuild_user_abi_behavior"]
        expected_names = ("runner", "profile_source_root", "behavior_root", "stage_two", "stage_three")
        expected_label = "native Windows " if matrix_name == "_run_native_windows_behavior_checks" else ""
        if (len(calls) != 1 or live_call_count(
                matrix, "_check_cupidbuild_user_abi_behavior") != 1 or
                len(calls[0].args) != 6 or calls[0].keywords or
                any(not isinstance(node, ast.Name) or node.id != name
                    for node, name in zip(calls[0].args, expected_names)) or
                not isinstance(calls[0].args[5], ast.Constant) or calls[0].args[5].value != expected_label):
            raise AuditError("Cupid Toolchain fixed-point user ABI behavior differs: "
                             f"{matrix_name} must pass the actual source and both generations once in live code")
    try:
        abi_behavior_source = (root / "tools/bootstrap_user_abi.py").read_text(encoding="utf-8")
        abi_behavior_tree = ast.parse(abi_behavior_source)
    except (OSError, SyntaxError) as error:
        raise AuditError("Cupid Toolchain fixed-point user ABI behavior differs: source is unavailable") from error
    abi_fragments = (
        "MAX_INPUT_BYTES = 1024 * 1024", "parent.is_symlink()",
        "release._regular_bytes(path, MAX_INPUT_BYTES)",
        "observed.st_mtime_ns, observed.st_ctime_ns", "stat.S_ISREG(observed.st_mode)",
        'for path in (root, *sorted(root.rglob("*")))',
        'original = _capture(source_root, oracle.ABI_INPUTS)',
        'for name, (payload, _observed) in original.items()',
        'expected = oracle.check_syscall_abi(root)',
        '_capture(source_root, oracle.ABI_INPUTS) != original',
        'tuple(release._regular_bytes(path) for path in tools) != tool_bytes',
        'seed._run_stage_pair(', 'runner, stage_two, stage_three, "cupidbuild",',
        '["verify-user-abi", "--root", root]', 'timeout=60',
        'seed._expect_status(result, status,', '_tree(root) != before',
        'actual = release._json(result.stdout.encode("utf-8"))',
        'result.stderr or _canonical(actual) != _canonical(expected)',
        'result.stdout or not result.stderr or diagnostic not in result.stderr',
        'command("canonical")', 'command("unicode-and-escaped-literals")',
        'command(name, 1, diagnostic)', 'command(name + "-repair")',
        'command(name, 2, "verify-user-abi --root ROOT", arguments)',
        'command("final-recovery")', 'before.count(needle) != 1',
        'path.write_bytes(before)', 'len(records) != 22',
        '"schema": "cupid.bootstrap-user-abi-behavior.v1"',
        '(gate / "behavior.json").write_bytes(release._encode(evidence))',
        'json.dumps(value, sort_keys=True, separators=(",", ":"), ensure_ascii=True)',
    )
    if any(fragment not in abi_behavior_source for fragment in abi_fragments):
        raise AuditError("Cupid Toolchain fixed-point user ABI behavior differs: "
                         "complete oracle, failure, recovery, or retained-input checks are missing")
    abi_behavior = next((node for node in abi_behavior_tree.body
                         if isinstance(node, ast.FunctionDef) and node.name == "check_behavior"), None)
    abi_matrices = {target.id: node.value for node in ast.walk(abi_behavior)
                    if isinstance(node, ast.Assign) for target in node.targets
                    if isinstance(target, ast.Name) and target.id in ("failures", "usage_cases")} if abi_behavior else {}
    expected_abi_cases = {
        "failures": ("version", "provider", "string-open", "character-open", "string-escaped-close",
                     "character-escaped-close", "invalid-utf8", "missing-input"),
        "usage_cases": ("missing-root", "duplicate-root", "unexpected-seed"),
    }
    for name, expected_cases in expected_abi_cases.items():
        value = abi_matrices.get(name)
        if (not isinstance(value, ast.Tuple) or len(value.elts) != len(expected_cases) or
                any(not isinstance(row, ast.Tuple) or not row.elts or
                    not isinstance(row.elts[0], ast.Constant) or row.elts[0].value != case
                    for row, case in zip(value.elts, expected_cases))):
            raise AuditError("Cupid Toolchain fixed-point user ABI behavior differs: negative matrix differs")


def _validate_certification(
    bootstrap_tree: ast.Module,
    source: python_ast.SourceText,
    behavior_function: python_ast.Function,
    live_call_count: CallCount,
) -> None:
    candidate_image_helper_names = (
        "_file_backed_entry_offset",
        "_corrupt_candidate_entry_instruction",
        "_check_candidate_image_certification_behavior",
    )
    candidate_image_helpers = {
        name: [
            node
            for node in bootstrap_tree.body
            if isinstance(node, (ast.FunctionDef, ast.AsyncFunctionDef))
            and node.name == name
        ]
        for name in candidate_image_helper_names
    }
    if any(
        len(functions) != 1 for functions in candidate_image_helpers.values()
    ):
        raise AuditError(
            "Cupid Toolchain candidate image certification differs: "
            "all three helpers must be unique"
        )
    candidate_entry_offset_source = (
        source.segment(candidate_image_helpers["_file_backed_entry_offset"][0]) or ""
    )
    required_candidate_entry_offset_fragments = (
        "relative_entry = entry - virtual_address",
        "file_backed_size = min(virtual_size, file_size)",
        "relative_entry > file_backed_size - required_size",
        "return file_offset + relative_entry",
    )
    missing_candidate_entry_offset_fragments = [
        fragment
        for fragment in required_candidate_entry_offset_fragments
        if candidate_entry_offset_source.count(fragment) != 1
    ]
    candidate_entry_offset_users = (
        "_validate_static_i386_elf_bytes",
        "_validate_static_i386_pe32_bytes",
    )
    candidate_entry_offset_user_functions = {
        name: [
            node
            for node in bootstrap_tree.body
            if isinstance(node, (ast.FunctionDef, ast.AsyncFunctionDef))
            and node.name == name
        ]
        for name in candidate_entry_offset_users
    }
    missing_candidate_entry_offset_users = [
        name
        for name, functions in candidate_entry_offset_user_functions.items()
        if len(functions) != 1
        or (
            source.segment(functions[0]) or ""
        ).count("_file_backed_entry_offset(")
        != 1
    ]
    candidate_image_certification_source = (
        source.segment(candidate_image_helpers["_check_candidate_image_certification_behavior"][0]) or ""
    )
    required_candidate_image_certification_fragments = (
        "for tool_name in CANDIDATE_TOOL_NAMES:",
        '"--require-known",',
        '"--require-local-targets",',
        '"--require-code-anchors",',
        "stage_two.tools[tool_name]",
        "stage_three.tools[tool_name]",
        "(*strict_flags, stage_three.tools[tool_name]),\n            360,",
        'source_image = stage_two.tools["cupidbuild"]',
        "_corrupt_candidate_entry_instruction(",
        "(*strict_flags, corrupted_image),\n        360,",
        "_expect_status(result, 0, label)",
        "_expect_status(failure_result, 1, label)",
        "failure_result.stdout",
        '"code check failed" not in failure_result.stderr',
    )
    missing_candidate_image_fragments = [
        fragment
        for fragment in required_candidate_image_certification_fragments
        if candidate_image_certification_source.count(fragment) != 1
    ]
    corrupt_candidate_image_source = (
        source.segment(candidate_image_helpers["_corrupt_candidate_entry_instruction"][0]) or ""
    )
    required_corruption_fragments = (
        'if image[:4] == b"\\x7fELF":',
        'elif image[:2] == b"MZ":',
        "and flags & 1",
        "flags & 0x20000000",
        'image[entry_offset : entry_offset + 2] = b"\\x0f\\xff"',
    )
    missing_corruption_fragments = [
        fragment
        for fragment in required_corruption_fragments
        if corrupt_candidate_image_source.count(fragment) != 1
    ]
    if (
        missing_candidate_entry_offset_fragments
        or missing_candidate_entry_offset_users
        or missing_candidate_image_fragments
        or missing_corruption_fragments
        or corrupt_candidate_image_source.count("_file_backed_entry_offset(")
        != 2
        or candidate_image_certification_source.count('"cupiddis",') != 2
        or candidate_image_certification_source.count(
            "(*strict_flags, corrupted_image)"
        )
        != 2
    ):
        raise AuditError(
            "Cupid Toolchain candidate image certification differs: "
            "entry offset "
            f"{missing_candidate_entry_offset_fragments!r}; "
            "entry users "
            f"{missing_candidate_entry_offset_users!r}; "
            f"certification {missing_candidate_image_fragments!r}; "
            f"corruption {missing_corruption_fragments!r}"
        )

    fixed_point_object_certification_names = (
        "_certify_relocatable_code_anchors",
        "_build_stage",
        "_build_windows_stage",
    )
    fixed_point_object_certification_functions = {
        name: [
            node
            for node in bootstrap_tree.body
            if isinstance(node, (ast.FunctionDef, ast.AsyncFunctionDef))
            and node.name == name
        ]
        for name in fixed_point_object_certification_names
    }
    fixed_point_object_certification_errors: list[str] = []
    if any(
        len(functions) != 1
        for functions in fixed_point_object_certification_functions.values()
    ):
        fixed_point_object_certification_errors.append(
            "the helper and both stage builders must be unique"
        )
    else:
        certification_helper = fixed_point_object_certification_functions[
            "_certify_relocatable_code_anchors"
        ][0]
        expected_helper_call = ast.parse(
            "_run_clean("
            "runner, cupiddis, "
            "('--require-known', '--require-local-targets', "
            "'--require-code-anchors', object_path), "
            "f'{label} CupidDis code anchors', 120)",
            mode="eval",
        ).body
        helper_calls = [
            statement.value
            for statement in certification_helper.body
            if isinstance(statement, ast.Expr)
            and isinstance(statement.value, ast.Call)
            and isinstance(statement.value.func, ast.Name)
            and statement.value.func.id == "_run_clean"
        ]
        if len(helper_calls) != 1 or ast.dump(
            helper_calls[0], include_attributes=False
        ) != ast.dump(expected_helper_call, include_attributes=False):
            fixed_point_object_certification_errors.append(
                "the helper must run CupidDis with all three strict policies"
            )

        for builder_name, expected_label in (
            (
                "_build_stage",
                "f'{stage_name} CupidC for {logical_source}'",
            ),
            (
                "_build_windows_stage",
                "f'{stage_name} native CupidC for {logical_source}'",
            ),
        ):
            builder = fixed_point_object_certification_functions[builder_name][
                0
            ]
            compile_functions = [
                statement
                for statement in builder.body
                if isinstance(
                    statement, (ast.FunctionDef, ast.AsyncFunctionDef)
                )
                and statement.name == "compile_source"
            ]
            if len(compile_functions) != 1:
                fixed_point_object_certification_errors.append(
                    f"{builder_name} must have one compile_source worker"
                )
                continue
            compile_function = compile_functions[0]
            expected_validation = ast.parse(
                "_validate_i386_relocatable(object_path)", mode="eval"
            ).body
            expected_certification = ast.parse(
                "_certify_relocatable_code_anchors("
                "runner, producers['cupiddis'], object_path, "
                f"{expected_label})",
                mode="eval",
            ).body
            expected_return = ast.parse("return name, object_path").body[0]
            validation_statements = [
                statement
                for statement in compile_function.body
                if isinstance(statement, ast.Expr)
                and ast.dump(statement.value, include_attributes=False)
                == ast.dump(expected_validation, include_attributes=False)
            ]
            certification_statements = [
                statement
                for statement in compile_function.body
                if isinstance(statement, ast.Expr)
                and ast.dump(statement.value, include_attributes=False)
                == ast.dump(expected_certification, include_attributes=False)
            ]
            return_statements = [
                statement
                for statement in compile_function.body
                if isinstance(statement, ast.Return)
                and ast.dump(statement, include_attributes=False)
                == ast.dump(expected_return, include_attributes=False)
            ]
            if (
                len(validation_statements) != 1
                or len(certification_statements) != 1
                or len(return_statements) != 1
                or not (
                    compile_function.body.index(validation_statements[0])
                    < compile_function.body.index(certification_statements[0])
                    < compile_function.body.index(return_statements[0])
                )
            ):
                fixed_point_object_certification_errors.append(
                    f"{builder_name} must certify every structurally valid "
                    "CupidC object before returning it for linking"
                )

    if fixed_point_object_certification_errors:
        raise AuditError(
            "Cupid Toolchain fixed-point C object certification differs: "
            f"{fixed_point_object_certification_errors!r}"
        )

    linked_code_policy_helper_functions = {
        name: [
            node
            for node in bootstrap_tree.body
            if isinstance(node, (ast.FunctionDef, ast.AsyncFunctionDef))
            and node.name == name
        ]
        for name in LINKED_CODE_POLICY_HELPERS
    }
    if any(
        len(functions) != 1
        for functions in linked_code_policy_helper_functions.values()
    ):
        raise AuditError(
            "Cupid Toolchain fixed-point linked-code policy helpers "
            "differ: all three helpers must be unique"
        )

    if (
        live_call_count(
            behavior_function,
            "_check_candidate_image_certification_behavior",
        )
        != 1
    ):
        raise AuditError(
            "Cupid Toolchain candidate image certification calls differ: "
            "_run_behavior_checks must call the helper once"
        )

    if any(
        live_call_count(behavior_function, helper_name) != 1
        for helper_name in LINKED_CODE_POLICY_HELPERS
    ):
        raise AuditError(
            "Cupid Toolchain fixed-point linked-code policy calls "
            "differ: _run_behavior_checks must call all three helpers once"
        )


def _validate_build_commands(
    bootstrap_tree: ast.Module,
    source: python_ast.SourceText,
    behavior_function: python_ast.Function,
    live_call_count: CallCount,
) -> None:
    cupidbuild_runner_helpers = [
        node
        for node in bootstrap_tree.body
        if isinstance(node, (ast.FunctionDef, ast.AsyncFunctionDef))
        and node.name == "_check_cupidbuild_cupidobj_runner_behavior"
    ]
    if (
        len(cupidbuild_runner_helpers) != 1
        or live_call_count(
            behavior_function,
            "_check_cupidbuild_cupidobj_runner_behavior",
        )
        != 1
    ):
        raise AuditError(
            "Cupid Toolchain fixed-point checked CupidObj runner call "
            "differs: Linux must call the helper once"
        )
    cupidbuild_runner_source = source.segment(cupidbuild_runner_helpers[0]) or ""
    required_cupidbuild_runner_fragments = (
        'runner_root = behavior_root / "cupidobj-runner"',
        "stage_two_manifest, stage_three_manifest = (",
        "_materialize_behavior_seed_pair(",
        "seed_inputs, runner_root, stage_two, stage_three",
        "*common_arguments(stage_two_manifest)",
        "*common_arguments(stage_three_manifest)",
        'input_path.write_bytes(b"first\\r\\nsecond\\r\\n")',
        '        "run",',
        '        "--tool",',
        '        "cupidobj",',
        '        "--",',
        '            "wrap-text",',
        '            "fixed-point-runner.txt",',
        "success_result = _run_stage_pair(",
        "stage_two_output.read_bytes() != stage_three_output.read_bytes()",
        "_validate_i386_relocatable(stage_two_output)",
        "failure_result = _run_stage_pair(",
        '"--definitely-invalid-option"',
        '"usage: cupidobj" not in failure_result.stderr',
    )
    repeated_cupidbuild_runner_fragments = {
        "*common_arguments(stage_two_manifest)": 2,
        "*common_arguments(stage_three_manifest)": 2,
        '            "wrap-text",': 2,
        '            "fixed-point-runner.txt",': 2,
        '"--definitely-invalid-option"': 2,
    }
    missing_cupidbuild_runner_fragments = [
        fragment
        for fragment in required_cupidbuild_runner_fragments
        if cupidbuild_runner_source.count(fragment)
        != repeated_cupidbuild_runner_fragments.get(fragment, 1)
    ]
    if (
        missing_cupidbuild_runner_fragments
        or cupidbuild_runner_source.count('        "cupidbuild",') != 2
    ):
        raise AuditError(
            "Cupid Toolchain fixed-point checked CupidObj runner behavior "
            f"differs: {missing_cupidbuild_runner_fragments!r}"
        )
    cupidbuild_cupidc_runner_helpers = [
        node
        for node in bootstrap_tree.body
        if isinstance(node, (ast.FunctionDef, ast.AsyncFunctionDef))
        and node.name == "_check_cupidbuild_cupidc_runner_behavior"
    ]
    if (
        len(cupidbuild_cupidc_runner_helpers) != 1
        or live_call_count(
            behavior_function,
            "_check_cupidbuild_cupidc_runner_behavior",
        )
        != 1
    ):
        raise AuditError(
            "Cupid Toolchain fixed-point checked CupidC runner call "
            "differs: Linux must call the helper once"
        )
    cupidbuild_cupidc_runner_source = source.segment(cupidbuild_cupidc_runner_helpers[0]) or ""
    required_cupidbuild_cupidc_runner_fragments = (
        'runner_root = behavior_root / "cupidc-runner"',
        "stage_two_manifest, stage_three_manifest = (",
        "_materialize_behavior_seed_pair(",
        "seed_inputs, runner_root, stage_two, stage_three",
        "*common_arguments(stage_two_manifest)",
        "*common_arguments(stage_three_manifest)",
        'valid_source = runner_root / "runner-valid.cc"',
        'invalid_source = runner_root / "runner-invalid.cc"',
        '        "--tool",',
        '        "cupidc",',
        '        "--",',
        "help_result = _run_stage_pair(",
        '"usage: cupidc" not in help_result.stdout',
        "success_result = _run_stage_pair(",
        '        "/runner-valid.cc",',
        "stage_two_output.read_bytes() != stage_three_output.read_bytes()",
        "_validate_i386_relocatable(stage_two_output)",
        "failure_result = _run_stage_pair(",
        '        "/runner-invalid.cc",',
        '"/runner-invalid.cc:1:" not in failure_result.stderr',
        "stage_two_failure.read_bytes() != sentinel",
        "stage_three_failure.read_bytes() != sentinel",
    )
    missing_cupidbuild_cupidc_runner_fragments = [
        fragment
        for fragment in required_cupidbuild_cupidc_runner_fragments
        if cupidbuild_cupidc_runner_source.count(fragment) != 1
    ]
    if (
        missing_cupidbuild_cupidc_runner_fragments
        or cupidbuild_cupidc_runner_source.count('        "cupidbuild",') != 3
        or live_call_count(
            cupidbuild_cupidc_runner_helpers[0], "_run_stage_pair"
        )
        != 3
        or live_call_count(
            cupidbuild_cupidc_runner_helpers[0], "_expect_status"
        )
        != 3
    ):
        raise AuditError(
            "Cupid Toolchain fixed-point checked CupidC runner behavior "
            f"differs: {missing_cupidbuild_cupidc_runner_fragments!r}"
        )
    cupidbuild_behavior_helpers = [
        node
        for node in bootstrap_tree.body
        if isinstance(node, (ast.FunctionDef, ast.AsyncFunctionDef))
        and node.name == "_check_cupidbuild_guarded_object_behavior"
    ]
    if (
        len(cupidbuild_behavior_helpers) != 1
        or live_call_count(
            behavior_function,
            "_check_cupidbuild_guarded_object_behavior",
        )
        != 1
    ):
        raise AuditError(
            "Cupid Toolchain fixed-point CupidBuild behavior differs: "
            "Linux must call the guarded object helper once"
        )
    cupidbuild_behavior_source = source.segment(cupidbuild_behavior_helpers[0]) or ""
    required_cupidbuild_behavior_fragments = (
        'source_name = "toolchain/hosted/i386-linux/start.asm"',
        "success_result = _run_stage_pair(",
        "stage_two_output.read_bytes() != stage_three_output.read_bytes()",
        "_validate_i386_relocatable(stage_two_output)",
        "stage_two_failure.write_bytes(sentinel)",
        "stage_three_failure.write_bytes(sentinel)",
        '        "toolchain/missing-candidate-source.asm",',
        "failure_result = _run_stage_pair(",
        "stage_two_failure.read_bytes() != sentinel",
        "stage_three_failure.read_bytes() != sentinel",
        'raw_operations = (\n        "assemble-bootloader",\n'
        '        "assemble-smp-trampoline",\n'
        '        "assemble-iso-pattern",\n    )',
        '("guarded-bootloader.asm", 2560)',
        '("guarded-smp-trampoline.S", 4096)',
        '("guarded-iso-pattern.asm", 4096)',
        "_CUPIDBUILD_ISO_PATTERN_BEHAVIOR_SOURCE",
        "        raw_result = _run_stage_pair(",
        "stage_two_raw.read_bytes() != stage_three_raw.read_bytes()",
        'operation == "assemble-iso-pattern"',
        "stage_two_raw.read_bytes() != bytes(range(256)) * 16",
        '"malformed-bootloader.asm"',
        '"malformed-iso-pattern.asm"',
        '"ISO pattern differs"',
        "malformed_raw_result = _run_stage_pair(",
        "diagnostic not in malformed_raw_result.stderr",
        "stage_two_raw_failure.read_bytes() != raw_sentinel",
        "stage_three_raw_failure.read_bytes() != raw_sentinel",
    )
    missing_cupidbuild_behavior_fragments = [
        fragment
        for fragment in required_cupidbuild_behavior_fragments
        if cupidbuild_behavior_source.count(fragment) != 1
    ]
    if (
        missing_cupidbuild_behavior_fragments
        or cupidbuild_behavior_source.count('        "cupidbuild",') != 4
    ):
        raise AuditError(
            "Cupid Toolchain fixed-point CupidBuild behavior differs: "
            f"{missing_cupidbuild_behavior_fragments!r}"
        )
    cupidbuild_jpeg_helpers = [
        node
        for node in bootstrap_tree.body
        if isinstance(node, (ast.FunctionDef, ast.AsyncFunctionDef))
        and node.name == "_check_cupidbuild_embed_jpeg_behavior"
    ]
    if (
        len(cupidbuild_jpeg_helpers) != 1
        or live_call_count(
            behavior_function,
            "_check_cupidbuild_embed_jpeg_behavior",
        )
        != 1
        or live_call_count(
            cupidbuild_jpeg_helpers[0],
            "_run_stage_pair",
        )
        != 2
    ):
        raise AuditError(
            "Cupid Toolchain fixed-point JPEG publication differs: "
            "Linux must call the helper once and the helper must compare "
            "both success and failure across stages"
        )
    cupidbuild_jpeg_source = source.segment(cupidbuild_jpeg_helpers[0]) or ""
    cupidbuild_jpeg_helper = cupidbuild_jpeg_helpers[0]
    cupidbuild_jpeg_parents = {
        child: parent
        for parent in ast.walk(cupidbuild_jpeg_helper)
        for child in ast.iter_child_nodes(parent)
    }
    cupidbuild_jpeg_status_calls = [
        node
        for node in ast.walk(cupidbuild_jpeg_helper)
        if isinstance(node, ast.Call)
        and isinstance(node.func, ast.Name)
        and node.func.id == "_expect_status"
        and not python_ast.is_statically_dead(
            node,
            cupidbuild_jpeg_helper,
            cupidbuild_jpeg_parents,
        )
    ]
    cupidbuild_jpeg_status_contract = {
        (
            call.args[0].id,
            call.args[1].value,
        )
        for call in cupidbuild_jpeg_status_calls
        if len(call.args) >= 2
        and isinstance(call.args[0], ast.Name)
        and isinstance(call.args[1], ast.Constant)
        and isinstance(call.args[1].value, int)
    }

    def live_jpeg_guard_with_fragments(
        error_fragment: str,
        *fragments: str,
    ) -> bool:
        for guard in ast.walk(cupidbuild_jpeg_helper):
            if not isinstance(guard, ast.If) or python_ast.is_statically_dead(
                guard,
                cupidbuild_jpeg_helper,
                cupidbuild_jpeg_parents,
            ):
                continue
            guard_source = (
                source.segment(guard.test) or ""
            )
            if not all(fragment in guard_source for fragment in fragments):
                continue
            for raised in guard.body:
                if isinstance(raised, ast.Raise) and error_fragment in (
                    source.segment(raised) or ""
                ):
                    return True
        return False

    cupidbuild_jpeg_success_guard = live_jpeg_guard_with_fragments(
        "CupidBuild JPEG output differs",
        "success_result.stdout",
        "success_result.stderr",
        "stage_two_output.read_bytes() != stage_three_output.read_bytes()",
    )
    cupidbuild_jpeg_failure_guard = live_jpeg_guard_with_fragments(
        "CupidBuild JPEG failure behavior differs",
        "failure_result.stdout",
        '"checked CupidObj failed" not in failure_result.stderr',
        "stage_two_failure.read_bytes() != sentinel",
        "stage_three_failure.read_bytes() != sentinel",
    )
    required_cupidbuild_jpeg_fragments = (
        'jpeg_root = behavior_root / "cupidbuild-jpeg"',
        "stage_two_manifest, stage_three_manifest = (",
        "_materialize_behavior_seed_pair(",
        "seed_inputs, jpeg_root, stage_two, stage_three",
        "*common_arguments(stage_two_manifest)",
        "*common_arguments(stage_three_manifest)",
        "asset.write_bytes(_CUPIDBUILD_JPEG_BEHAVIOR_PAYLOAD)",
        '        "embed-jpeg",',
        "success_result = _run_stage_pair(",
        "stage_two_output.read_bytes() != stage_three_output.read_bytes()",
        "_validate_i386_relocatable(stage_two_output)",
        'progressive_asset = jpeg_root / "progressive.jpg"',
        "stage_two_failure.write_bytes(sentinel)",
        "stage_three_failure.write_bytes(sentinel)",
        "failure_result = _run_stage_pair(",
        '"checked CupidObj failed" not in failure_result.stderr',
        "stage_two_failure.read_bytes() != sentinel",
        "stage_three_failure.read_bytes() != sentinel",
    )
    missing_cupidbuild_jpeg_fragments = [
        fragment
        for fragment in required_cupidbuild_jpeg_fragments
        if cupidbuild_jpeg_source.count(fragment)
        != (2 if fragment == '        "embed-jpeg",' else 1)
    ]
    if (
        missing_cupidbuild_jpeg_fragments
        or cupidbuild_jpeg_source.count('        "cupidbuild",') != 2
        or cupidbuild_jpeg_status_contract
        != {("success_result", 0), ("failure_result", 1)}
        or live_call_count(
            cupidbuild_jpeg_helper,
            "_validate_i386_relocatable",
        )
        != 1
        or not cupidbuild_jpeg_success_guard
        or not cupidbuild_jpeg_failure_guard
    ):
        raise AuditError(
            "Cupid Toolchain fixed-point JPEG publication behavior differs: "
            f"missing={missing_cupidbuild_jpeg_fragments!r}, "
            f"statuses={cupidbuild_jpeg_status_contract!r}, "
            f"success_guard={cupidbuild_jpeg_success_guard}, "
            f"failure_guard={cupidbuild_jpeg_failure_guard}"
        )
    cupidbuild_ksyms_helpers = [
        node
        for node in bootstrap_tree.body
        if isinstance(node, (ast.FunctionDef, ast.AsyncFunctionDef))
        and node.name == "_check_cupidbuild_generate_ksyms_behavior"
    ]
    if (
        len(cupidbuild_ksyms_helpers) != 1
        or live_call_count(
            behavior_function,
            "_check_cupidbuild_generate_ksyms_behavior",
        )
        != 1
        or live_call_count(
            cupidbuild_ksyms_helpers[0],
            "_run_stage_pair",
        )
        != 2
    ):
        raise AuditError(
            "Cupid Toolchain fixed-point kernel symbol publication differs: "
            "Linux must call the helper once and the helper must compare "
            "both success and failure across stages"
        )
    cupidbuild_ksyms_source = source.segment(cupidbuild_ksyms_helpers[0]) or ""
    required_cupidbuild_ksyms_fragments = (
        'ksyms_root = behavior_root / "cupidbuild-ksyms"',
        "stage_two_manifest, stage_three_manifest = (",
        "_materialize_behavior_seed_pair(",
        "seed_inputs, ksyms_root, stage_two, stage_three",
        "*common_arguments(stage_two_manifest)",
        "*common_arguments(stage_three_manifest)",
        "pass_one.write_bytes(elf_payload)",
        '        "generate-ksyms",',
        "success_result = _run_stage_pair(",
        "stage_two_output.read_bytes() != stage_three_output.read_bytes()",
        "b'__attribute__((section(\".ksyms\"), used, aligned(4)))'",
        'malformed.write_bytes(b"not an ELF image\\n")',
        "stage_two_failure.write_bytes(sentinel)",
        "stage_three_failure.write_bytes(sentinel)",
        "failure_result = _run_stage_pair(",
        '"checked CupidDis failed" not in failure_result.stderr',
        "stage_two_failure.read_bytes() != sentinel",
        "stage_three_failure.read_bytes() != sentinel",
    )
    missing_cupidbuild_ksyms_fragments = [
        fragment
        for fragment in required_cupidbuild_ksyms_fragments
        if cupidbuild_ksyms_source.count(fragment)
        != (2 if fragment == '        "generate-ksyms",' else 1)
    ]
    if (
        missing_cupidbuild_ksyms_fragments
        or cupidbuild_ksyms_source.count('        "cupidbuild",') != 2
        or cupidbuild_ksyms_source.count(
            "_expect_status(\n        success_result,\n        0,"
        )
        != 1
        or cupidbuild_ksyms_source.count(
            "_expect_status(\n        failure_result,\n        1,"
        )
        != 1
    ):
        raise AuditError(
            "Cupid Toolchain fixed-point kernel symbol publication behavior "
            f"differs: {missing_cupidbuild_ksyms_fragments!r}"
        )
    cupidbuild_typed_profile_helpers = [
        node
        for node in bootstrap_tree.body
        if isinstance(node, (ast.FunctionDef, ast.AsyncFunctionDef))
        and node.name == "_check_cupidbuild_generate_profile_behavior"
    ]
    cupidbuild_typed_profile_calls = [
        node
        for node in ast.walk(behavior_function)
        if isinstance(node, ast.Call)
        and isinstance(node.func, ast.Name)
        and node.func.id == "_check_cupidbuild_generate_profile_behavior"
    ]
    if (
        len(cupidbuild_typed_profile_helpers) != 1
        or len(cupidbuild_typed_profile_calls) != 1
        or len(cupidbuild_typed_profile_calls[0].args) != 8
        or not isinstance(cupidbuild_typed_profile_calls[0].args[1], ast.Name)
        or cupidbuild_typed_profile_calls[0].args[1].id
        != "profile_source_root"
        or not isinstance(cupidbuild_typed_profile_calls[0].args[-1], ast.Constant)
        or cupidbuild_typed_profile_calls[0].args[-1].value is not False
        or live_call_count(
            behavior_function,
            "_check_cupidbuild_generate_profile_behavior",
        )
        != 1
        or live_call_count(
            cupidbuild_typed_profile_helpers[0],
            "_run_stage_pair",
        )
        != 3
    ):
        raise AuditError(
            "Cupid Toolchain fixed-point typed profile publication differs: "
            "Linux must call the helper once and the helper must compare "
            "success, rollback, and safe missing-parent behavior across stages"
        )
    cupidbuild_typed_profile_source = source.segment(cupidbuild_typed_profile_helpers[0]) or ""
    required_cupidbuild_typed_profile_fragments = (
        'output_logical = Path("build/bootstrap/doom-cupidc-inputs.json")',
        "allow_clean_parent_creation: bool,",
        "def materialize(",
        "prepare_parent: bool",
        "_materialize_cupidbuild_profile_behavior_root(",
        '"cupidbuild-profile-stage-three-success"',
        '"cupidbuild-profile-stage-four-success"',
        '"cupidbuild-profile-stage-three-failure"',
        '"cupidbuild-profile-stage-four-failure"',
        '"cupidbuild-profile-stage-three-missing-parent"',
        '"cupidbuild-profile-stage-four-missing-parent"',
        '"cupid.doom-profile-inputs.v1"',
        'unlisted.write_text("int unlisted;\\n"',
        "success_result = _run_stage_pair(",
        "stage_two_output.read_bytes() != stage_three_output.read_bytes()",
        "failure_result = _run_stage_pair(",
        '"approved source cohort" not in failure_result.stderr',
        '"profile parent build component must already exist on POSIX"',
        "stage_two_failure.exists()",
        "stage_three_failure.exists()",
        '(stage_two_failure_root / "build").exists()',
        '(stage_three_failure_root / "build").exists()',
    )
    missing_cupidbuild_typed_profile_fragments = [
        fragment
        for fragment in required_cupidbuild_typed_profile_fragments
        if cupidbuild_typed_profile_source.count(fragment) != 1
    ]
    if (
        missing_cupidbuild_typed_profile_fragments
        or cupidbuild_typed_profile_source.count(
            '            "generate-profile-manifest",'
        )
        != 6
        or cupidbuild_typed_profile_source.count('        "cupidbuild",') != 3
        or cupidbuild_typed_profile_source.count(
            "_expect_status(\n        success_result,\n        0,"
        )
        != 1
        or cupidbuild_typed_profile_source.count(
            "_expect_status(\n        failure_result,\n        1,"
        )
        != 1
        or cupidbuild_typed_profile_source.count(
            "_expect_status(\n            missing_parent_result,\n            1,"
        )
        != 1
    ):
        raise AuditError(
            "Cupid Toolchain fixed-point typed profile publication behavior "
            f"differs: {missing_cupidbuild_typed_profile_fragments!r}"
        )


def _validate_profile_results(
    behavior_function: python_ast.Function,
    candidate_toolchain_links: tuple,
) -> dict[str, int]:
    expected_behavior_matrix = {
        "failure_cases": 66,
        "help_cases": 7,
        "success_cases": 73,
    }
    expected_profile_failures = {
        "truncated": "snapshot is truncated",
        "unsafe-path": "repository path is invalid",
        "case-collision": "header path has a case collision",
    }
    positive_profile_result: tuple[str, int] | None = None
    positive_profile_status: tuple[str, int, int] | None = None
    profile_failure_matrix: dict[str, str] | None = None
    profile_failure_loop: ast.For | None = None
    behavior_returns: list[object] = []
    for index, statement in enumerate(behavior_function.body):
        if isinstance(statement, ast.Assign) and len(statement.targets) == 1:
            target = statement.targets[0]
            call = statement.value
            if (
                isinstance(target, ast.Name)
                and isinstance(call, ast.Call)
                and isinstance(call.func, ast.Name)
                and call.func.id == "_run_stage_pair"
            ):
                string_arguments = [
                    node.value
                    for node in ast.walk(call)
                    if isinstance(node, ast.Constant)
                    and isinstance(node.value, str)
                ]
                if "profile-manifest" in string_arguments:
                    if (
                        string_arguments.count("profile-manifest") != 2
                        or string_arguments.count("cupidobj") != 1
                    ):
                        raise AuditError(
                            "Cupid Toolchain fixed-point profile behavior "
                            "differs: a profile case does not run both stages"
                        )
                    if positive_profile_result is not None:
                        raise AuditError(
                            "Cupid Toolchain fixed-point profile behavior "
                            "differs: the positive stage pair is not unique"
                        )
                    positive_profile_result = (target.id, index)
            if (
                isinstance(target, ast.Name)
                and target.id == "profile_failure_cases"
            ):
                if not isinstance(statement.value, (ast.Tuple, ast.List)):
                    profile_failure_matrix = None
                    continue
                parsed_failures: dict[str, str] = {}
                for entry in statement.value.elts:
                    if not isinstance(entry, (ast.Tuple, ast.List)):
                        parsed_failures = {}
                        break
                    if len(entry.elts) != 3:
                        parsed_failures = {}
                        break
                    name = entry.elts[0]
                    diagnostic = entry.elts[2]
                    if (
                        not isinstance(name, ast.Constant)
                        or not isinstance(name.value, str)
                        or not isinstance(diagnostic, ast.Constant)
                        or not isinstance(diagnostic.value, str)
                        or name.value in parsed_failures
                    ):
                        parsed_failures = {}
                        break
                    parsed_failures[name.value] = diagnostic.value
                profile_failure_matrix = parsed_failures
        if (
            isinstance(statement, ast.Expr)
            and isinstance(statement.value, ast.Call)
            and isinstance(statement.value.func, ast.Name)
            and statement.value.func.id == "_expect_status"
            and len(statement.value.args) >= 3
        ):
            result, status, label = statement.value.args[:3]
            if (
                isinstance(result, ast.Name)
                and isinstance(status, ast.Constant)
                and isinstance(status.value, int)
                and isinstance(label, ast.Constant)
                and isinstance(label.value, str)
                and label.value == "CupidObj profile manifest"
            ):
                positive_profile_status = (
                    result.id,
                    status.value,
                    index,
                )
        if (
            isinstance(statement, ast.For)
            and isinstance(statement.iter, ast.Name)
            and statement.iter.id == "profile_failure_cases"
        ):
            if profile_failure_loop is not None:
                raise AuditError(
                    "Cupid Toolchain fixed-point profile behavior differs: "
                    "the profile failure loop is not unique"
                )
            profile_failure_loop = statement
        if isinstance(statement, ast.Return):
            try:
                behavior_returns.append(ast.literal_eval(statement.value))
            except (TypeError, ValueError):
                resolved_return: dict[str, object] | None = None
                if isinstance(statement.value, ast.Dict):
                    resolved_return = {}
                    for key, value in zip(
                        statement.value.keys, statement.value.values
                    ):
                        if not (
                            isinstance(key, ast.Constant)
                            and isinstance(key.value, str)
                        ):
                            resolved_return = None
                            break
                        if (
                            isinstance(value, ast.Call)
                            and isinstance(value.func, ast.Name)
                            and value.func.id == "len"
                            and len(value.args) == 1
                            and isinstance(value.args[0], ast.Name)
                            and value.args[0].id == "tool_names"
                            and not value.keywords
                        ):
                            resolved_return[key.value] = len(
                                candidate_toolchain_links
                            )
                            continue
                        if (
                            isinstance(value, ast.BinOp)
                            and isinstance(value.op, ast.Add)
                            and isinstance(value.left, ast.Call)
                            and isinstance(value.left.func, ast.Name)
                            and value.left.func.id == "len"
                            and len(value.left.args) == 1
                            and isinstance(value.left.args[0], ast.Name)
                            and value.left.args[0].id == "tool_names"
                            and not value.left.keywords
                            and isinstance(value.right, ast.Constant)
                            and isinstance(value.right.value, int)
                        ):
                            resolved_return[key.value] = (
                                len(candidate_toolchain_links)
                                + value.right.value
                            )
                            continue
                        try:
                            resolved_return[key.value] = ast.literal_eval(
                                value
                            )
                        except (TypeError, ValueError):
                            resolved_return = None
                            break
                behavior_returns.append(resolved_return)

    if behavior_returns != [expected_behavior_matrix]:
        raise AuditError(
            "Cupid Toolchain fixed-point behavior matrix differs: "
            f"expected {expected_behavior_matrix!r}"
        )
    if profile_failure_matrix != expected_profile_failures:
        raise AuditError(
            "Cupid Toolchain fixed-point profile behavior differs: "
            "the profile failure matrix is incomplete"
        )
    if positive_profile_result is None or positive_profile_status is None:
        raise AuditError(
            "Cupid Toolchain fixed-point profile behavior differs: "
            "the positive profile stage pair is absent"
        )
    result_name, stage_pair_index = positive_profile_result
    status_result, positive_status, status_index = positive_profile_status
    positive_checks = [
        statement
        for statement in behavior_function.body[status_index + 1 :]
        if isinstance(statement, ast.If)
    ]
    positive_read_names = (
        {
            node.func.value.id
            for node in ast.walk(positive_checks[0].test)
            if isinstance(node, ast.Call)
            and isinstance(node.func, ast.Attribute)
            and node.func.attr == "read_bytes"
            and isinstance(node.func.value, ast.Name)
        }
        if positive_checks
        else set()
    )
    if (
        status_result != result_name
        or positive_status != 0
        or stage_pair_index >= status_index
        or not positive_checks
        or len(positive_read_names) < 2
    ):
        raise AuditError(
            "Cupid Toolchain fixed-point profile behavior differs: "
            "the positive case does not compare both staged outputs"
        )
    if profile_failure_loop is None:
        raise AuditError(
            "Cupid Toolchain fixed-point profile behavior differs: "
            "the profile failure loop is absent"
        )
    loop_target_names = [
        node.id
        for node in (
            profile_failure_loop.target.elts
            if isinstance(profile_failure_loop.target, (ast.Tuple, ast.List))
            else []
        )
        if isinstance(node, ast.Name)
    ]
    failure_stage_pairs: list[tuple[str, ast.Call]] = []
    failure_statuses: list[tuple[str, int]] = []
    failure_checks = [
        node for node in profile_failure_loop.body if isinstance(node, ast.If)
    ]
    for node in ast.walk(profile_failure_loop):
        if (
            isinstance(node, ast.Assign)
            and len(node.targets) == 1
            and isinstance(node.targets[0], ast.Name)
            and isinstance(node.value, ast.Call)
            and isinstance(node.value.func, ast.Name)
            and node.value.func.id == "_run_stage_pair"
        ):
            string_arguments = [
                child.value
                for child in ast.walk(node.value)
                if isinstance(child, ast.Constant)
                and isinstance(child.value, str)
            ]
            if "profile-manifest" in string_arguments:
                if (
                    string_arguments.count("profile-manifest") != 2
                    or string_arguments.count("cupidobj") != 1
                ):
                    raise AuditError(
                        "Cupid Toolchain fixed-point profile behavior differs: "
                        "the failure loop does not run both stages"
                    )
                failure_stage_pairs.append((node.targets[0].id, node.value))
        if (
            isinstance(node, ast.Call)
            and isinstance(node.func, ast.Name)
            and node.func.id == "_expect_status"
            and len(node.args) >= 2
            and isinstance(node.args[0], ast.Name)
            and isinstance(node.args[1], ast.Constant)
            and isinstance(node.args[1].value, int)
        ):
            failure_statuses.append((node.args[0].id, node.args[1].value))
    if (
        len(loop_target_names) != 3
        or len(failure_stage_pairs) != 1
        or failure_statuses != [(failure_stage_pairs[0][0], 1)]
        or len(failure_checks) != 1
    ):
        raise AuditError(
            "Cupid Toolchain fixed-point profile behavior differs: "
            "the failure cases are not one checked stage pair"
        )
    failure_check = failure_checks[0].test
    read_names = {
        node.func.value.id
        for node in ast.walk(failure_check)
        if isinstance(node, ast.Call)
        and isinstance(node.func, ast.Attribute)
        and node.func.attr == "read_bytes"
        and isinstance(node.func.value, ast.Name)
    }
    sentinel_count = sum(
        1
        for node in ast.walk(failure_check)
        if isinstance(node, ast.Name) and node.id == "sentinel"
    )
    diagnostic_count = sum(
        1
        for node in ast.walk(failure_check)
        if isinstance(node, ast.Name) and node.id == loop_target_names[2]
    )
    if len(read_names) < 2 or sentinel_count < 2 or diagnostic_count < 1:
        raise AuditError(
            "Cupid Toolchain fixed-point profile behavior differs: "
            "the failure loop does not diagnose and preserve both outputs"
        )
    return expected_behavior_matrix


def _validate_windows_commands(
    bootstrap_tree: ast.Module,
    source: python_ast.SourceText,
    live_call_count: CallCount,
) -> None:
    native_windows_function_names = (
        "_windows_imports",
        "_windows_build_plan",
        "_windows_link_arguments",
        "_build_windows_stage",
        "_build_native_windows_generation",
        "_compare_windows_stages",
        "_retarget_native_windows_behavior_seed",
        "_run_native_windows_behavior_checks",
    )
    native_windows_functions = {
        name: [
            statement
            for statement in bootstrap_tree.body
            if isinstance(statement, (ast.FunctionDef, ast.AsyncFunctionDef))
            and statement.name == name
        ]
        for name in native_windows_function_names
    }
    missing_native_windows_fragments: list[str] = []
    native_windows_sources: dict[str, str] = {}
    for name, functions in native_windows_functions.items():
        if len(functions) != 1:
            missing_native_windows_fragments.append(f"{name} must be unique")
            native_windows_sources[name] = ""
        else:
            native_windows_sources[name] = (
                source.segment(functions[0]) or ""
            )

    native_windows_fragment_contracts = {
        "_windows_imports": (
            'if tool_name == "cupidbuild":',
            "return WINDOWS_CUPIDBUILD_IMPORTS",
            'if tool_name in ("cupidasm", "cupidld"):',
            "return WINDOWS_LINKER_IMPORTS",
            "return WINDOWS_TOOL_IMPORTS",
        ),
        "_windows_build_plan": (
            'path = "/toolchain/hosted/i386-windows/runtime.cc"',
            '"publication_runtime.cc"',
            '"/toolchain/hosted/i386-windows/tool_start.asm"',
            '"publication_start.asm"',
            'raw_links = _require_object(linux_plan.get("links"), "build_plan.links")',
            'known_linux_objects = {"start", *source_names}',
            "native_order = list(linux_order)",
            'if tool_name in ("cupidasm", "cupidld"):',
            'elif tool_name == "cupidbuild":',
            '"cupidbuild_start.asm"',
            'linux_plan.get("include_arguments")',
            '"links": links',
        ),
        "_windows_link_arguments": (
            '"i386pe"',
            '"0x00401000"',
            '"_start"',
            'for selector in _windows_import_selectors(tool_name, utf8=utf8,\n        long_paths=long_paths, user_link_aliases=user_link_aliases,\n        observer_workers=observer_workers, generation_scheduler=generation_scheduler):',
            "objects[name] for name in link_order",
        ),
        "_build_windows_stage": (
            'producers["cupidc"]',
            'producers["cupidasm"]',
            'producers["cupidld"]',
            "_validate_i386_relocatable(object_path)\n"
            "        _certify_relocatable_code_anchors(\n"
            "            runner,\n"
            '            producers["cupiddis"],\n'
            "            object_path,\n"
            '            f"{stage_name} native CupidC for '
            '{logical_source}",\n'
            "        )\n"
            "        return name, object_path",
            "_validate_i386_relocatable(object_path)\n"
            "        _certify_relocatable_code_anchors(\n"
            "            runner,\n"
            '            producers["cupiddis"],\n'
            "            object_path,\n"
            '            f"{stage_name} native {name} startup",\n'
            "        )\n"
            "        objects[name] = object_path",
            'native_plan.get("links"), "Windows build plan links"',
            "tool_name, executable, objects, link_order",
            "_validate_static_i386_pe32(",
            "profile = _windows_plan_configuration(native_plan)",
            "_windows_profile_imports(tool_name, utf8=utf8, long_paths=long_paths,\n"
            "                user_link_aliases=user_link_aliases, observer_workers=profile.observer_workers,\n"
            "                generation_scheduler=profile.generation_scheduler)",
            'if profile.generation_scheduler and not first_checkout_stage:',
            '_sdk_generation_protocol_worker(runner, worker, "CUPWIN1\\n")',
            'return _build_native_windows_generation(runner, worker, source_root, stage_directory,',
            'if stage_directory.name in ("stage-three", "stage-four"):',
        ),
        "_build_native_windows_generation": (
            '_windows_generation_request(producers, native_plan)',
            'if worker != producer_root / "cupidbuild.exe":',
            '"sdk-generation", source_root, producer_root, stage_directory.name,',
            'if set(stage_directory.iterdir()) != expected',
            '_validate_i386_relocatable(path)',
            '_validate_static_i386_pe32(path, int(EXPECTED_WINDOWS_TARGET["entry"]),',
        ),
        "_compare_windows_stages": (
            "stage_three.objects[name].read_bytes()",
            "stage_four.objects[name].read_bytes()",
            "stage_three.tools[name].read_bytes()",
            "stage_four.tools[name].read_bytes()",
            '"all_equal": True',
            '"compared_generations": ["stage-three", "stage-four"]',
        ),
        "_retarget_native_windows_behavior_seed": (
            'seed_inputs.manifest.get("schema") '
            "!= PROMOTED_WINDOWS_SEED_SCHEMA",
            "document = json.loads(seed_inputs.manifest_bytes)",
            'provenance["native_build_plan_sha256"] = digest',
            'provenance["linux_candidate_build_plan_sha256"] = _build_plan_sha256(linux_plan)',
            'provenance["source_input_count"] = len(source_snapshot)',
            'provenance["source_snapshot_sha256"] = _source_snapshot_sha256(source_snapshot)',
            'digest != _build_plan_sha256(_windows_build_plan(linux_plan, utf8=utf8,\n        long_paths=long_paths, user_link_aliases=user_link_aliases,\n        observer_workers=observer_workers))',
            'if not source_snapshot:',

            "manifest_sha256=hashlib.sha256(manifest_bytes).hexdigest()",
            "artifact_bytes=seed_inputs.artifact_bytes",
            "tools=seed_inputs.tools",
        ),
        "_run_native_windows_behavior_checks": (
            "for tool_name in tool_names:",
            "_check_cupidbuild_cupidobj_runner_behavior(",
            "_check_cupidbuild_cupidc_runner_behavior(",
            "_check_cupidbuild_guarded_object_behavior(",
            "_check_cupidbuild_embed_jpeg_behavior(",
            "_check_cupidbuild_generate_ksyms_behavior(",
            "_check_cupidbuild_generate_profile_behavior(",
            "failure_result = _run_stage_pair(",
            '"--definitely-invalid-option"',
            "stage_two_object.read_bytes()",
            "stage_three_object.read_bytes()",
            'stage_two_binary.read_bytes() != b"\\xb8\\x34\\x12\\xc3"',
            "stage_three_binary.read_bytes()\n        != stage_two_binary.read_bytes()",
            "stage_two_wrapped.read_bytes()",
            "stage_three_wrapped.read_bytes()",
            'native_plan.get("links"), "Windows build plan links"',
            'raw_links.get("cupidasm")',
            "stage_two.objects,\n            link_order,",
            "stage_three.objects,\n            link_order,",
            "link_result = _run_stage_pair(",
            'stage_two.tools["cupidasm"].read_bytes()',
            'stage_three.tools["cupidasm"].read_bytes()',
            "_validate_static_i386_pe32(",
            '_windows_utf8_imports("cupidasm", long_paths=behavior_long_paths,\n            user_link_aliases=behavior_user_link_aliases) if behavior_utf8 else _windows_imports("cupidasm")',
            "behavior_seed_inputs = _retarget_native_windows_behavior_seed(\n"
            "        seed_inputs, _build_plan_sha256(native_plan),\n"
            "        behavior_linux_plan, behavior_source_snapshot,\n"
            "        utf8=behavior_utf8, long_paths=behavior_long_paths,\n"
            "        user_link_aliases=behavior_user_link_aliases,\n"
            "        observer_workers=behavior_profile.observer_workers,\n"
            "        parent_plan_seed=linux_seed_inputs,\n"
            "    )",
            "behavior_profile = _windows_plan_configuration(native_plan)",
            "behavior_utf8 = behavior_profile.utf8",
            "behavior_long_paths = behavior_profile.long_paths",
            "behavior_user_link_aliases = behavior_profile.user_link_aliases",
            "behavior_source_snapshot = capture_source_snapshot(\n"
            "        output_root, behavior_linux_plan, windows_utf8=behavior_utf8,\n"
            "        windows_long_paths=behavior_long_paths,\n"
            "        windows_user_link_aliases=behavior_user_link_aliases,\n"
            "        windows_observer_workers=behavior_profile.observer_workers,\n"
            "    )",
            'behavior_linux_plan = _checkout_build_plan(\n'
            '        _require_object(linux_seed_inputs.manifest.get("build_plan"), "build_plan"),\n'
            '        include_sdk_verifier=CUPIDBUILD_SDK_SOURCE_NAME in native_plan["links"]["cupidbuild"],\n'
            '    )',

        ),
    }
    for name, fragments in native_windows_fragment_contracts.items():
        source = native_windows_sources[name]
        missing_native_windows_fragments.extend(
            f"{name}: {fragment}"
            for fragment in fragments
            if source.count(fragment) != 1
        )
    if (
        "EXPECTED_INCLUDE_ARGUMENTS"
        in native_windows_sources["_windows_build_plan"]
    ):
        missing_native_windows_fragments.append(
            "_windows_build_plan: include arguments bypass the Linux plan"
        )
    if (
        native_windows_sources["_run_native_windows_behavior_checks"].count(
            "behavior_seed_inputs,"
        )
        != 11
    ):
        missing_native_windows_fragments.append(
            "_run_native_windows_behavior_checks: eleven checked CupidBuild "
            "operations use the plan-matched behavior seed"
        )

    behavior_functions = native_windows_functions[
        "_run_native_windows_behavior_checks"
    ]
    if len(behavior_functions) == 1:
        behavior_function = behavior_functions[0]
        if any(
            live_call_count(behavior_function, helper_name)
            != 1
            for helper_name in LINKED_CODE_POLICY_HELPERS
        ):
            raise AuditError(
                "Cupid Toolchain fixed-point linked-code policy calls "
                "differ: _run_native_windows_behavior_checks must call all "
                "three helpers once"
            )
        expected_native_windows_behavior = ast.parse(
            "{"
            "'failure_cases': len(tool_names) + 48, "
            "'help_cases': len(tool_names) + 1, "
            "'success_cases': len(tool_names) + 54"
            "}",
            mode="eval",
        ).body
        native_windows_behavior_returns = [
            statement.value
            for statement in behavior_function.body
            if isinstance(statement, ast.Return)
            and statement.value is not None
        ]
        if len(native_windows_behavior_returns) != 1 or ast.dump(
            native_windows_behavior_returns[0], include_attributes=False
        ) != ast.dump(
            expected_native_windows_behavior, include_attributes=False
        ):
            missing_native_windows_fragments.append(
                "_run_native_windows_behavior_checks: return fifty-four failure, "
                "seven help, and sixty success cases"
            )
        if (
            live_call_count(
                behavior_function,
                "_check_cupidbuild_cupidobj_runner_behavior",
            )
            != 1
        ):
            missing_native_windows_fragments.append(
                "_run_native_windows_behavior_checks: one live checked "
                "CupidObj runner call"
            )
        if (
            live_call_count(
                behavior_function,
                "_check_cupidbuild_cupidc_runner_behavior",
            )
            != 1
        ):
            missing_native_windows_fragments.append(
                "_run_native_windows_behavior_checks: one live checked "
                "CupidC runner call"
            )
        if (
            live_call_count(
                behavior_function,
                "_check_candidate_image_certification_behavior",
            )
            != 1
        ):
            missing_native_windows_fragments.append(
                "_run_native_windows_behavior_checks: one candidate image "
                "certification call"
            )
        if (
            live_call_count(
                behavior_function,
                "_check_cupidbuild_guarded_object_behavior",
            )
            != 1
        ):
            missing_native_windows_fragments.append(
                "_run_native_windows_behavior_checks: one guarded "
                "CupidBuild object call"
            )
        if (
            live_call_count(
                behavior_function,
                "_check_cupidbuild_embed_jpeg_behavior",
            )
            != 1
        ):
            missing_native_windows_fragments.append(
                "_run_native_windows_behavior_checks: one typed "
                "CupidBuild JPEG publication call"
            )
        if (
            live_call_count(
                behavior_function,
                "_check_cupidbuild_generate_ksyms_behavior",
            )
            != 1
        ):
            missing_native_windows_fragments.append(
                "_run_native_windows_behavior_checks: one typed "
                "CupidBuild kernel symbol publication call"
            )
        native_profile_calls = [
            node
            for node in ast.walk(behavior_function)
            if isinstance(node, ast.Call)
            and isinstance(node.func, ast.Name)
            and node.func.id == "_check_cupidbuild_generate_profile_behavior"
        ]
        if (
            live_call_count(
                behavior_function,
                "_check_cupidbuild_generate_profile_behavior",
            )
            != 1
            or len(native_profile_calls) != 1
            or len(native_profile_calls[0].args) != 8
            or not isinstance(native_profile_calls[0].args[1], ast.Name)
            or native_profile_calls[0].args[1].id != "profile_source_root"
            or not isinstance(native_profile_calls[0].args[-1], ast.Constant)
            or native_profile_calls[0].args[-1].value is not True
        ):
            missing_native_windows_fragments.append(
                "_run_native_windows_behavior_checks: one typed "
                "CupidBuild profile publication call"
            )
        behavior_parents = {
            child: parent
            for parent in ast.walk(behavior_function)
            for child in ast.iter_child_nodes(parent)
        }
        live_behavior_calls = (
            "help_result",
            "failure_result",
            "compile_result",
            "assembly_result",
            "disassembly_result",
            "wrap_result",
            "link_result",
        )
        for result_name in live_behavior_calls:
            matches = [
                node
                for node in ast.walk(behavior_function)
                if isinstance(node, ast.Assign)
                and len(node.targets) == 1
                and isinstance(node.targets[0], ast.Name)
                and node.targets[0].id == result_name
                and isinstance(node.value, ast.Call)
                and isinstance(node.value.func, ast.Name)
                and node.value.func.id == "_run_stage_pair"
                and not python_ast.is_statically_dead(
                    node, behavior_function, behavior_parents
                )
            ]
            if len(matches) != 1:
                missing_native_windows_fragments.append(
                    "_run_native_windows_behavior_checks: one live "
                    f"{result_name} stage-pair call"
                )
    if missing_native_windows_fragments:
        raise AuditError(
            "Cupid Toolchain native Windows fixed-point behavior differs: "
            f"{missing_native_windows_fragments!r}"
        )

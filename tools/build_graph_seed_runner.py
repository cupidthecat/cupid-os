## @file build_graph_seed_runner.py
#  @brief Check that the host comparison tools use the verified seed.
"""Inspect the Python wrappers for input capture, execution and publication.

The audit reads the wrappers as syntax trees so it can check their call
order and failure handling without running a compiler or writing an image.
"""

from __future__ import annotations

import ast
from pathlib import Path

if __package__:
    from .build_graph_features import AuditError
else:
    from build_graph_features import AuditError


RUNNER_FILES = (
    "tools/bootstrap_toolchain.py",
    "tools/cupidc_kernel_compile.py",
    "tools/cupidc_production_compile.py",
    "tools/cupidld_user_link.py",
    "tools/hostbuild.py",
)


def is_production_root(root: Path) -> bool:
    return all(
        (root / relative).is_file()
        for relative in (
            "Makefile",
            "toolchain/cupidobj.cc",
            "bootstrap/seeds/i386-linux/manifest.json",
        )
    ) and all(
        (root / relative).is_dir()
        for relative in (
            "kernel/doom/src",
            "user/examples",
        )
    )


def _read_checked_seed_runner_module(
    root: Path,
    relative: str,
) -> ast.Module:
    path = root / relative
    try:
        return ast.parse(path.read_text(encoding="utf-8"), filename=str(path))
    except (OSError, SyntaxError) as error:
        raise AuditError(
            f"checked-seed runner contract file is unavailable: {relative}: {error}"
        ) from error


def _checked_seed_function(
    tree: ast.Module,
    name: str,
    relative: str,
) -> ast.FunctionDef:
    functions = [
        node
        for node in tree.body
        if isinstance(node, ast.FunctionDef) and node.name == name
    ]
    if len(functions) != 1:
        raise AuditError(
            f"checked-seed runner contract changed in {relative}: "
            f"expected one {name} function"
        )
    function = functions[0]
    if function.decorator_list or any(
        isinstance(node, (ast.Yield, ast.YieldFrom))
        for node in ast.walk(function)
    ):
        raise AuditError(
            f"checked-seed runner contract changed in {relative}: "
            f"{name} is decorated or yields instead of running directly"
        )
    return function


def _validate_shared_seed_runner(
    tree: ast.Module,
    relative: str,
) -> None:
    function = _checked_seed_function(tree, "run_seed_tool", relative)
    provider_rebindings = [
        node
        for node in ast.walk(tree)
        if isinstance(node, ast.Name)
        and isinstance(node.ctx, (ast.Store, ast.Del))
        and node.id == "run_seed_tool"
    ]
    provider_namespace_mutations = [
        node
        for node in ast.walk(tree)
        if isinstance(node, ast.Call)
        and (
            (
                isinstance(node.func, ast.Name)
                and node.func.id
                in {
                    "globals",
                    "locals",
                    "exec",
                    "eval",
                    "setattr",
                    "delattr",
                    "__import__",
                }
            )
            or (
                isinstance(node.func, ast.Attribute)
                and node.func.attr
                in {"__setitem__", "__setattr__", "__delitem__"}
            )
        )
    ]
    if provider_rebindings or provider_namespace_mutations:
        raise AuditError(
            "checked-seed runner contract changed: exported runner authority "
            "is rebound dynamically"
        )
    keyword_defaults = {
        argument.arg: default
        for argument, default in zip(
            function.args.kwonlyargs,
            function.args.kw_defaults,
            strict=True,
        )
    }
    runner_default = keyword_defaults.get("runner")
    if not (
        isinstance(runner_default, ast.Constant)
        and runner_default.value is None
    ):
        raise AuditError(
            "checked-seed runner contract changed: runner is not one "
            "optional keyword-only injection"
        )

    nested = [
        statement
        for statement in function.body
        if isinstance(statement, ast.FunctionDef)
        and statement.name == "run_frozen"
    ]
    if len(nested) != 1:
        raise AuditError(
            "checked-seed runner contract changed: frozen execution helper "
            "is not unique"
        )
    run_frozen = nested[0]
    if run_frozen.decorator_list or any(
        isinstance(node, (ast.Yield, ast.YieldFrom))
        for node in ast.walk(run_frozen)
    ):
        raise AuditError(
            "checked-seed runner contract changed: frozen execution helper "
            "is decorated or yields"
        )
    body = run_frozen.body
    returns = [
        node for node in ast.walk(run_frozen) if isinstance(node, ast.Return)
    ]
    if len(returns) != 1 or returns[0] not in body:
        raise AuditError(
            "checked-seed runner contract changed: frozen execution has an "
            "alternate return path"
        )
    run_parents = {
        child: parent
        for parent in ast.walk(run_frozen)
        for child in ast.iter_child_nodes(parent)
    }
    seed_input_names = [
        node
        for node in ast.walk(run_frozen)
        if isinstance(node, ast.Name) and node.id == "seed_inputs"
    ]
    seed_input_load_parents = sorted(
        ast.unparse(run_parents[node])
        for node in seed_input_names
        if isinstance(node.ctx, ast.Load)
    )
    if seed_input_load_parents != [
        "seed_inputs.manifest_sha256",
        "seed_inputs.tools",
    ] or any(
        isinstance(node.ctx, (ast.Store, ast.Del)) for node in seed_input_names
    ):
        raise AuditError(
            "checked-seed runner contract changed: frozen seed capture is "
            "read or mutated outside its executable and manifest checks"
        )

    tool_runs = [
        node
        for node in ast.walk(function)
        if isinstance(node, ast.Call)
        and isinstance(node.func, ast.Attribute)
        and node.func.attr == "run"
    ]
    if (
        len(tool_runs) != 1
        or ast.unparse(tool_runs[0].func) != "active_runner.run"
    ):
        raise AuditError(
            "checked-seed runner contract changed: frozen dispatch has an "
            "unchecked tool execution path"
        )

    frozen_branches = [
        statement
        for statement in function.body
        if isinstance(statement, ast.If)
        and ast.unparse(statement.test) == "frozen_seed is not None"
    ]
    if not (
        len(frozen_branches) == 1
        and not frozen_branches[0].orelse
        and len(frozen_branches[0].body) == 1
        and isinstance(frozen_branches[0].body[0], ast.Return)
        and ast.unparse(frozen_branches[0].body[0].value)
        == "run_frozen(frozen_seed)"
    ):
        raise AuditError(
            "checked-seed runner contract changed: supplied frozen capture "
            "does not enter the checked helper directly"
        )
    frozen_calls = [
        node
        for node in ast.walk(function)
        if isinstance(node, ast.Call)
        and ast.unparse(node.func) == "run_frozen"
    ]
    if sorted(ast.unparse(call) for call in frozen_calls) != [
        "run_frozen(freeze_seed_inputs(manifest_path, Path(temporary)))",
        "run_frozen(frozen_seed)",
    ]:
        raise AuditError(
            "checked-seed runner contract changed: frozen capture dispatch "
            "has another route"
        )
    fallback_paths = [
        statement
        for statement in function.body
        if isinstance(statement, ast.With)
        and len(statement.items) == 1
        and ast.unparse(statement.items[0].context_expr).startswith(
            "tempfile.TemporaryDirectory("
        )
    ]
    if not (
        len(fallback_paths) == 1
        and len(fallback_paths[0].body) == 1
        and isinstance(fallback_paths[0].body[0], ast.Return)
        and ast.unparse(fallback_paths[0].body[0].value)
        == "run_frozen(freeze_seed_inputs(manifest_path, Path(temporary)))"
    ):
        raise AuditError(
            "checked-seed runner contract changed: new seed capture does not "
            "enter the checked helper directly"
        )

    def store_count(name: str) -> int:
        return sum(
            isinstance(node, ast.Name)
            and isinstance(node.ctx, ast.Store)
            and node.id == name
            for node in ast.walk(run_frozen)
        )

    for name in ("executable", "active_runner", "result", "live_seed"):
        if store_count(name) != 1:
            raise AuditError(
                "checked-seed runner contract changed: "
                f"{name} is not one immutable execution binding"
            )

    def direct_index(predicate) -> int:
        matches = [
            index
            for index, statement in enumerate(body)
            if predicate(statement)
        ]
        if len(matches) != 1:
            raise AuditError(
                "checked-seed runner contract changed: execution and live "
                "cohort checks are not one ordered path"
            )
        return matches[0]

    executable_index = direct_index(
        lambda statement: (
            isinstance(statement, ast.Try)
            and len(statement.body) == 1
            and ast.unparse(statement.body[0])
            == "executable = seed_inputs.tools[tool_name]"
        )
    )
    runner_index = direct_index(
        lambda statement: (
            isinstance(statement, ast.Assign)
            and ast.unparse(statement)
            == "active_runner = runner if runner is not None else ToolRunner(root)"
        )
    )
    execution_index = direct_index(
        lambda statement: (
            isinstance(statement, ast.Try)
            and len(statement.body) == 1
            and ast.unparse(statement.body[0])
            == "result = active_runner.run(executable, arguments, timeout)"
        )
    )
    live_index = direct_index(
        lambda statement: (
            isinstance(statement, ast.Try)
            and len(statement.body) == 1
            and ast.unparse(statement.body[0])
            == "live_seed = _load_seed_inputs(manifest_path, None)"
        )
    )
    comparison_index = direct_index(
        lambda statement: (
            isinstance(statement, ast.If)
            and ast.unparse(statement.test)
            == "live_seed.manifest_sha256 != seed_inputs.manifest_sha256"
            and not statement.orelse
            and len(statement.body) == 1
            and isinstance(statement.body[0], ast.Raise)
            and isinstance(statement.body[0].exc, ast.Call)
            and ast.unparse(statement.body[0].exc.func) == "BootstrapError"
        )
    )
    return_index = direct_index(
        lambda statement: (
            isinstance(statement, ast.Return)
            and ast.unparse(statement.value) == "result"
        )
    )
    for checked_try in (body[execution_index], body[live_index]):
        if any(
            not handler.body or not isinstance(handler.body[-1], ast.Raise)
            for handler in checked_try.handlers
        ):
            raise AuditError(
                "checked-seed runner contract changed: execution or live "
                "cohort failure does not raise"
            )
    if not (
        executable_index
        < runner_index
        < execution_index
        < live_index
        < comparison_index
        < return_index
    ):
        raise AuditError(
            "checked-seed runner contract changed: live cohort validation "
            "does not precede success"
        )


def _validate_checked_seed_wrapper(
    tree: ast.Module,
    relative: str,
    function_name: str,
    tool_name: str,
    runner_name: str,
    publication_call: str,
    native_split: bool,
    guard_tool_name: str | None = None,
) -> None:
    dynamic_namespace_calls = [
        node
        for node in ast.walk(tree)
        if isinstance(node, ast.Call)
        and (
            (
                isinstance(node.func, ast.Name)
                and node.func.id
                in {
                    "globals",
                    "locals",
                    "exec",
                    "eval",
                    "setattr",
                    "delattr",
                    "__import__",
                }
            )
            or (
                isinstance(node.func, ast.Attribute)
                and node.func.attr
                in {"__setitem__", "__setattr__", "__delitem__"}
            )
        )
    ]
    expected_imports = ["bootstrap_toolchain", "tools.bootstrap_toolchain"]

    def imported_modules(name: str) -> list[str | None]:
        return [
            node.module
            for node in ast.walk(tree)
            if isinstance(node, ast.ImportFrom)
            for imported in node.names
            if imported.name == name and imported.asname is None
        ]

    protected_names = {"run_seed_tool", "freeze_seed_inputs"}
    protected_rebindings = [
        node
        for node in ast.walk(tree)
        if (
            isinstance(node, ast.Name)
            and isinstance(node.ctx, (ast.Store, ast.Del))
            and node.id in protected_names
        )
        or (
            isinstance(
                node, (ast.FunctionDef, ast.AsyncFunctionDef, ast.ClassDef)
            )
            and node.name in protected_names
        )
    ]
    if (
        sorted(imported_modules("run_seed_tool")) != expected_imports
        or sorted(imported_modules("freeze_seed_inputs")) != expected_imports
        or protected_rebindings
        or dynamic_namespace_calls
    ):
        raise AuditError(
            f"checked-seed runner contract changed in {relative}: "
            "seed capture or runner is not the shared imported authority"
        )
    function = _checked_seed_function(tree, function_name, relative)
    if any(
        isinstance(node, (ast.Return, ast.Yield, ast.YieldFrom))
        for node in ast.walk(function)
    ):
        raise AuditError(
            f"checked-seed runner contract changed in {relative}: "
            "production wrapper has an early return or generator yield"
        )
    calls = [
        node
        for node in ast.walk(function)
        if isinstance(node, ast.Call)
        and isinstance(node.func, ast.Name)
        and node.func.id == "run_seed_tool"
    ]
    expected_call_count = 2 if guard_tool_name is not None else 1
    if len(calls) != expected_call_count:
        raise AuditError(
            f"checked-seed runner contract changed in {relative}: "
            f"{function_name} has an unexpected checked tool count"
        )
    matching_calls = [
        call
        for call in calls
        if len(call.args) >= 3 and ast.unparse(call.args[2]) == repr(tool_name)
    ]
    if len(matching_calls) != 1:
        raise AuditError(
            f"checked-seed runner contract changed in {relative}: "
            f"{tool_name} invocation is not unique"
        )
    call = matching_calls[0]
    expected_arguments = [
        "manifest_path",
        "root",
        repr(tool_name),
        "arguments",
    ]
    if [ast.unparse(argument) for argument in call.args] != expected_arguments:
        raise AuditError(
            f"checked-seed runner contract changed in {relative}: "
            "tool invocation arguments differ"
        )
    keywords = {
        keyword.arg: ast.unparse(keyword.value)
        for keyword in call.keywords
        if keyword.arg is not None
    }
    if keywords != {
        "timeout": "timeout",
        "frozen_seed": "seed_inputs",
        "runner": runner_name,
    }:
        raise AuditError(
            f"checked-seed runner contract changed in {relative}: "
            "caller-owned capture or runner forwarding differs"
        )

    parents = {
        child: parent
        for parent in ast.walk(function)
        for child in ast.iter_child_nodes(parent)
    }
    guard_call = None
    guard_assignment = None
    if guard_tool_name is not None:
        guard_calls = [
            candidate
            for candidate in calls
            if len(candidate.args) >= 3
            and ast.unparse(candidate.args[2]) == repr(guard_tool_name)
        ]
        if len(guard_calls) != 1:
            raise AuditError(
                f"checked-seed runner contract changed in {relative}: "
                f"{guard_tool_name} invocation is not unique"
            )
        guard_call = guard_calls[0]
        if [ast.unparse(argument) for argument in guard_call.args] != [
            "manifest_path",
            "root",
            repr(guard_tool_name),
            "('--require-known', '--require-local-targets', "
            "'--require-code-anchors', temporary_output)",
        ]:
            raise AuditError(
                f"checked-seed runner contract changed in {relative}: "
                "publication guard arguments differ"
            )
        guard_keywords = {
            keyword.arg: ast.unparse(keyword.value)
            for keyword in guard_call.keywords
            if keyword.arg is not None
        }
        if guard_keywords != {
            "timeout": "timeout",
            "frozen_seed": "seed_inputs",
            "runner": runner_name,
        }:
            raise AuditError(
                f"checked-seed runner contract changed in {relative}: "
                "publication guard does not share the frozen runner"
            )
        guard_assignment = parents.get(guard_call)
        if not (
            isinstance(guard_assignment, ast.Assign)
            and len(guard_assignment.targets) == 1
            and ast.unparse(guard_assignment.targets[0]) == "inspected"
        ):
            raise AuditError(
                f"checked-seed runner contract changed in {relative}: "
                "publication guard result is not retained"
            )
        guard_try = parents.get(guard_assignment)
        guard_branch = parents.get(guard_try)
        if not (
            isinstance(guard_try, ast.Try)
            and guard_assignment in guard_try.body
            and isinstance(guard_branch, ast.If)
            and ast.unparse(guard_branch.test) == "native_snapshot is None"
            and guard_try in guard_branch.body
        ):
            raise AuditError(
                f"checked-seed runner contract changed in {relative}: "
                "publication guard is conditionally unreachable"
            )

        guard_checks = {
            ast.unparse(statement.test): statement
            for statement in guard_branch.body
            if isinstance(statement, ast.If)
        }
        for expected_test in (
            "inspected.returncode != 0",
            "inspected.stdout",
            "inspected.stderr",
        ):
            statement = guard_checks.get(expected_test)
            if (
                statement is None
                or not statement.body
                or not isinstance(statement.body[-1], ast.Raise)
            ):
                raise AuditError(
                    f"checked-seed runner contract changed in {relative}: "
                    "publication guard result is not checked"
                )

        capture_calls = [
            node
            for node in ast.walk(function)
            if isinstance(node, ast.Call)
            and ast.unparse(node.func) == "_capture_private_candidate"
        ]
        capture_assignments = {
            ast.unparse(parent.targets[0]): (candidate, parent)
            for candidate in capture_calls
            if isinstance((parent := parents.get(candidate)), ast.Assign)
            and len(parent.targets) == 1
        }
        initial_capture = capture_assignments.get(
            "(candidate_payload, candidate_identity)"
        )
        inspected_capture = capture_assignments.get(
            "(inspected_payload, inspected_identity)"
        )
        if (
            len(capture_calls) != 2
            or initial_capture is None
            or inspected_capture is None
            or [ast.unparse(arg) for arg in initial_capture[0].args]
            != [
                "temporary_output",
                repr("CupidLD candidate changed before validation"),
            ]
            or [ast.unparse(arg) for arg in inspected_capture[0].args]
            != [
                "temporary_output",
                repr("CupidDis candidate changed while it was inspected"),
            ]
            or inspected_capture[1] not in guard_branch.body
        ):
            raise AuditError(
                f"checked-seed runner contract changed in {relative}: "
                "publication candidate capture differs"
            )

        validation_calls = [
            node
            for node in ast.walk(function)
            if isinstance(node, ast.Call)
            and ast.unparse(node.func) == "validate_user_executable_bytes"
            and [ast.unparse(arg) for arg in node.args]
            == ["candidate_payload"]
        ]
        candidate_comparison = guard_checks.get(
            "inspected_identity != candidate_identity or "
            "inspected_payload != candidate_payload"
        )
        publication_writes = [
            node
            for node in ast.walk(function)
            if isinstance(node, ast.Call)
            and ast.unparse(node)
            == "publication_output.write_bytes(candidate_payload)"
        ]
        if (
            len(validation_calls) != 1
            or candidate_comparison is None
            or not candidate_comparison.body
            or not isinstance(candidate_comparison.body[-1], ast.Raise)
            or len(publication_writes) != 1
            or not initial_capture[0].lineno
            < validation_calls[0].lineno
            < guard_call.lineno
            < inspected_capture[0].lineno
            < candidate_comparison.lineno
            < publication_writes[0].lineno
        ):
            raise AuditError(
                f"checked-seed runner contract changed in {relative}: "
                "validated inspection bytes are not frozen for publication"
            )

    assignment = parents.get(call)
    if not (
        isinstance(assignment, ast.Assign)
        and len(assignment.targets) == 1
        and ast.unparse(assignment.targets[0]) == "result"
    ):
        raise AuditError(
            f"checked-seed runner contract changed in {relative}: "
            "checked result is not the accepted tool result"
        )

    result_store_count = sum(
        isinstance(node, ast.Name)
        and isinstance(node.ctx, ast.Store)
        and node.id == "result"
        for node in ast.walk(function)
    )
    expected_result_stores = 2 if native_split else 1
    if result_store_count != expected_result_stores:
        raise AuditError(
            f"checked-seed runner contract changed in {relative}: "
            "tool result has an unchecked replacement binding"
        )

    execution_try: ast.Try | None = None
    if native_split:
        branch = parents.get(assignment)
        if not (
            isinstance(branch, ast.If)
            and ast.unparse(branch.test) == "native_snapshot is not None"
            and assignment in branch.orelse
        ):
            raise AuditError(
                f"checked-seed runner contract changed in {relative}: "
                "native and checked execution paths are not distinct"
            )
        branch_parent = parents.get(branch)
        if not (
            isinstance(branch_parent, ast.Try) and branch in branch_parent.body
        ):
            raise AuditError(
                f"checked-seed runner contract changed in {relative}: "
                "checked execution is nested below another control path"
            )
        execution_try = branch_parent
    else:
        assignment_parent = parents.get(assignment)
        if not (
            isinstance(assignment_parent, ast.Try)
            and assignment in assignment_parent.body
        ):
            raise AuditError(
                f"checked-seed runner contract changed in {relative}: "
                "checked execution is not the direct kernel execution path"
            )
        execution_try = assignment_parent

    current = parents.get(execution_try)
    while current is not None and current is not function:
        if isinstance(
            current,
            (
                ast.If,
                ast.For,
                ast.AsyncFor,
                ast.While,
                ast.Match,
                ast.ExceptHandler,
                ast.Lambda,
                ast.FunctionDef,
                ast.AsyncFunctionDef,
            ),
        ):
            raise AuditError(
                f"checked-seed runner contract changed in {relative}: "
                "checked execution is conditionally unreachable"
            )
        current = parents.get(current)

    freeze_calls = [
        node
        for node in ast.walk(function)
        if isinstance(node, ast.Call)
        and isinstance(node.func, ast.Name)
        and node.func.id == "freeze_seed_inputs"
    ]
    publication_calls = [
        node
        for node in ast.walk(function)
        if isinstance(node, ast.Call)
        and ast.unparse(node.func) == publication_call
    ]
    publication_references = [
        node
        for node in ast.walk(function)
        if isinstance(node, (ast.Name, ast.Attribute))
        and ast.unparse(node) == publication_call
    ]
    alternate_publications = [
        node
        for node in ast.walk(function)
        if isinstance(node, ast.Call)
        and node not in publication_calls
        and ast.unparse(node)
        not in {
            "temporary_input.write_bytes(source_payload)",
            "publication_output.write_bytes(candidate_payload)",
        }
        and (
            (isinstance(node.func, ast.Name) and node.func.id == "open")
            or (
                isinstance(node.func, ast.Attribute)
                and node.func.attr
                in {
                    "replace",
                    "rename",
                    "move",
                    "copy",
                    "copy2",
                    "copyfile",
                    "write",
                    "write_bytes",
                    "write_text",
                    "writelines",
                    "link",
                    "symlink",
                    "hardlink_to",
                    "symlink_to",
                    "touch",
                }
            )
        )
    ]
    seed_store_count = sum(
        isinstance(node, ast.Name)
        and isinstance(node.ctx, ast.Store)
        and node.id == "seed_inputs"
        for node in ast.walk(function)
    )
    seed_loads = [
        node
        for node in ast.walk(function)
        if isinstance(node, ast.Name)
        and isinstance(node.ctx, ast.Load)
        and node.id == "seed_inputs"
    ]
    freeze_assignment = (
        parents.get(freeze_calls[0]) if len(freeze_calls) == 1 else None
    )
    if (
        len(freeze_calls) != 1
        or not isinstance(freeze_assignment, ast.Assign)
        or len(freeze_assignment.targets) != 1
        or ast.unparse(freeze_assignment.targets[0]) != "seed_inputs"
        or seed_store_count != 1
        or len(seed_loads) != expected_call_count
        or any(
            not isinstance(parents.get(seed_load), ast.keyword)
            or parents[seed_load].arg != "frozen_seed"
            for seed_load in seed_loads
        )
        or len(publication_calls) != 1
        or len(publication_references) != 1
        or publication_references[0] is not publication_calls[0].func
        or (
            guard_call is not None
            and ast.unparse(publication_calls[0])
            != "os.replace(publication_output, output)"
        )
        or alternate_publications
        or not freeze_calls[0].lineno
        < call.lineno
        < publication_calls[0].lineno
        or (
            guard_call is not None
            and not call.lineno
            < guard_call.lineno
            < publication_calls[0].lineno
        )
    ):
        raise AuditError(
            f"checked-seed runner contract changed in {relative}: "
            "freeze, execution, and publication order differs"
        )

    publication_expression = parents.get(publication_calls[0])
    if not (
        isinstance(publication_expression, ast.Expr)
        and publication_expression.value is publication_calls[0]
    ):
        raise AuditError(
            f"checked-seed runner contract changed in {relative}: "
            "publication is not one direct statement"
        )
    for checked_try in (
        node for node in ast.walk(function) if isinstance(node, ast.Try)
    ):
        if any(
            not handler.body or not isinstance(handler.body[-1], ast.Raise)
            for handler in checked_try.handlers
        ):
            raise AuditError(
                f"checked-seed runner contract changed in {relative}: "
                "production wrapper suppresses a transaction failure"
            )
    child: ast.AST = publication_expression
    current = parents.get(child)
    while current is not None and current is not function:
        if isinstance(current, ast.Try) and child not in current.body:
            raise AuditError(
                f"checked-seed runner contract changed in {relative}: "
                "publication is outside the successful try body"
            )
        if isinstance(
            current,
            (
                ast.If,
                ast.For,
                ast.AsyncFor,
                ast.While,
                ast.Match,
                ast.ExceptHandler,
                ast.Lambda,
                ast.FunctionDef,
                ast.AsyncFunctionDef,
            ),
        ):
            raise AuditError(
                f"checked-seed runner contract changed in {relative}: "
                "publication is conditionally reachable"
            )
        child = current
        current = parents.get(current)


def _validate_checked_code_publication(
    tree: ast.Module,
    relative: str,
) -> None:
    function = _checked_seed_function(tree, "validate_code", relative)
    parents = {
        child: parent
        for parent in ast.walk(function)
        for child in ast.iter_child_nodes(parent)
    }
    runner_calls = [
        node
        for node in ast.walk(function)
        if isinstance(node, ast.Call)
        and isinstance(node.func, ast.Name)
        and node.func.id == "run_seed_tool"
    ]
    assignments: dict[str, tuple[ast.Assign, ast.Call]] = {}
    for call in runner_calls:
        assignment = parents.get(call)
        if not (
            isinstance(assignment, ast.Assign)
            and assignment.value is call
            and len(assignment.targets) == 1
            and isinstance(assignment.targets[0], ast.Name)
        ):
            continue
        assignments[assignment.targets[0].id] = (assignment, call)
    if len(runner_calls) != 3 or set(assignments) != {
        "result",
        "linked_validation",
        "flattened",
    }:
        raise AuditError(
            "checked-seed runner contract changed in tools/hostbuild.py: "
            "code publication does not have one broad disassembly, one linked "
            "target validation, and one flattening call"
        )

    def positional(call: ast.Call) -> list[str]:
        return [ast.unparse(argument) for argument in call.args]

    broad_assignment, broad_call = assignments["result"]
    linked_assignment, linked_call = assignments["linked_validation"]
    flat_assignment, flat_call = assignments["flattened"]
    if positional(broad_call) != [
        "live_seed_manifest",
        "private_root",
        "'cupiddis'",
        "('--require-known', *logical_paths)",
    ]:
        raise AuditError(
            "checked-seed runner contract changed in tools/hostbuild.py: "
            "broad code validation arguments differ"
        )
    if positional(linked_call) != [
        "live_seed_manifest",
        "private_root",
        "'cupiddis'",
        "('--require-known', '--require-local-targets', "
        "'--require-code-anchors', "
        "'kernel/kernel.elf.pass1', 'kernel/kernel.elf')",
    ]:
        raise AuditError(
            "checked-seed runner contract changed in tools/hostbuild.py: "
            "linked kernel code validation arguments differ"
        )
    if positional(flat_call) != [
        "live_seed_manifest",
        "private_root",
        "'cupidobj'",
        "('flat', 'kernel/kernel.elf', '-o', candidate_output.logical)",
    ]:
        raise AuditError(
            "checked-seed runner contract changed in tools/hostbuild.py: "
            "kernel flattening arguments differ"
        )
    linked_keywords = {
        keyword.arg: ast.unparse(keyword.value)
        for keyword in linked_call.keywords
        if keyword.arg is not None
    }
    flat_keywords = {
        keyword.arg: ast.unparse(keyword.value)
        for keyword in flat_call.keywords
        if keyword.arg is not None
    }
    if linked_keywords != {"timeout": "600", "frozen_seed": "frozen_seed"} or (
        flat_keywords != {"timeout": "300", "frozen_seed": "frozen_seed"}
    ):
        raise AuditError(
            "checked-seed runner contract changed in tools/hostbuild.py: "
            "linked validation and flattening do not share the frozen seed"
        )

    broad_keywords = [
        (keyword.arg, ast.unparse(keyword.value))
        for keyword in broad_call.keywords
    ]
    if broad_keywords != [
        ("timeout", "300"),
        (
            None,
            "{'frozen_seed': frozen_seed} if frozen_seed is not None else {}",
        ),
    ]:
        raise AuditError(
            "checked-seed runner contract changed in tools/hostbuild.py: "
            "broad validation does not use the output transaction's frozen seed"
        )

    def require_unconditional_success_path(node: ast.AST) -> None:
        child: ast.AST = node
        current = parents.get(child)
        while current is not None and current is not function:
            if isinstance(
                current,
                (
                    ast.If,
                    ast.For,
                    ast.AsyncFor,
                    ast.While,
                    ast.Match,
                    ast.ExceptHandler,
                    ast.Lambda,
                    ast.FunctionDef,
                    ast.AsyncFunctionDef,
                ),
            ):
                raise AuditError(
                    "checked-seed runner contract changed in tools/hostbuild.py: "
                    "code validation or flattening is conditionally unreachable"
                )
            if isinstance(current, (ast.With, ast.AsyncWith)):
                allowed_exit_stack = (
                    isinstance(current, ast.With)
                    and len(current.items) == 1
                    and isinstance(current.items[0].context_expr, ast.Call)
                    and isinstance(
                        current.items[0].context_expr.func,
                        ast.Name,
                    )
                    and current.items[0].context_expr.func.id == "ExitStack"
                    and not current.items[0].context_expr.args
                    and not current.items[0].context_expr.keywords
                    and isinstance(current.items[0].optional_vars, ast.Name)
                    and current.items[0].optional_vars.id == "stack"
                )
                if not allowed_exit_stack:
                    raise AuditError(
                        "checked-seed runner contract changed in "
                        "tools/hostbuild.py: code validation or flattening "
                        "moved under an unproved context manager"
                    )
            if isinstance(current, (ast.Try, ast.TryStar)):
                handlers_reraise = current.handlers and all(
                    len(handler.body) == 1
                    and isinstance(handler.body[0], ast.Raise)
                    for handler in current.handlers
                )
                if (
                    child not in current.body
                    or current.orelse
                    or current.finalbody
                    or not handlers_reraise
                ):
                    raise AuditError(
                        "checked-seed runner contract changed in "
                        "tools/hostbuild.py: code validation or flattening "
                        "moved onto a suppressible path"
                    )
            child = current
            current = parents.get(current)

    for assignment in (broad_assignment, linked_assignment, flat_assignment):
        require_unconditional_success_path(assignment)

    result_guards = {
        ast.unparse(node.test): node
        for node in ast.walk(function)
        if isinstance(node, ast.If)
        and node.lineno > linked_assignment.lineno
        and node.lineno < flat_assignment.lineno
    }
    if not {
        "linked_validation.stdout",
        "linked_validation.returncode != 0",
    }.issubset(result_guards) or not (
        broad_assignment.lineno
        < linked_assignment.lineno
        < flat_assignment.lineno
    ):
        raise AuditError(
            "checked-seed runner contract changed in tools/hostbuild.py: "
            "linked validation is not accepted before kernel flattening"
        )

    stdout_guard = result_guards["linked_validation.stdout"]
    status_guard = result_guards["linked_validation.returncode != 0"]
    require_unconditional_success_path(stdout_guard)
    require_unconditional_success_path(status_guard)
    if not (
        len(stdout_guard.body) == 1
        and isinstance(stdout_guard.body[0], ast.Raise)
        and len(status_guard.body) == 1
        and isinstance(status_guard.body[0], ast.Return)
    ):
        raise AuditError(
            "checked-seed runner contract changed in tools/hostbuild.py: "
            "linked validation output or status does not block flattening"
        )

    linked_try = parents.get(linked_assignment)
    if not (
        isinstance(linked_try, ast.Try)
        and len(linked_try.handlers) == 1
        and isinstance(linked_try.handlers[0].type, ast.Name)
        and linked_try.handlers[0].type.id == "BootstrapError"
        and len(linked_try.handlers[0].body) == 1
        and isinstance(linked_try.handlers[0].body[0], ast.Raise)
    ):
        raise AuditError(
            "checked-seed runner contract changed in tools/hostbuild.py: "
            "linked validation runner failures do not block flattening"
        )

    drift_calls: dict[str, ast.Call] = {}
    for node in ast.walk(function):
        if not (
            isinstance(node, ast.Call)
            and isinstance(node.func, ast.Name)
            and node.func.id
            in {
                "_require_code_inputs_unchanged",
                "_require_code_seed_inputs_unchanged",
            }
            and linked_assignment.lineno < node.lineno < flat_assignment.lineno
        ):
            continue
        drift_calls[node.func.id] = node
    if set(drift_calls) != {
        "_require_code_inputs_unchanged",
        "_require_code_seed_inputs_unchanged",
    }:
        raise AuditError(
            "checked-seed runner contract changed in tools/hostbuild.py: "
            "linked validation drift guards are incomplete"
        )
    input_drift = drift_calls["_require_code_inputs_unchanged"]
    seed_drift = drift_calls["_require_code_seed_inputs_unchanged"]
    require_unconditional_success_path(input_drift)
    require_unconditional_success_path(seed_drift)
    if (
        positional(input_drift)
        != ["repository_root", "manifest_snapshot", "snapshots"]
        or {
            keyword.arg: ast.unparse(keyword.value)
            for keyword in input_drift.keywords
        }
        != {
            "activity": "'CupidDis linked-code validation'",
            "tool_stderr": "linked_stderr",
        }
        or positional(seed_drift) != ["repository_root", "seed_snapshots"]
        or {
            keyword.arg: ast.unparse(keyword.value)
            for keyword in seed_drift.keywords
        }
        != {"tool_stderr": "linked_stderr"}
    ):
        raise AuditError(
            "checked-seed runner contract changed in tools/hostbuild.py: "
            "linked validation drift guards do not bind the frozen cohort"
        )


def _validate_checked_assembly_publication(
    tree: ast.Module,
    relative: str,
) -> None:
    function = _checked_seed_function(
        tree, "assemble_cupidasm_object", relative
    )
    tool_calls = [
        node
        for node in ast.walk(function)
        if isinstance(node, ast.Call)
        and ast.unparse(node.func) == "transaction.run_tool"
    ]
    expected_calls = {
        "cupidasm": [
            "'cupidasm'",
            "('-f', 'elf32', '-o', candidate_logical, source_logical)",
        ],
        "cupiddis": [
            "'cupiddis'",
            "('--require-known', '--require-local-targets', "
            "'--require-code-anchors', candidate_logical)",
        ],
    }
    calls_by_tool = {
        ast.literal_eval(call.args[0]): call
        for call in tool_calls
        if len(call.args) == 2
        and isinstance(call.args[0], ast.Constant)
        and isinstance(call.args[0].value, str)
    }
    if set(calls_by_tool) != set(expected_calls) or len(tool_calls) != 2:
        raise AuditError(
            "checked-seed runner contract changed in tools/hostbuild.py: "
            "CupidASM object publication tool calls differ"
        )
    for tool_name, expected in expected_calls.items():
        if [
            ast.unparse(argument) for argument in calls_by_tool[tool_name].args
        ] != expected:
            raise AuditError(
                "checked-seed runner contract changed in "
                "tools/hostbuild.py: CupidASM object publication "
                f"{tool_name} arguments differ"
            )
    publication_calls = [
        node
        for node in ast.walk(function)
        if isinstance(node, ast.Call)
        and ast.unparse(node) == "transaction.publish()"
    ]
    if (
        len(publication_calls) != 1
        or not calls_by_tool["cupidasm"].lineno
        < calls_by_tool["cupiddis"].lineno
        < publication_calls[0].lineno
    ):
        raise AuditError(
            "checked-seed runner contract changed in tools/hostbuild.py: "
            "CupidASM object certification does not precede publication"
        )


def _validate_checked_raw_assembly_publication(
    tree: ast.Module,
    function_name: str,
    expected_arguments: str,
    relative: str,
) -> None:
    function = _checked_seed_function(tree, function_name, relative)
    disassembly_calls = [
        node
        for node in ast.walk(function)
        if isinstance(node, ast.Call)
        and ast.unparse(node.func) == "transaction.run_tool"
        and len(node.args) == 2
        and ast.unparse(node.args[0]) == "'cupiddis'"
    ]
    publication_calls = [
        node
        for node in ast.walk(function)
        if isinstance(node, ast.Call)
        and ast.unparse(node) == "transaction.publish()"
    ]
    if (
        len(disassembly_calls) != 1
        or ast.unparse(disassembly_calls[0].args[1]) != expected_arguments
        or len(publication_calls) != 1
        or disassembly_calls[0].lineno >= publication_calls[0].lineno
    ):
        raise AuditError(
            "checked-seed runner contract changed in tools/hostbuild.py: "
            f"{function_name} source-edge certification differs"
        )


def validate(root: Path) -> None:
    missing = [
        relative
        for relative in RUNNER_FILES
        if not (root / relative).is_file()
    ]
    if missing:
        raise AuditError(
            f"checked-seed runner contract files are missing: {missing!r}"
        )
    trees = {
        relative: _read_checked_seed_runner_module(root, relative)
        for relative in RUNNER_FILES
    }
    _validate_shared_seed_runner(
        trees["tools/bootstrap_toolchain.py"],
        "tools/bootstrap_toolchain.py",
    )
    _validate_checked_seed_wrapper(
        trees["tools/cupidc_kernel_compile.py"],
        "tools/cupidc_kernel_compile.py",
        "compile_kernel_source",
        "cupidc",
        "executor",
        "_replace_with_retry",
        False,
    )
    _validate_checked_seed_wrapper(
        trees["tools/cupidc_production_compile.py"],
        "tools/cupidc_production_compile.py",
        "compile_production_source",
        "cupidc",
        "active_executor",
        "os.replace",
        True,
    )
    _validate_checked_seed_wrapper(
        trees["tools/cupidld_user_link.py"],
        "tools/cupidld_user_link.py",
        "link_user_program",
        "cupidld",
        "active_runner",
        "os.replace",
        True,
        "cupiddis",
    )
    _validate_checked_code_publication(
        trees["tools/hostbuild.py"],
        "tools/hostbuild.py",
    )
    _validate_checked_assembly_publication(
        trees["tools/hostbuild.py"],
        "tools/hostbuild.py",
    )
    _validate_checked_raw_assembly_publication(
        trees["tools/hostbuild.py"],
        "assemble_smp_trampoline",
        "('--raw', '--range-map', map_logical, '--require-known', "
        "'--require-local-targets', '--require-source-edges', "
        "candidate_logical)",
        "tools/hostbuild.py",
    )
    _validate_checked_raw_assembly_publication(
        trees["tools/hostbuild.py"],
        "assemble_bootloader",
        "('--require-known', '--require-local-targets', "
        "'--require-source-edges', '--raw', '--range-map', map_logical, "
        "candidate_logical)",
        "tools/hostbuild.py",
    )

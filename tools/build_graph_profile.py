## @file build_graph_profile.py
#  @brief Check CupidObj profile inputs and Make scheduling.
"""Check the production profile manifest and the host comparison wrapper."""

from __future__ import annotations

import ast
import os
import posixpath
from pathlib import Path

if __package__:
    from tools import build_graph_ast as python_ast
    from tools import build_graph_make as make_rules
    from tools.build_graph_features import AuditError
else:
    import build_graph_ast as python_ast
    import build_graph_make as make_rules
    from build_graph_features import AuditError


OUTPUT = "build/bootstrap/doom-cupidc-inputs.json"
WRITER_BARRIER = (
    "$(filter src/kernel/% kernel/% drivers/% toolchain/%,$(BOOTSTRAP_ARTIFACTS)) "
    "kernel/util/bin_programs_gen.cc kernel/util/docs_programs_gen.cc "
    "kernel/util/demos_programs_gen.cc: | $(DOOM_CUPIDC_INPUT_MANIFEST)"
)
RECIPE = [
    "$(PRODUCTION_SEED_DIRECTORY)cupidbuild."
    "$(PRODUCTION_SEED_SUFFIX) generate-profile-manifest \\",
    '--seed-manifest $(PRODUCTION_SEED_MANIFEST) --root "$(CURDIR)" \\',
    '--seed-release $(PRODUCTION_SEED_RELEASE) \\',
    "--output $@",
]
_CONTROL_INPUTS = (
    "Makefile",
    *make_rules.WINDOWS_PRODUCTION_SEED_INPUTS,
)
_PRODUCTION_FILES = (
    "tools/cupidc_kernel_compile.py",
    "toolchain/cupidobj.cc",
    "Makefile",
)
_PRODUCTION_DIRECTORIES = ("kernel/doom/src",)


def _read_cupidc_kernel_wrapper(root: Path) -> tuple[str, ast.Module]:
    wrapper = root / "tools" / "cupidc_kernel_compile.py"
    try:
        source = wrapper.read_text(encoding="utf-8")
        return source, ast.parse(source, filename=str(wrapper))
    except (OSError, SyntaxError) as error:
        raise AuditError(
            f"CupidObj profile manifest wrapper is unavailable: {error}"
        ) from error


def _cupidobj_profile_argument_sets(
    tree: ast.Module,
) -> dict[str, tuple[str, ...]]:
    profile_names = (
        "DOOM_COMPAT_I386_ARGUMENTS",
        "DOOM_TREE_I386_ARGUMENTS",
    )
    arguments: dict[str, tuple[str, ...]] = {}
    for statement in tree.body:
        if (
            not isinstance(statement, ast.Assign)
            or len(statement.targets) != 1
        ):
            continue
        target = statement.targets[0]
        if not isinstance(target, ast.Name) or target.id not in profile_names:
            continue
        if target.id in arguments or not isinstance(
            statement.value, ast.Tuple
        ):
            raise AuditError(
                "CupidObj profile manifest wrapper profile declarations "
                f"changed: {target.id} is not one literal tuple"
            )
        expanded: list[str] = []
        for item in statement.value.elts:
            if isinstance(item, ast.Constant) and isinstance(item.value, str):
                expanded.append(item.value)
                continue
            if (
                isinstance(item, ast.Starred)
                and isinstance(item.value, ast.Name)
                and item.value.id in arguments
            ):
                expanded.extend(arguments[item.value.id])
                continue
            raise AuditError(
                "CupidObj profile manifest wrapper profile declarations "
                f"changed: {target.id} contains a dynamic argument"
            )
        arguments[target.id] = tuple(expanded)
    missing = [name for name in profile_names if name not in arguments]
    if missing:
        raise AuditError(
            "CupidObj profile manifest wrapper profile declarations "
            f"changed: missing {missing!r}"
        )
    return arguments


def _cupidobj_profile_include_roots(
    root: Path,
    tree: ast.Module,
) -> tuple[Path, ...]:
    try:
        resolved_root = root.resolve(strict=True)
    except OSError as error:
        raise AuditError(
            f"CupidObj profile manifest root is unavailable: {error}"
        ) from error
    include_names = set()
    for profile, arguments in _cupidobj_profile_argument_sets(tree).items():
        for index, argument in enumerate(arguments):
            if argument != "-I":
                continue
            if index + 1 == len(arguments):
                raise AuditError(
                    "CupidObj profile manifest wrapper profile declarations "
                    f"changed: {profile} ends with -I"
                )
            include_name = arguments[index + 1]
            normalized = posixpath.normpath(include_name)
            if (
                not include_name.startswith("/")
                or "\\" in include_name
                or normalized != include_name
                or include_name == "/"
            ):
                raise AuditError(
                    "CupidObj profile manifest wrapper has an invalid "
                    f"include root: {include_name!r}"
                )
            include_names.add(include_name[1:])

    include_roots = []
    for include_name in sorted(include_names):
        include_root = resolved_root / include_name
        try:
            resolved_include = include_root.resolve(strict=True)
            resolved_include.relative_to(resolved_root)
        except (OSError, ValueError) as error:
            raise AuditError(
                "CupidObj profile manifest include root is unavailable: "
                f"/{include_name}"
            ) from error
        if not resolved_include.is_dir():
            raise AuditError(
                "CupidObj profile manifest include root is not a directory: "
                f"/{include_name}"
            )
        include_roots.append(resolved_include)
    return tuple(include_roots)


def _path_is_link_or_junction(path: Path) -> bool:
    if path.is_symlink():
        return True
    isjunction = getattr(os.path, "isjunction", None)
    return bool(isjunction is not None and isjunction(path))


def expected_inputs(root: Path) -> list[str]:
    _source, tree = _read_cupidc_kernel_wrapper(root)
    resolved_root = root.resolve(strict=True)
    profile_inputs = set()
    try:
        for include_root in _cupidobj_profile_include_roots(root, tree):
            for path in include_root.rglob("*"):
                relative_parts = path.relative_to(include_root).parts
                if any(part.startswith(".") for part in relative_parts):
                    continue
                if _path_is_link_or_junction(path):
                    raise AuditError(
                        "CupidObj profile manifest input may not be a link "
                        f"or junction: {path.relative_to(resolved_root).as_posix()}"
                    )
                if not path.is_file() or path.suffix not in {".h", ".inc"}:
                    continue
                try:
                    relative = path.resolve(strict=True).relative_to(
                        resolved_root
                    )
                except (OSError, ValueError) as error:
                    raise AuditError(
                        "CupidObj profile manifest input escapes the "
                        f"repository: {path}"
                    ) from error
                profile_inputs.add(relative.as_posix())
    except OSError as error:
        raise AuditError(
            f"CupidObj profile manifest inputs are unavailable: {error}"
        ) from error
    return [
        *sorted(profile_inputs),
        *_CONTROL_INPUTS,
    ]


def _is_production_root(root: Path) -> bool:
    return all(
        (root / relative).is_file()
        for relative in _PRODUCTION_FILES
    ) and all(
        (root / relative).is_dir()
        for relative in _PRODUCTION_DIRECTORIES
    )


def validate_make_source(source: str) -> None:
    lines = make_rules.normalized_make_lines(source)
    required_lines = (
        "override DOOM_CUPIDC_INPUT_MANIFEST := build/bootstrap/doom-cupidc-inputs.json",
        "$(DOOM_CUPIDC_INPUT_MANIFEST): FORCE $(DOOM_CUPIDC_HEADERS) "
        "Makefile $(PRODUCTION_SEED_INPUTS)",
        " ".join(make_rules.recipe_tokens(RECIPE)),
        WRITER_BARRIER,
    )
    changed = [line for line in required_lines if lines.count(line) != 1]
    expected_rule = "\n".join(
        (
            required_lines[1],
            "ifneq ($(OS),Windows_NT)",
            "test ! -L build && test ! -L build/bootstrap && mkdir -p build/bootstrap",
            "endif",
            required_lines[2],
        )
    )
    if "\n".join(lines).count(expected_rule) != 1:
        changed.append("profile rule with explicit POSIX parent preparation")
    artifact_definitions = [
        index for index, line in enumerate(lines)
        if line.startswith("BOOTSTRAP_ARTIFACTS := ")
    ]
    if (
        len(artifact_definitions) != 1
        or WRITER_BARRIER not in lines
        or lines.index(WRITER_BARRIER) <= artifact_definitions[0]
    ):
        changed.append("profile writer barrier after the complete artifact cohort")
    if changed:
        raise AuditError(
            "CupidObj profile manifest Make contract changed; expected one "
            f"copy of each line: {changed!r}"
        )


def _cupidobj_wrapper_structure_error(detail: str) -> None:
    raise AuditError(
        f"CupidObj profile manifest wrapper structure changed: {detail}"
    )


def _single_cupidobj_wrapper_node(
    publisher: ast.AST,
    node_type: type[ast.AST],
    source: str,
    description: str,
) -> ast.AST:
    matches = [
        node
        for node in ast.walk(publisher)
        if isinstance(node, node_type) and ast.unparse(node) == source
    ]
    if len(matches) != 1:
        _cupidobj_wrapper_structure_error(
            f"expected one {description}, found {len(matches)}"
        )
    return matches[0]


def _cupidobj_wrapper_nodes(
    publisher: ast.AST,
    node_type: type[ast.AST],
    source: str,
    description: str,
    count: int,
) -> list[ast.AST]:
    matches = [
        node
        for node in ast.walk(publisher)
        if isinstance(node, node_type) and ast.unparse(node) == source
    ]
    if len(matches) != count:
        _cupidobj_wrapper_structure_error(
            f"expected {count} {description}, found {len(matches)}"
        )
    return sorted(
        matches,
        key=lambda node: (node.lineno, node.col_offset),
    )


def _single_cupidobj_wrapper_if(
    publisher: ast.AST,
    condition: str,
    description: str,
) -> ast.If:
    matches = [
        node
        for node in ast.walk(publisher)
        if isinstance(node, ast.If) and ast.unparse(node.test) == condition
    ]
    if len(matches) != 1:
        _cupidobj_wrapper_structure_error(
            f"expected one {description}, found {len(matches)}"
        )
    return matches[0]


def _ast_contains(parent: ast.AST, child: ast.AST) -> bool:
    return any(node is child for node in ast.walk(parent))


def _ast_statements_contain(
    statements: list[ast.stmt],
    child: ast.AST,
) -> bool:
    return any(_ast_contains(statement, child) for statement in statements)


def _if_raises_kernel_compile_error(statement: ast.AST) -> bool:
    if not isinstance(statement, ast.If) or len(statement.body) != 1:
        return False
    raised = statement.body[0]
    return (
        isinstance(raised, ast.Raise)
        and isinstance(raised.exc, ast.Call)
        and isinstance(raised.exc.func, ast.Name)
        and raised.exc.func.id == "KernelCompileError"
    )


def _if_returns_false(statement: ast.AST) -> bool:
    if not isinstance(statement, ast.If) or len(statement.body) != 1:
        return False
    returned = statement.body[0]
    return (
        isinstance(returned, ast.Return)
        and isinstance(returned.value, ast.Constant)
        and returned.value.value is False
    )


def validate_wrapper(root: Path) -> None:
    _source, tree = _read_cupidc_kernel_wrapper(root)
    functions = [
        node
        for node in tree.body
        if isinstance(node, (ast.FunctionDef, ast.AsyncFunctionDef))
        and node.name == "write_profile_input_manifest"
    ]
    if len(functions) != 1:
        _cupidobj_wrapper_structure_error(
            f"expected one publisher, found {len(functions)}"
        )
    publisher = functions[0]

    output_directory = _single_cupidobj_wrapper_node(
        publisher,
        ast.Assign,
        "output_directory = _capture_profile_directory(resolved.parent, "
        "'profile output directory')",
        "output-directory capture",
    )
    publication_lock = _single_cupidobj_wrapper_node(
        publisher,
        ast.Assign,
        "publication_lock = _acquire_profile_manifest_lock(resolved)",
        "publication lock",
    )
    checked_seed = _single_cupidobj_wrapper_node(
        publisher,
        ast.Assign,
        "checked_seed = verify_seed_inputs(manifest_path)",
        "initial checked-seed verification",
    )
    capture = _single_cupidobj_wrapper_node(
        publisher,
        ast.Assign,
        "capture = _capture_profile_inputs(root)",
        "profile-input capture",
    )
    document = _single_cupidobj_wrapper_node(
        publisher,
        ast.Call,
        "_profile_input_document(root, capture)",
        "Python oracle document",
    )
    frozen_seed = _single_cupidobj_wrapper_node(
        publisher,
        ast.Assign,
        "frozen_seed = freeze_seed_inputs(manifest_path, private / 'checked-seed')",
        "private checked-seed freeze",
    )
    frozen_seed_check = _single_cupidobj_wrapper_if(
        publisher,
        "frozen_seed.manifest_sha256 != checked_seed.manifest_sha256",
        "frozen-seed identity gate",
    )
    snapshot = _single_cupidobj_wrapper_node(
        publisher,
        ast.Assign,
        "snapshot_payload = _profile_snapshot_bytes(root, capture)",
        "profile snapshot",
    )
    snapshot_capture = _single_cupidobj_wrapper_node(
        publisher,
        ast.Assign,
        "snapshot_capture = _capture_profile_file(snapshot, 'CupidObj "
        "profile snapshot')",
        "profile-snapshot capture",
    )
    arguments = _single_cupidobj_wrapper_node(
        publisher,
        ast.AnnAssign,
        "arguments: tuple[str | Path, ...] = ('profile-manifest', "
        "snapshot.resolve(), '-o', candidate.resolve(strict=False))",
        "CupidObj profile-manifest argument vector",
    )
    seed_run = _single_cupidobj_wrapper_node(
        publisher,
        ast.Assign,
        "result = run_seed_tool(manifest_path, private, 'cupidobj', "
        "arguments, timeout=60, frozen_seed=frozen_seed)",
        "checked CupidObj invocation",
    )
    snapshot_recheck = _single_cupidobj_wrapper_node(
        publisher,
        ast.Expr,
        "_require_profile_file_unchanged(snapshot_capture, 'CupidObj "
        "profile snapshot')",
        "profile-snapshot recheck",
    )
    checked_output = _single_cupidobj_wrapper_node(
        publisher,
        ast.Assign,
        "checked_output = _capture_profile_file(candidate, 'checked "
        "CupidObj profile manifest output')",
        "CupidObj candidate capture",
    )
    candidate_capture = _single_cupidobj_wrapper_node(
        publisher,
        ast.Assign,
        "candidate_capture = checked_output",
        "verified candidate selection",
    )
    parity_gate = _single_cupidobj_wrapper_if(
        publisher,
        "candidate_capture.payload != oracle_payload",
        "CupidObj/Python parity gate",
    )
    live_seed = _single_cupidobj_wrapper_node(
        publisher,
        ast.Assign,
        "live_seed = verify_seed_inputs(manifest_path)",
        "live checked-seed verification",
    )
    live_seed_check = _single_cupidobj_wrapper_if(
        publisher,
        "live_seed.manifest_sha256 != checked_seed.manifest_sha256",
        "live checked-seed identity gate",
    )
    profile_recheck = _single_cupidobj_wrapper_node(
        publisher,
        ast.Expr,
        "_require_profile_inputs_unchanged(root, capture)",
        "live profile-input recheck",
    )
    directory_rechecks = _cupidobj_wrapper_nodes(
        publisher,
        ast.Expr,
        "_require_profile_directory_unchanged(output_directory)",
        "output-directory rechecks",
        3,
    )
    output_recheck = _single_cupidobj_wrapper_node(
        publisher,
        ast.Expr,
        "_require_profile_output_unchanged(resolved, initial_output)",
        "live output recheck",
    )
    unchanged_gate = _single_cupidobj_wrapper_if(
        publisher,
        "initial_output is not None and initial_output.payload == "
        "candidate_capture.payload",
        "unchanged-output gate",
    )
    publication = _single_cupidobj_wrapper_node(
        publisher,
        ast.Expr,
        "_replace_profile_candidate_with_retry(candidate_capture, resolved, "
        "initial_output, output_directory)",
        "checked candidate publication",
    )
    release = _single_cupidobj_wrapper_node(
        publisher,
        ast.Expr,
        "_release_profile_manifest_lock(publication_lock)",
        "publication-lock release",
    )
    checked_branch = _single_cupidobj_wrapper_if(
        publisher,
        "manifest_path is not None",
        "checked-seed branch",
    )
    manifest_branch = _single_cupidobj_wrapper_if(
        publisher,
        "manifest_path is None",
        "checked CupidObj branch",
    )

    parents = {
        child: parent
        for parent in ast.walk(publisher)
        for child in ast.iter_child_nodes(parent)
    }
    ordered_nodes = (
        output_directory,
        publication_lock,
        directory_rechecks[0],
        checked_seed,
        capture,
        document,
        frozen_seed,
        frozen_seed_check,
        snapshot,
        snapshot_capture,
        arguments,
        seed_run,
        directory_rechecks[1],
        snapshot_recheck,
        checked_output,
        candidate_capture,
        parity_gate,
        live_seed,
        live_seed_check,
        profile_recheck,
        directory_rechecks[2],
        output_recheck,
        unchanged_gate,
        publication,
        release,
    )
    if any(
        python_ast.is_statically_dead(node, publisher, parents)
        for node in ordered_nodes
    ):
        _cupidobj_wrapper_structure_error(
            "a required safety step is in statically dead code"
        )
    locations = [(node.lineno, node.col_offset) for node in ordered_nodes]
    if locations != sorted(locations) or len(set(locations)) != len(locations):
        _cupidobj_wrapper_structure_error(
            "the safety steps are not in their checked order"
        )

    outer_tries = [
        statement
        for statement in publisher.body
        if isinstance(statement, ast.Try)
        and _ast_statements_contain(statement.finalbody, release)
    ]
    temporary_scopes = [
        node
        for node in ast.walk(publisher)
        if isinstance(node, ast.With)
        and any(
            ast.unparse(item.context_expr)
            == "tempfile.TemporaryDirectory(prefix=f'.{resolved.name}.profile-', "
            "dir=resolved.parent)"
            for item in node.items
        )
    ]
    if len(outer_tries) != 1 or len(temporary_scopes) != 1:
        _cupidobj_wrapper_structure_error(
            "the publication try/finally or private workspace changed"
        )
    outer_try = outer_tries[0]
    temporary_scope = temporary_scopes[0]
    if (
        output_directory not in publisher.body
        or publication_lock not in publisher.body
        or directory_rechecks[0] not in outer_try.body
        or checked_branch not in outer_try.body
        or temporary_scope not in outer_try.body
        or release not in outer_try.finalbody
        or not _ast_statements_contain(checked_branch.body, checked_seed)
        or manifest_branch not in temporary_scope.body
        or not _ast_statements_contain(
            manifest_branch.orelse,
            seed_run,
        )
        or not all(
            _ast_statements_contain(manifest_branch.orelse, node)
            for node in (
                frozen_seed,
                frozen_seed_check,
                snapshot,
                snapshot_capture,
                arguments,
                directory_rechecks[1],
                snapshot_recheck,
                checked_output,
                candidate_capture,
                parity_gate,
                live_seed,
                live_seed_check,
            )
        )
        or not all(
            node in temporary_scope.body
            for node in (
                profile_recheck,
                directory_rechecks[2],
                output_recheck,
                unchanged_gate,
                publication,
            )
        )
    ):
        _cupidobj_wrapper_structure_error(
            "a safety step moved outside its checked control-flow scope"
        )
    if not all(
        _if_raises_kernel_compile_error(node)
        for node in (frozen_seed_check, parity_gate, live_seed_check)
    ) or not _if_returns_false(unchanged_gate):
        _cupidobj_wrapper_structure_error(
            "a safety gate no longer stops or preserves publication"
        )


def validate_delivery(
    root: Path,
    transforms: list[dict[str, object]],
) -> None:
    makefile = root / "Makefile"
    try:
        make_source = makefile.read_text(encoding="utf-8")
    except OSError as error:
        raise AuditError(f"could not read root Makefile: {error}") from error
    deliveries = [
        transform
        for transform in transforms
        if transform.get("output") == OUTPUT
    ]
    if not deliveries and not _is_production_root(root):
        return

    validate_make_source(make_source)
    if len(deliveries) != 1:
        raise AuditError(
            "CupidObj profile manifest delivery must appear exactly once; "
            f"found {len(deliveries)}"
        )
    delivery = deliveries[0]
    if (
        delivery.get("operation") != "generate_profile_manifest"
        or delivery.get("tools") != ["cupid_builder", "cupid_object"]
        or delivery.get("recipe") != RECIPE
    ):
        raise AuditError(
            "CupidObj profile manifest delivery differs from its checked "
            "operation, tools, or recipe"
        )
    expected = expected_inputs(root)
    inputs = delivery.get("inputs")
    if inputs != expected:
        actual_inputs = inputs if isinstance(inputs, list) else []
        missing = [
            path for path in expected if path not in actual_inputs
        ]
        unexpected = [
            path for path in actual_inputs if path not in expected
        ]
        raise AuditError(
            "CupidObj profile manifest inputs changed; "
            f"missing={missing!r}, unexpected={unexpected!r}, "
            f"order_changed={not missing and not unexpected}"
        )
    validate_writer_dependencies(transforms)


def validate_writer_dependencies(
    transforms: list[dict[str, object]],
) -> None:
    for transform in transforms:
        output = str(transform.get("output", ""))
        if output.startswith(("src/kernel/", "kernel/", "drivers/", "toolchain/")):
            dependencies = [
                *(transform.get("inputs") or []),
                *(transform.get("order_only_inputs") or []),
            ]
            if dependencies.count(OUTPUT) != 1:
                raise AuditError(
                    "profile publisher must finish before source-directory "
                    f"writer: {output}"
                )

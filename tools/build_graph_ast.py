## @file build_graph_ast.py
#  @brief Inspect live statements in the bootstrap and publication scripts.
"""Share Python syntax tree queries within one audit run."""

from __future__ import annotations

import ast
import hashlib
import re

Function = ast.FunctionDef | ast.AsyncFunctionDef


class SourceText:
    """Index one parsed Python file by line and UTF-8 byte column."""

    def __init__(self, text: str):
        self.text = text
        self._data = text.encode("utf-8")
        # Python treats CR, LF and CRLF as newlines. A form feed is whitespace.
        self._starts = [0]
        self._starts.extend(m.end() for m in re.finditer(rb"\r\n?|\n", self._data))

    def segment(self, node: ast.AST) -> str | None:
        if (
            getattr(node, "end_lineno", None) is None
            or getattr(node, "end_col_offset", None) is None
        ):
            return None
        start = self._starts[node.lineno - 1] + node.col_offset
        end = self._starts[node.end_lineno - 1] + node.end_col_offset
        return self._data[start:end].decode("utf-8")


def stable_shape(value: object) -> str:
    """Return an AST shape that is stable across supported Python versions."""
    if isinstance(value, ast.AST):
        fields = []
        for name, child in ast.iter_fields(value):
            if child is None or child == []:
                continue
            fields.append(f"{name}={stable_shape(child)}")
        return f"{value.__class__.__name__}({', '.join(fields)})"
    if isinstance(value, list):
        return f"[{', '.join(stable_shape(item) for item in value)}]"
    return repr(value)


def fingerprint(node: ast.AST) -> str:
    return hashlib.sha256(stable_shape(node).encode("utf-8")).hexdigest()


def is_statically_dead(
    node: ast.AST,
    publisher: ast.AST,
    parents: dict[ast.AST, ast.AST],
) -> bool:
    current = node
    while current is not publisher and current in parents:
        parent = parents[current]
        if (
            isinstance(
                parent,
                (ast.FunctionDef, ast.AsyncFunctionDef, ast.Lambda),
            )
            and parent is not publisher
        ):
            return True
        if isinstance(parent, ast.If) and isinstance(
            parent.test,
            ast.Constant,
        ):
            condition_is_true = bool(parent.test.value)
            if (
                not condition_is_true
                and current in parent.body
                or condition_is_true
                and current in parent.orelse
            ):
                return True
        if (
            isinstance(parent, ast.While)
            and isinstance(parent.test, ast.Constant)
            and not bool(parent.test.value)
            and current in parent.body
        ):
            return True
        current = parent
    return False


class LiveFunctions:
    """Keep a single traversal and parent map per function for this audit."""

    def __init__(self) -> None:
        self._cache: dict[Function, tuple[list[ast.AST], dict[ast.AST, ast.AST]]] = {}

    def nodes(
        self, function: Function | None,
    ) -> tuple[list[ast.AST], dict[ast.AST, ast.AST]]:
        if function is None:
            return [], {}
        if function not in self._cache:
            nodes = list(ast.walk(function))
            parents = {
                child: parent
                for parent in nodes
                for child in ast.iter_child_nodes(parent)
            }
            active = [
                node for node in nodes
                if not is_statically_dead(node, function, parents)
            ]
            self._cache[function] = active, parents
        return self._cache[function]

    def writes(
        self,
        function: Function | None,
        name: str,
    ) -> list[ast.Name]:
        nodes, _parents = self.nodes(function)
        return [
            node
            for node in nodes
            if isinstance(node, ast.Name)
            and isinstance(node.ctx, ast.Store)
            and node.id == name
        ]

    def assignment_values(
        self,
        function: Function | None,
        name: str,
    ) -> list[ast.expr]:
        nodes, _parents = self.nodes(function)
        values: list[ast.expr] = []
        for node in nodes:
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

    def calls(
        self,
        function: Function | None,
        function_name: str,
    ) -> list[ast.Call]:
        nodes, _parents = self.nodes(function)
        return [
            node
            for node in nodes
            if isinstance(node, ast.Call)
            and isinstance(node.func, ast.Name)
            and node.func.id == function_name
        ]

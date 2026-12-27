"""The on-disk layout of map and campaign-map JSON.

A small record stays on one line and a list of records holds one per line, so a
diff is the size of the change it describes. Key order is never touched.
tools/map_editor/json_text.cpp writes the same layout; change both together.
"""

from __future__ import annotations

import json
from typing import Any

INDENT = 2
WIDTH = 100
RECORD_WIDTH = 240


class _Number(str):
    """A number kept as the text it was written with."""


def _inline(value: Any) -> str:
    if isinstance(value, _Number):
        return str(value)
    if isinstance(value, dict):
        members = (f"{_inline(key)}: {_inline(item)}" for key, item in value.items())
        return "{" + ", ".join(members) + "}"
    if isinstance(value, (list, tuple)):
        return "[" + ", ".join(map(_inline, value)) + "]"
    return json.dumps(value, ensure_ascii=False)


def _holds_records(value: Any) -> bool:
    if isinstance(value, dict):
        return any(map(_holds_records, value.values()))
    if isinstance(value, (list, tuple)):
        return any(isinstance(item, dict) or _holds_records(item) for item in value)
    return False


def _write(value: Any, depth: int, prefix: str, suffix: str, out: list[str]) -> None:
    pad = " " * (INDENT * depth)
    if not isinstance(value, (dict, list, tuple)) or not value:
        out.append(pad + prefix + _inline(value) + suffix)
        return

    if depth > 0 and not _holds_records(value):
        line = pad + prefix + _inline(value)
        if len(line.encode("utf-8")) <= (WIDTH if prefix else RECORD_WIDTH):
            out.append(line + suffix)
            return

    if isinstance(value, dict):
        opening, closing = "{", "}"
        children = [(f"{_inline(key)}: ", item) for key, item in value.items()]
    else:
        opening, closing = "[", "]"
        children = [("", item) for item in value]

    out.append(pad + prefix + opening)
    for index, (key, item) in enumerate(children):
        comma = "," if index + 1 < len(children) else ""
        _write(item, depth + 1, key, comma, out)
    out.append(pad + closing + suffix)


def dumps(value: Any) -> str:
    out: list[str] = []
    _write(value, 0, "", "", out)
    return "\n".join(out) + "\n"


def _unique_keys(pairs: list[tuple[str, Any]]) -> dict[str, Any]:
    result = dict(pairs)
    if len(result) != len(pairs):
        keys = [key for key, _ in pairs]
        repeated = sorted({key for key in keys if keys.count(key) > 1})
        raise ValueError(f"duplicate keys: {', '.join(repeated)}")
    return result


def _reject_constant(token: str) -> Any:
    """Reject NaN / Infinity / -Infinity, which are not valid JSON tokens."""
    raise ValueError(f"invalid JSON constant: {token}")


def reformat(text: str) -> str:
    """Canonical layout of an existing document, number text untouched."""
    return dumps(
        json.loads(
            text,
            parse_constant=_reject_constant,
            parse_int=_Number,
            parse_float=_Number,
            object_pairs_hook=_unique_keys,
        )
    )

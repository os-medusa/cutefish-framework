"""Cutefish Settings Modules, wire v1. Python 3 standard library only.

Read-only modules implement get_page, list_items, details. For ordinary writable
preferences subclass Preferences, use section/toggle/combo/slider in get_page,
and persist only in set_value. serve() owns framing, validation and the session.
"""
import json
import re
import sys

MAX_FRAME = 65536
_ID = re.compile(r"[A-Za-z0-9_.-]{1,128}\Z")


def _text(value, limit, empty=False):
    return (
        isinstance(value, str)
        and (empty or bool(value))
        and len(value.encode("utf-8")) <= limit
        and all(ord(ch) >= 32 and not 127 <= ord(ch) <= 159
                and ord(ch) not in (0x61c, 0x200e, 0x200f)
                and not 0x2028 <= ord(ch) <= 0x202e
                and not 0x2066 <= ord(ch) <= 0x2069 for ch in value)
    )


class Preferences:
    """Explicitly opt into edits of controls in the last published view."""

    def set_value(self, locale, view, control, value):
        """Validate, persist once, return authoritative scalar. Raise on refusal."""
        raise ValueError("not writable")


def toggle(id, label, value):
    return {"id": id, "label": label, "type": "toggle", "value": value}


def combo(id, label, value, choices):
    return {"id": id, "label": label, "type": "combo", "value": value,
            "choices": [{"id": key, "label": text} for key, text in choices]}


def slider(id, label, value, minimum, maximum):
    return {"id": id, "label": label, "type": "slider", "value": value,
            "min": minimum, "max": maximum}


def section(title, controls):
    return {"title": title, "controls": list(controls)}


def _token(value):
    return isinstance(value, str) and bool(_ID.fullmatch(value))


def _accepted(control, value):
    if control["type"] == "toggle":
        return type(value) is bool
    if control["type"] == "combo":
        return isinstance(value, str) and any(x["id"] == value for x in control["choices"])
    return type(value) is int and control["min"] <= value <= control["max"]


def _schema(groups):
    if not isinstance(groups, list) or not 1 <= len(groups) <= 16:
        raise ValueError("bad sections")
    spec = {}
    for group in groups:
        if (not isinstance(group, dict) or set(group) != {"title", "controls"}
                or not _text(group["title"], 256) or not isinstance(group["controls"], list)
                or not 1 <= len(group["controls"]) <= 64 - len(spec)):
            raise ValueError("bad section")
        for control in group["controls"]:
            if not isinstance(control, dict):
                raise ValueError("bad control")
            key = control["id"]
            kind = control["type"]
            keys = {"id", "type", "label", "value"}
            if not _token(key) or key in spec or not _text(control["label"], 256):
                raise ValueError("bad control")
            if kind == "slider":
                keys |= {"min", "max"}
                lo, hi = control["min"], control["max"]
                if type(lo) is not int or type(hi) is not int or not -100000 <= lo < hi <= 100000:
                    raise ValueError("bad slider bounds")
            elif kind == "combo":
                keys.add("choices")
                options = control["choices"]
                if (not isinstance(options, list) or not 1 <= len(options) <= 32
                        or not all(isinstance(x, dict) and set(x) == {"id", "label"}
                        and _token(x["id"]) and _text(x["label"], 256) for x in options)
                        or len({x["id"] for x in options}) != len(options)):
                    raise ValueError("bad choices")
            elif kind != "toggle":
                raise ValueError("unknown control")
            if set(control) != keys or not _accepted(control, control["value"]):
                raise ValueError("bad value")
            spec[key] = control
    return spec


def _object(pairs):
    result = dict(pairs)
    if len(result) != len(pairs):
        raise ValueError("duplicate member")
    return result


def _dispatch(page, r, state):
    if not isinstance(r, dict):
        raise ValueError("bad envelope")
    allowed = {"v", "id", "locale", "method", "view"}
    n = r["id"]
    if (type(r["v"]) is not int or r["v"] != 1 or type(n) is not int
            or not state["sequence"] < n < 2**63 or not _text(r["locale"], 80)):
        raise ValueError("bad envelope")
    state["sequence"] = n
    view = r.get("view")
    if "view" in r and (not isinstance(view, str) or not _ID.fullmatch(view)):
        raise ValueError("bad view")
    method = r["method"]
    if method == "GetPage" and set(r) <= allowed:
        # Revocation happens before any callback; a failed refresh never leaves
        # the previous view writable.
        state["controls"] = {}
        state["collection"] = False
        state["view"] = view
        snapshot = page.get_page(r["locale"], view)
        if isinstance(snapshot, dict) and snapshot.get("status", "ok") in ("ok", "partial"):
            state["collection"] = "filters" in snapshot
            if view is None and snapshot.get("views"):
                state["view"] = snapshot["views"][0]["id"]
        if isinstance(snapshot, dict) and "sections" in snapshot:
            if not isinstance(page, Preferences):
                raise ValueError("read-only provider published controls")
            schema = _schema(snapshot["sections"])
            if snapshot.get("status", "ok") == "ok":
                state["controls"] = schema
        return snapshot
    if method == "SetValue" and set(r) <= allowed | {"control", "value"}:
        if not isinstance(page, Preferences):
            raise ValueError("read-only provider")
        key = r["control"]
        if not _token(key):
            raise ValueError("bad control ID")
        control = state["controls"].get(key)
        if control is None or state["view"] != view or not _accepted(control, r["value"]):
            return {"status": "error"}
        try:
            confirmed = page.set_value(r["locale"], view, key, r["value"])
            if not _accepted(control, confirmed):
                raise ValueError("invalid confirmation")
            return {"value": confirmed}
        except (OSError, ValueError):
            # Do not disclose exception strings (paths etc.) or retry a setter.
            state["controls"] = {}
            return {"status": "error"}
    if method == "List" and set(r) <= allowed | {"filter", "query", "offset", "limit"}:
        f, q, o, l = (r[k] for k in ("filter", "query", "offset", "limit"))
        if (not isinstance(f, str) or (f and not _ID.fullmatch(f)) or not _text(q, 512, True)
                or type(o) is not int or not 0 <= o < 2**31 or type(l) is not int or not 1 <= l <= 32):
            raise ValueError("bad list")
        if not state["collection"] or state["view"] != view:
            return {"status": "error"}
        return page.list_items(r["locale"], view, f, q, o, l)
    if method == "Details" and set(r) <= allowed | {"item"} and _text(r["item"], 1024):
        if not state["collection"] or state["view"] != view:
            return {"status": "error"}
        return page.details(r["locale"], view, r["item"])
    raise ValueError("unsupported method")


def serve(page):
    """Serve one opened page on stdin/stdout. Invalid input terminates the channel."""
    state = {"sequence": 0, "view": None, "controls": {}, "collection": False}
    while True:
        frame = sys.stdin.buffer.readline(MAX_FRAME + 1)
        if not frame:
            return
        if len(frame) > MAX_FRAME or not frame.endswith(b"\n"):
            return
        try:
            req = json.loads(frame.decode("utf-8"), object_pairs_hook=_object)
            reply = _dispatch(page, req, state)
            if not isinstance(reply, dict) or "id" in reply or "v" in reply:
                raise ValueError("bad provider result")
            data = json.dumps({"v": 1, "id": req["id"], "status": "ok", **reply},
                              separators=(",", ":"), ensure_ascii=False, allow_nan=False).encode("utf-8") + b"\n"
            if len(data) > MAX_FRAME:
                state["controls"] = {}
                data = b'{"v":1,"id":%d,"status":"error"}\n' % req["id"]
            sys.stdout.buffer.write(data)
            sys.stdout.buffer.flush()
        except (ValueError, TypeError, KeyError, UnicodeError, BrokenPipeError, RecursionError):
            return

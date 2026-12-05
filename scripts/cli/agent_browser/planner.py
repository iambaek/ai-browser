"""Group agent actions so each in-page run is one JavaScript call."""

from __future__ import annotations

IN_PAGE_OPS = {
    "click",
    "fill",
    "type",
    "press",
    "select",
    "scroll",
    "eval",
    "wait",
    "snapshot",
    "capture",
}


class PlanError(ValueError):
    pass


def validate_batch(actions: list[dict]) -> list[dict]:
    """Accept one agent call. Navigation stays in the same list.

    The browser runs the list in order. Navigations are separate from the
    in-page JavaScript world, but they are still one HTTP batch.
    """
    group_actions(actions)
    return actions


def group_actions(actions: list[dict]) -> list[dict]:
    """Split a batch into navigate steps and in-page groups.

    A navigate destroys the page world, so it cannot share a JavaScript call
    with clicks that happen after it. Consecutive in-page actions stay together.
    """
    groups: list[dict] = []
    current: list[dict] = []

    def flush() -> None:
        nonlocal current
        if current:
            groups.append({"kind": "page", "actions": current})
            current = []

    for index, action in enumerate(actions):
        if not isinstance(action, dict) or "op" not in action:
            raise PlanError(f"action {index} needs an op")
        op = action["op"]
        if op == "navigate":
            url = action.get("url")
            if not isinstance(url, str) or not url:
                raise PlanError(f"action {index} navigate needs a url")
            flush()
            groups.append({"kind": "navigate", "url": url})
        elif op in IN_PAGE_OPS:
            current.append(action)
        else:
            raise PlanError(f"action {index} has unknown op {op!r}")
    flush()
    return groups


def build_expression(runtime_source: str, actions: list[dict], limits: dict | None = None) -> str:
    """Wrap the page runtime and a group of actions in one async expression."""
    import json

    wrapper = (
        "(async () => {\n"
        "  const module = { exports: {} };\n"
        "  const exports = module.exports;\n"
        "  __RUNTIME__\n"
        "  return await module.exports.createAgentBrowserRuntime()"
        ".run(__ACTIONS__, document, __LIMITS__);\n"
        "})()"
    )
    if "__RUNTIME__" in runtime_source or "__ACTIONS__" in runtime_source:
        raise PlanError("page runtime contains a reserved marker")
    return (
        wrapper.replace("__RUNTIME__", runtime_source)
        .replace("__ACTIONS__", json.dumps(actions, ensure_ascii=False))
        .replace("__LIMITS__", json.dumps(limits or {}, ensure_ascii=False))
    )

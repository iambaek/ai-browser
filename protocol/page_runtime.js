"use strict";

// In-page runtime for Agent Browser. One Runtime.evaluate runs a whole group
// of actions and returns a compact snapshot. Navigation is handled outside
// the page, because it destroys this JavaScript world.
function createAgentBrowserRuntime() {
  const interactiveTags = new Set([
    "a",
    "button",
    "input",
    "textarea",
    "select",
    "summary",
  ]);
  const interactiveRoles = new Set([
    "button",
    "link",
    "textbox",
    "checkbox",
    "radio",
    "combobox",
    "listbox",
    "menuitem",
    "tab",
    "switch",
    "searchbox",
    "slider",
    "spinbutton",
    "option",
  ]);

  function roleOf(el) {
    const explicit = (
      (el.getAttribute && el.getAttribute("role")) ||
      ""
    ).toLowerCase();
    if (explicit) {
      return explicit;
    }
    const tag = (el.tagName || "").toLowerCase();
    if (tag === "a") return "link";
    if (tag === "button") return "button";
    if (tag === "textarea") return "textbox";
    if (tag === "select") return "combobox";
    if (tag === "summary") return "button";
    if (tag === "input") {
      const type = (
        (el.getAttribute && el.getAttribute("type")) ||
        "text"
      ).toLowerCase();
      if (type === "submit" || type === "button") return "button";
      if (type === "checkbox") return "checkbox";
      if (type === "radio") return "radio";
      if (type === "hidden") return "";
      if (
        ["text", "email", "search", "tel", "url", "number", "password", ""].includes(
          type
        )
      ) {
        return "textbox";
      }
      return "";
    }
    if (/^h[1-3]$/.test(tag)) return "heading";
    return "";
  }

  function nameOf(el) {
    const aria = el.getAttribute && el.getAttribute("aria-label");
    if (aria) return aria.trim();
    const placeholder = el.getAttribute && el.getAttribute("placeholder");
    if (placeholder) return placeholder.trim();
    const tag = (el.tagName || "").toLowerCase();
    if (tag === "input" || tag === "textarea") {
      const name = el.getAttribute && el.getAttribute("name");
      if (name) return name.trim();
    }
    const text = (el.innerText || el.textContent || "").replace(/\s+/g, " ").trim();
    return text.slice(0, 80);
  }

  function isHidden(el) {
    if (el.getAttribute && el.getAttribute("aria-hidden") === "true") {
      return true;
    }
    return false;
  }

  function snapshot(doc, limits) {
    const maxInteractive = (limits && limits.maxInteractive) || 80;
    const maxLines = (limits && limits.maxLines) || 160;
    const maxChars = (limits && limits.maxChars) || 8000;
    const refs = {};
    let count = 0;
    const lines = [];
    const url = doc.URL || (doc.location && doc.location.href) || "";
    lines.push("url: " + url);
    lines.push("title: " + (doc.title || ""));

    function walk(el) {
      if (!el || lines.length >= maxLines) return;
      const tag = (el.tagName || "").toLowerCase();
      if (tag === "script" || tag === "style" || tag === "noscript") return;
      const role = roleOf(el);
      const interactive =
        interactiveTags.has(tag) || interactiveRoles.has(role);
      if (role && !isHidden(el) && (interactive || role === "heading")) {
        const name = nameOf(el);
        if (interactive && count < maxInteractive && role !== "heading") {
          count += 1;
          const ref = "@" + count;
          refs[ref] = el;
          let extra = "";
          if (
            el.value != null &&
            String(el.value) &&
            (role === "textbox" || role === "combobox" || role === "searchbox")
          ) {
            extra = " value=" + JSON.stringify(String(el.value).slice(0, 60));
          }
          lines.push(
            "[" + ref + "] " + role + (name ? " " + JSON.stringify(name) : "") + extra
          );
        } else if (role === "heading" && name) {
          lines.push("heading " + JSON.stringify(name));
        }
      }
      const children = el.children ? Array.prototype.slice.call(el.children) : [];
      for (let i = 0; i < children.length; i += 1) {
        walk(children[i]);
      }
    }

    walk(doc.body || doc.documentElement || doc);
    doc.__agentBrowserRefs = refs;
    let text = lines.join("\n");
    if (text.length > maxChars) {
      text = text.slice(0, maxChars) + "\n…";
    }
    return {
      url: url,
      title: doc.title || "",
      text: text,
      refs: Object.keys(refs),
    };
  }

  function resolve(doc, ref) {
    const refs = doc.__agentBrowserRefs || {};
    const el = refs[ref];
    if (!el) {
      throw new Error("unknown ref " + ref);
    }
    return el;
  }

  function dispatch(el, type) {
    if (typeof el.dispatchEvent !== "function" || typeof Event !== "function") {
      return;
    }
    el.dispatchEvent(new Event(type, { bubbles: true }));
  }

  async function run(actions, doc, limits) {
    const results = [];
    const list = actions || [];
    for (let i = 0; i < list.length; i += 1) {
      const action = list[i] || {};
      const op = action.op;
      try {
        if (op === "click") {
          const el = resolve(doc, action.ref);
          if (typeof el.click === "function") el.click();
          results.push({ op: op, ok: true, ref: action.ref });
        } else if (op === "fill" || op === "type") {
          const el = resolve(doc, action.ref);
          if (typeof el.focus === "function") el.focus();
          const text = action.text == null ? "" : String(action.text);
          if ("value" in el) {
            el.value = action.append ? String(el.value || "") + text : text;
          } else if (el.isContentEditable) {
            el.textContent = (action.append ? el.textContent || "" : "") + text;
          } else {
            throw new Error("element is not editable");
          }
          dispatch(el, "input");
          dispatch(el, "change");
          results.push({ op: op, ok: true, ref: action.ref });
        } else if (op === "press") {
          const target = doc.activeElement || doc.body || doc;
          if (
            typeof target.dispatchEvent === "function" &&
            typeof KeyboardEvent === "function"
          ) {
            target.dispatchEvent(
              new KeyboardEvent("keydown", { key: action.key, bubbles: true })
            );
            target.dispatchEvent(
              new KeyboardEvent("keyup", { key: action.key, bubbles: true })
            );
          }
          results.push({ op: op, ok: true, key: action.key });
        } else if (op === "select") {
          const el = resolve(doc, action.ref);
          el.value = action.value;
          dispatch(el, "change");
          results.push({ op: op, ok: true, ref: action.ref });
        } else if (op === "scroll") {
          if (action.ref) {
            const el = resolve(doc, action.ref);
            if (typeof el.scrollIntoView === "function") el.scrollIntoView();
          } else if (doc.defaultView && doc.defaultView.scrollBy) {
            doc.defaultView.scrollBy(0, action.y || 400);
          }
          results.push({ op: op, ok: true });
        } else if (op === "eval") {
          const value = (0, eval)(action.expression);
          results.push({ op: op, ok: true, value: value });
        } else if (op === "wait") {
          if (action.ms) {
            await new Promise((resolveWait) => setTimeout(resolveWait, action.ms));
          }
          if (action.selector && doc.querySelector) {
            const started = Date.now();
            const timeout = action.timeoutMs || 5000;
            while (!doc.querySelector(action.selector)) {
              if (Date.now() - started > timeout) {
                throw new Error("timeout waiting for " + action.selector);
              }
              await new Promise((resolveWait) => setTimeout(resolveWait, 50));
            }
          }
          results.push({ op: op, ok: true });
        } else if (op === "snapshot" || op === "capture") {
          results.push({ op: op, ok: true });
        } else {
          throw new Error("unknown op " + op);
        }
      } catch (err) {
        results.push({
          op: op,
          ok: false,
          error: String((err && err.message) || err),
        });
        if (action.stopOnError !== false) {
          break;
        }
      }
    }
    return { results: results, snapshot: snapshot(doc, limits) };
  }

  return { run: run, snapshot: snapshot };
}

if (typeof module !== "undefined" && module.exports) {
  module.exports = { createAgentBrowserRuntime: createAgentBrowserRuntime };
}

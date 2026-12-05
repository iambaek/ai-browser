"use strict";

// Compact semantic snapshot. The browser builds the same text from the
// accessibility tree and a pierced DOM (open and closed shadow roots,
// cross-origin frames). This module is the contract the Linux tests lock.
// Refs are @N and stay stable for the same key until the document generation
// changes (a navigation).

function createSemanticSnapshot() {
  function roleOf(node) {
    if (node.role) {
      return String(node.role).toLowerCase();
    }
    const tag = String(node.tag || "").toLowerCase();
    if (tag === "a") return "link";
    if (tag === "button") return "button";
    if (tag === "textarea") return "textbox";
    if (tag === "select") return "combobox";
    if (tag === "h1" || tag === "h2" || tag === "h3") return "heading";
    if (tag === "input") {
      const type = String(node.type || "text").toLowerCase();
      if (type === "checkbox") return "checkbox";
      if (type === "radio") return "radio";
      if (type === "button" || type === "submit") return "button";
      if (type === "hidden") return "";
      return "textbox";
    }
    return "";
  }

  function interesting(role) {
    return (
      role === "heading" ||
      role === "link" ||
      role === "button" ||
      role === "textbox" ||
      role === "checkbox" ||
      role === "radio" ||
      role === "combobox" ||
      role === "tab" ||
      role === "switch"
    );
  }

  function assign(state, key) {
    if (!key) {
      return null;
    }
    if (Object.prototype.hasOwnProperty.call(state.map, key)) {
      return state.map[key];
    }
    const n = state.next;
    state.next += 1;
    state.map[key] = n;
    return n;
  }

  function walk(node, state, lines, limits, depth) {
    if (!node || lines.length >= limits.maxLines) {
      return;
    }
    if (node.frame) {
      const origin = node.frame.crossOrigin ? "cross-origin" : "same-origin";
      lines.push(
        "  ".repeat(depth) +
          "frame " +
          origin +
          " " +
          (node.frame.url || "")
      );
    }
    const role = roleOf(node);
    const shadow = node.shadow === "open" || node.shadow === "closed" ? node.shadow : "";
    if (interesting(role) && lines.length < limits.maxLines) {
      const key = node.key || node.backendNodeId || node.id || "";
      const ref = role === "heading" ? null : assign(state, String(key));
      const name = node.name ? JSON.stringify(String(node.name).slice(0, 80)) : "";
      let line = "  ".repeat(depth);
      if (ref != null) {
        line += "[@" + ref + "] ";
      }
      line += role;
      if (name) {
        line += " " + name;
      }
      if (shadow) {
        line += " shadow=" + shadow;
      }
      if (node.value != null && String(node.value) && role === "textbox") {
        line += " value=" + JSON.stringify(String(node.value).slice(0, 60));
      }
      lines.push(line);
    } else if (shadow && node.children && node.children.length) {
      lines.push("  ".repeat(depth) + "shadow=" + shadow);
    }
    const children = node.children || [];
    for (let i = 0; i < children.length; i += 1) {
      walk(children[i], state, lines, limits, depth + (node.frame ? 1 : 0));
    }
  }

  function format(root, previous, limits) {
    const bounds = {
      maxLines: (limits && limits.maxLines) || 160,
      maxChars: (limits && limits.maxChars) || 8000,
    };
    const state = {
      map: Object.assign({}, (previous && previous.map) || {}),
      next: (previous && previous.next) || 1,
    };
    const lines = [];
    lines.push("url: " + ((root && root.url) || ""));
    lines.push("title: " + ((root && root.title) || ""));
    walk(root, state, lines, bounds, 0);
    let text = lines.join("\n");
    if (text.length > bounds.maxChars) {
      text = text.slice(0, bounds.maxChars) + "\n…";
    }
    return { text: text, map: state.map, next: state.next };
  }

  return { format: format };
}

if (typeof module !== "undefined" && module.exports) {
  module.exports = { createSemanticSnapshot: createSemanticSnapshot };
}

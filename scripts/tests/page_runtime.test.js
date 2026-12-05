const test = require("node:test");
const assert = require("node:assert/strict");
const crypto = require("node:crypto");
const path = require("node:path");

const { createAgentBrowserRuntime } = require(
  path.join(__dirname, "..", "protocol", "page_runtime.js")
);

function element(tag, attributes, children, extra) {
  return {
    tagName: tag.toUpperCase(),
    attributes: attributes || {},
    children: children || [],
    textContent: (extra && extra.text) || "",
    value: extra && Object.prototype.hasOwnProperty.call(extra, "value") ? extra.value : undefined,
    clicked: false,
    getAttribute(name) {
      return Object.prototype.hasOwnProperty.call(this.attributes, name)
        ? this.attributes[name]
        : null;
    },
    click() {
      this.clicked = true;
    },
    focus() {
      this.focused = true;
    },
    dispatchEvent() {},
  };
}

function documentWith(body) {
  return {
    URL: "https://example.com/login",
    title: "Sign in",
    body,
  };
}

test("snapshot assigns refs and batch actions share one run", async () => {
  const email = element("input", { type: "email", placeholder: "Email" }, [], { value: "" });
  const button = element("button", {}, [], { text: "Sign in" });
  const heading = element("h1", {}, [], { text: "Welcome" });
  const body = element("body", {}, [heading, email, button]);
  const doc = documentWith(body);
  const runtime = createAgentBrowserRuntime();
  const result = await runtime.run(
    [
      { op: "fill", ref: "@1", text: "a@example.com" },
      { op: "click", ref: "@2" },
    ],
    doc,
    { maxChars: 2000 }
  );
  assert.equal(result.results.length, 1);
  assert.equal(result.results[0].ok, false);
  assert.match(result.results[0].error, /unknown ref/);

  const first = runtime.snapshot(doc, {});
  assert.deepEqual(first.refs, ["@1", "@2"]);
  assert.match(first.text, /\[@1\] textbox "Email"/);
  assert.match(first.text, /\[@2\] button "Sign in"/);
  assert.match(first.text, /heading "Welcome"/);

  const second = await runtime.run(
    [
      { op: "fill", ref: "@1", text: "a@example.com" },
      { op: "click", ref: "@2" },
    ],
    doc,
    {}
  );
  assert.equal(second.results[0].ok, true);
  assert.equal(second.results[1].ok, true);
  assert.equal(email.value, "a@example.com");
  assert.equal(button.clicked, true);
  assert.match(second.snapshot.text, /value="a@example.com"/);
});

test("chrome mac secret parameters round-trip", () => {
  const secret = "peanuts";
  const plain = "cookie-value";
  const key = crypto.pbkdf2Sync(secret, "saltysalt", 1003, 16, "sha1");
  const iv = Buffer.alloc(16, 0x20);
  const cipher = crypto.createCipheriv("aes-128-cbc", key, iv);
  const blob = Buffer.concat([
    Buffer.from("v10"),
    cipher.update(plain, "utf8"),
    cipher.final(),
  ]);
  assert.equal(key.toString("hex"), "d9a09d499b4e1b7461f28e67972c6dbd");
  assert.equal(blob.toString("hex"), "76313091ad93c1f656dbad529c869b2c9beead");
  const decipher = crypto.createDecipheriv("aes-128-cbc", key, iv);
  const decoded = Buffer.concat([
    decipher.update(blob.subarray(3)),
    decipher.final(),
  ]).toString("utf8");
  assert.equal(decoded, plain);

  const host = ".example.com";
  const hash = crypto.createHash("sha256").update(host).digest();
  const cipher2 = crypto.createCipheriv("aes-128-cbc", key, iv);
  const hashed = Buffer.concat([
    Buffer.from("v10"),
    cipher2.update(Buffer.concat([hash, Buffer.from(plain)])),
    cipher2.final(),
  ]);
  assert.equal(
    hashed.toString("hex"),
    "763130bfd1db3abcef87f1fa5a40b21d11eaaa9a030da41e8699c59583ed42e94a5d1cec36555a644d684d0844aae6d013a05e"
  );
});

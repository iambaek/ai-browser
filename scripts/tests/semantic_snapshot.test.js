const test = require("node:test");
const assert = require("node:assert/strict");
const path = require("node:path");

const { createSemanticSnapshot } = require(
  path.join(__dirname, "..", "protocol", "semantic_snapshot.js")
);

function checkout() {
  return {
    url: "https://shop.example/pay",
    title: "Pay",
    children: [
      { key: "h1", role: "heading", name: "Checkout" },
      { key: "email", role: "textbox", name: "Email", value: "" },
      {
        key: "card-host",
        shadow: "closed",
        children: [
          { key: "card", role: "textbox", name: "Card number", shadow: "closed" },
        ],
      },
      {
        key: "stripe-frame",
        frame: { url: "https://js.stripe.com/v3", crossOrigin: true },
        children: [{ key: "pay", role: "button", name: "Pay" }],
      },
    ],
  };
}

test("assigns stable @N refs across shadow DOM and cross-origin frames", () => {
  const snap = createSemanticSnapshot();
  const first = snap.format(checkout(), null, {});
  assert.match(first.text, /\[@1\] textbox "Email"/);
  assert.match(first.text, /shadow=closed/);
  assert.match(first.text, /\[@2\] textbox "Card number" shadow=closed/);
  assert.match(first.text, /frame cross-origin https:\/\/js\.stripe\.com\/v3/);
  assert.match(first.text, /\[@3\] button "Pay"/);
  assert.match(first.text, /heading "Checkout"/);

  const second = snap.format(checkout(), first, {});
  assert.equal(second.map.email, first.map.email);
  assert.equal(second.map.card, first.map.card);
  assert.equal(second.map.pay, first.map.pay);
  assert.match(second.text, /\[@1\] textbox "Email"/);
  assert.match(second.text, /\[@3\] button "Pay"/);
});

test("a new node does not reuse a ref from an earlier node", () => {
  const snap = createSemanticSnapshot();
  const first = snap.format(checkout(), null, {});
  const added = checkout();
  added.children.push({ key: "coupon", role: "textbox", name: "Coupon" });
  const second = snap.format(added, first, {});
  assert.equal(second.map.coupon, first.next);
  assert.match(second.text, /\[@4\] textbox "Coupon"/);
});

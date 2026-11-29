// Testes de static/js/time-format.js (node:test).
import { test } from "node:test";
import assert from "node:assert/strict";
import { parseOffset, orb } from "../../static/js/time-format.js";

test("parseOffset", () => {
  assert.equal(parseOffset("-03:00"), -10800);
  assert.equal(parseOffset("+05:30"), 19800);
  assert.equal(parseOffset("−02:30"), -9000);
  assert.equal(parseOffset("+18:00"), 64800);
  assert.equal(parseOffset("+18:01"), null);
  assert.equal(parseOffset("-03:60"), null);
  assert.equal(parseOffset("03:00"), null);
  assert.equal(parseOffset("x"), null);
});

test("orb", () => {
  assert.equal(orb(1.55), "1°33′");
  assert.equal(orb(0.9999), "1°00′");
});

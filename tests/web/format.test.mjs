// Testes de static/js/time-format.js (node:test).
import { test } from "node:test";
import assert from "node:assert/strict";
import { parseOffset, formatOffset, formatBirthLocal, formatTimestamp, formatDateFull, orb } from "../../static/js/time-format.js";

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

test("formatOffset", () => {
  assert.equal(formatOffset(-10800), "-03:00");
  assert.equal(formatOffset(19800), "+05:30");
  assert.equal(formatOffset(0), "+00:00");
  assert.equal(parseOffset(formatOffset(-9000)), -9000);
});

test("formatBirthLocal", () => {
  assert.equal(formatBirthLocal("1990-05-15", "10:30:00"), "15/05/90 10:30");
  assert.equal(formatBirthLocal("0999-01-02", "07:05"), "02/01/99 07:05");
});

test("formatTimestamp", () => {
  const iso = new Date(2026, 10, 9, 8, 5).toISOString();
  assert.equal(formatTimestamp(iso), "09/11/26 08:05");
  assert.equal(formatTimestamp(""), "—");
});

test("formatDateFull", () => {
  assert.equal(formatDateFull("1890-05-15"), "15/05/1890");
});

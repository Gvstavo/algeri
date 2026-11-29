// Testes da geometria da roda (node:test, sem dependências).
// Rodar: node --test tests/web/
import { test } from "node:test";
import assert from "node:assert/strict";
import { spread, delta, norm, screenAngle } from "../../static/js/wheel/geometry.js";
import { formatLon } from "../../static/js/glyphs.js";

function minGap(pos) {
  const s = [...pos].sort((a, b) => a - b);
  let m = 360;
  for (let i = 0; i < s.length; i++) m = Math.min(m, norm(s[(i + 1) % s.length] - s[i]) || 360);
  return m;
}

test("ângulo de tela: ASC às 9 h", () => {
  assert.equal(screenAngle(100, 100), 180);
  assert.equal(screenAngle(190, 100), 270);
  assert.equal(delta(350, 10), 20);
  assert.equal(delta(10, 350), -20);
});

test("spread mantém posições já afastadas", () => {
  assert.deepEqual(spread([10, 100, 200], 7), [10, 100, 200]);
  assert.deepEqual(spread([], 7), []);
});

test("spread separa grupo e preserva a ordem", () => {
  const out = spread([10, 11, 12], 7);
  assert.ok(minGap(out) >= 7 - 1e-9);
  assert.ok(delta(out[0], out[1]) > 0 && delta(out[1], out[2]) > 0);
  assert.ok(Math.abs(out[1] - 11) < 1e-9); // centro do grupo
});

test("spread trata o grupo que atravessa 0°", () => {
  const out = spread([358, 359, 1, 2, 180], 7);
  assert.ok(minGap(out) >= 7 - 1e-9);
  assert.ok(delta(out[0], out[1]) > 0 && delta(out[2], out[3]) > 0);
});

test("spread fecha a volta quando os extremos se encostam", () => {
  const lons = Array.from({ length: 40 }, (_, i) => i * 9); // 40 × 9° = 360°
  const out = spread(lons, 10); // reduz para 9°
  assert.ok(minGap(out) >= 9 - 1e-6);
});

test("formatLon arredonda na longitude inteira", () => {
  assert.deepEqual(
    { s: formatLon(179.9999).sign.id, t: formatLon(179.9999).text },
    { s: "libra", t: "0°00′" },
  );
  assert.equal(formatLon(54.45637).text, "24°27′");
  assert.equal(formatLon(-0.5).sign.id, "pisces");
});

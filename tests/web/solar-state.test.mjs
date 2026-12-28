import { test } from "node:test";
import assert from "node:assert/strict";
import { solarState } from "../../static/js/tables/solar-state.js";

const sun = { id: "sun", longitude: 0 };
const planet = (longitude) => ({ id: "mercury", longitude });

test("classifica os limites de cazimi e combustão sem arredondar", () => {
  assert.equal(solarState(planet(0), sun), "cazimi");
  assert.equal(solarState(planet(17 / 60), sun), "cazimi");
  assert.equal(solarState(planet(17 / 60 + 0.00001), sun), "combusto");
  assert.equal(solarState(planet(8.5), sun), "combusto");
  assert.equal(solarState(planet(8.50001), sun), null);
  assert.equal(solarState(planet(359.9), sun), "cazimi");
  assert.equal(solarState(planet(352), sun), "combusto");
  assert.equal(solarState(sun, sun), null);
  assert.equal(solarState(planet(0), undefined), null);
});

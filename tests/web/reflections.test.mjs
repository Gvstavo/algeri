import { test } from "node:test";
import assert from "node:assert/strict";
import { antiscia, contraAntiscia } from "../../static/js/wheel/reflections.js";

test("antíscia reflete no eixo dos solstícios e contra-antíscia é o ponto oposto", () => {
  assert.equal(antiscia(10), 170);
  assert.equal(antiscia(200), 340);
  assert.equal(antiscia(90), 90);
  assert.equal(contraAntiscia(10), 350);
  assert.equal(contraAntiscia(200), 160);
});


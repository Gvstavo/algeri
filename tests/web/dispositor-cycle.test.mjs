import { test } from "node:test";
import assert from "node:assert/strict";
import { dispositorCycle } from "../../static/js/wheel/dispositor-cycle.js";

const chart = (ruler, rulers) => ({
  angles: { asc_rulers: { domicile: ruler } },
  planets: Object.entries(rulers).map(([id, domicile]) => ({ id, rulers: { domicile } })),
});

test("para no primeiro planeta em domicílio", () => {
  assert.deepEqual(dispositorCycle(chart("moon", { moon: "saturn", saturn: "saturn" })),
    { chain: ["moon", "saturn"], ending: "domicile" });
  assert.deepEqual(dispositorCycle(chart("saturn", { saturn: "saturn" })),
    { chain: ["saturn"], ending: "domicile" });
});

test("fecha a cadeia ao reencontrar um planeta depois do regente do Ascendente", () => {
  assert.deepEqual(dispositorCycle(chart("moon", { moon: "venus", venus: "mars", mars: "venus" })),
    { chain: ["moon", "venus", "mars", "venus"], ending: "repeat" });
});

import { test } from "node:test";
import assert from "node:assert/strict";
import { encodeInterpretation, decodeInterpretation, matchesInterpretation, loadInterpretations, paginateInterpretations } from "../../static/js/general-notes.js";

const chart = {
  planets: [{ id: "mercury", sign: "cancer", house: 9 }, { id: "sun", sign: "pisces", house: 5 },
    { id: "saturn", sign: "capricorn", house: 3 }],
  aspects: [{ first: "sun", second: "mercury", type: "trine" }, { first: "mercury", second: "saturn", type: "conjunction" }],
};

test("combina os critérios e aceita a ordem inversa do aspecto", () => {
  assert.equal(matchesInterpretation(chart, { planet: "mercury" }), true);
  assert.equal(matchesInterpretation(chart, { planet: "mercury", sign: "cancer", house: "9", aspect: "trine", other: "sun", otherSign: "pisces" }), true);
  assert.equal(matchesInterpretation(chart, { planet: "mercury", house: "11" }), false);
  assert.equal(matchesInterpretation(chart, { planet: "mercury", aspect: "trine", other: "saturn" }), false);
  assert.equal(matchesInterpretation(chart, { planet: "mercury", aspect: "trine", otherSign: "capricorn" }), false);
  assert.equal(matchesInterpretation(chart, { planet: "mercury", aspect: "conjunction", other: "saturn", otherSign: "capricorn" }), true);
});

test("preserva texto e ignora notas sem critérios válidos", () => {
  const criteria = { planet: "mercury", sign: "taurus" };
  assert.deepEqual(decodeInterpretation(encodeInterpretation(criteria, "Linha 1\nLinha 2")), { criteria, body: "Linha 1\nLinha 2" });
  assert.equal(decodeInterpretation("Nota normal"), null);
  assert.equal(decodeInterpretation('<!-- algedi-interpretacao-v1 {} -->\nTexto'), null);
});

test("percorre todas as páginas das notas gerais", async () => {
  const api = { async list({ cursor }) { return cursor
    ? { notes: [{ id: "b", body_md: encodeInterpretation({ planet: "sun" }, "B") }], next_cursor: null }
    : { notes: [{ id: "a", body_md: "Comum" }], next_cursor: "proxima" }; } };
  assert.deepEqual((await loadInterpretations(api)).map((n) => n.id), ["b"]);
});

test("encontra Júpiter em Câncer no mapa de referência", async () => {
  const { readFile } = await import("node:fs/promises");
  const { chart: reference } = JSON.parse(await readFile(new URL("../../static/fixtures/compute-sao-paulo-1990.json", import.meta.url)));
  assert.equal(matchesInterpretation(reference, { planet: "jupiter", sign: "cancer", house: "", aspect: "", other: "", otherSign: "" }), true);
});

test("pagina e busca em todas as interpretações, ajustando a última página", () => {
  const entries = Array.from({ length: 41 }, (_, i) => ({ title: `Nota ${i + 1}`, body: i === 40 ? "Especial" : "", criteria: { planet: "mercury" } }));
  assert.deepEqual(paginateInterpretations(entries, "", 2).items.map((n) => n.title), entries.slice(20, 40).map((n) => n.title));
  assert.equal(paginateInterpretations(entries, "especial", 3).items[0].title, "Nota 41");
  assert.equal(paginateInterpretations(entries.slice(0, 40), "", 3).current, 2);
  assert.equal(paginateInterpretations(entries, "inexistente", 1).total, 0);
});

 test("filtra conjunções de estrelas fixas pelo planeta e nome", () => {
  const withStars = { ...chart, star_conjunctions: [{ star: "Algol", point: "mercury" }] };
  assert.equal(matchesInterpretation(withStars, { planet: "mercury", star: " algol " }), true);
  assert.equal(matchesInterpretation(withStars, { planet: "sun", star: "Algol" }), false);
  assert.equal(matchesInterpretation(withStars, { planet: "mercury", star: "Spica" }), false);
  const criteria = { planet: "mercury", star: "Algol" };
  assert.deepEqual(decodeInterpretation(encodeInterpretation(criteria, "Texto")).criteria, criteria);
});

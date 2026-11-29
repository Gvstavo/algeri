// Testes de static/js/route-match.js (node:test).
import { test } from "node:test";
import assert from "node:assert/strict";
import { compile, match } from "../../static/js/route-match.js";

// Ordem de registro proposital: o padrão antes da rota literal.
const routes = ["/mapas", "/mapas/:id", "/mapas/:id/editar", "/mapas/novo"].map(compile);
const hit = (p) => { const m = match(routes, p); return m && [m.route.path, m.params]; };

test("rota literal vence o padrão", () => {
  assert.deepEqual(hit("/mapas/novo"), ["/mapas/novo", {}]);
});

test("parâmetros", () => {
  assert.deepEqual(hit("/mapas/01JDZ7Q2W8T3M4N5P6R7S8T9V0"), ["/mapas/:id", { id: "01JDZ7Q2W8T3M4N5P6R7S8T9V0" }]);
  assert.deepEqual(hit("/mapas/01JD/editar"), ["/mapas/:id/editar", { id: "01JD" }]);
});

test("desconhecido e id inválido", () => {
  assert.equal(hit("/nada"), null);
  assert.equal(hit("/mapas/../conta"), null);
  assert.equal(hit("/mapas/a-b"), null);
});

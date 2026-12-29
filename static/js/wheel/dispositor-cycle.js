import { h } from "../dom.js";
import { label, nameOf } from "../tables/format.js";

export function dispositorCycle(chart) {
  const planets = new Map(chart.planets.map((planet) => [planet.id, planet]));
  const chain = [];
  const seen = new Set();
  let current = chart.angles.asc_rulers?.domicile;

  while (planets.has(current)) {
    chain.push(current);
    if (seen.has(current)) return { chain, ending: "repeat" };
    seen.add(current);

    const next = planets.get(current).rulers?.domicile;
    if (next === current) return { chain, ending: "domicile" };
    current = next;
  }
  return { chain, ending: "unavailable" };
}

export function cycleText(chart) {
  const { chain, ending } = dispositorCycle(chart);
  const last = nameOf(chain.at(-1));
  const status = {
    domicile: `Termina com ${last} em domicílio.`,
    repeat: `O ciclo volta a ${last}.`,
    unavailable: "Dados de regência insuficientes para completar o ciclo.",
  };
  return { chain, status: status[ending] };
}

export function renderDispositorCycle(chart) {
  const { chain, status } = cycleText(chart);
  return h("section", { class: "dispositor-cycle", "aria-labelledby": "dispositor-cycle-title" },
    h("h2", { id: "dispositor-cycle-title" }, "Ciclo"),
    chain.length ? h("p", { class: "muted" }, "Do regente do Ascendente aos seus dispositores") : null,
    chain.length ? h("ol", { role: "list" }, chain.map((id, index) =>
      h("li", {}, index ? h("span", { "aria-hidden": "true" }, "→") : null, label(id)))) : null,
    h("p", {}, status));
}

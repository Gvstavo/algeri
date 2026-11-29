// Prévia do mapa (/mapa): roda e tabelas do último cálculo.
import { h } from "../dom.js";
import { fixtureMode } from "../api.js";
import "../components/astro-wheel.js";
import "../tables/dignity-table.js";
import "../tables/aspect-table.js";
import "../tables/points-table.js";
import "../tables/stars-table.js";

const WARNINGS = {
  placidus_fallback_equal: "Latitude acima de ~66°: Placidus não é definido aqui; usadas Casas Iguais a partir do Ascendente.",
  borrowed_offset: "O offset forçado veio de outra data (sem essa opção na data pedida).",
};

async function loadLast() {
  const saved = sessionStorage.getItem("algedi_last");
  if (saved) return JSON.parse(saved);
  if (fixtureMode()) {
    const result = await (await fetch("/fixtures/compute-sao-paulo-1990.json")).json();
    return { birth: { date: "1990-05-15", time: "10:30:00", place: { name: "São Paulo" } }, result };
  }
  return null;
}

export function renderChart(outlet) {
  document.title = "Algedi · mapa";
  loadLast().then((last) => {
    if (!last) {
      outlet.append(h("h1", {}, "Mapa"), h("p", {}, "Nenhum mapa calculado. ", h("a", { href: "/" }, "Calcular um mapa")));
      return;
    }
    const { birth, result } = last;
    const { chart, time } = result;
    const [y, m, d] = birth.date.split("-");
    const warnings = [...chart.warnings, ...(time.warnings ?? [])].map((w) => WARNINGS[w] ?? w);
    const make = (tag) => { const el = h(tag, {}); el.chart = chart; return el; };
    document.title = `Algedi · ${birth.place?.name ?? "mapa"}`;
    outlet.append(...[
      h("header", { class: "chart-head" },
        h("h1", {}, birth.place?.name ?? "Mapa"),
        h("p", {}, `${d}/${m}/${y} às ${birth.time.slice(0, 5)} · `, h("strong", {}, time.result.label),
          ` · ${chart.sect === "diurnal" ? "mapa diurno" : "mapa noturno"}`)),
      warnings.length ? h("ul", { class: "warnings", role: "note" }, warnings.map((w) => h("li", {}, w))) : null,
      h("div", { class: "chart-grid" }, make("astro-wheel"),
        h("div", { class: "tables" }, make("dignity-table"), make("aspect-table"))),
      h("div", { class: "tables two" }, make("points-table"), make("stars-table")),
    ].filter(Boolean));
  }).catch((e) => outlet.append(h("p", { class: "error", role: "alert" }, e.message)));
}

// Prévia do mapa (/mapa): roda e tabelas do último cálculo; com sessão,
// permite salvar. chartView também serve ao mapa salvo (/mapas/{id}).
import { h, withBusy } from "../dom.js";
import { charts, fixtureMode } from "../api.js";
import { navigate } from "../router.js";
import { session } from "../session.js";
import { formatBirthLocal, formatDateFull } from "../time-format.js";
import "../components/astro-wheel.js";
import { wheelExport } from "../components/wheel-export.js";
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

// Cabeçalho, avisos, roda e tabelas. extra: nós a mais nos avisos.
export function chartView({ title, birth, result, extraWarnings = [] }) {
  const { chart, time } = result;
  const warnings = [...chart.warnings, ...(time.warnings ?? [])].map((w) => WARNINGS[w] ?? w);
  const make = (tag) => { const el = h(tag, {}); el.chart = chart; return el; };
  const all = [...warnings.map((w) => h("li", {}, w)), ...extraWarnings];
  const sect = chart.sect === "diurnal" ? "mapa diurno" : "mapa noturno";
  const place = birth.place?.name ?? "";
  const when = formatBirthLocal(birth.date, birth.time);
  const subtitle = `${place} · ${when} · ${time.result.label} · ${sect}`;
  const wheel = make("astro-wheel");
  return [
    h("header", { class: "chart-head" },
      h("h1", {}, title),
      h("p", {}, `${place} · `, h("time", { datetime: birth.date, title: formatDateFull(birth.date) }, when), " · ",
        h("strong", {}, time.result.label), ` · ${sect}`)),
    all.length ? h("ul", { class: "warnings", role: "note" }, all) : null,
    wheelExport(wheel, { title, subtitle }),
    h("div", { class: "chart-grid" }, wheel,
      h("div", { class: "tables" }, make("dignity-table"), make("aspect-table"))),
    h("div", { class: "tables two" }, make("points-table"), make("stars-table")),
  ].filter(Boolean);
}

function saveForm(birth) {
  const name = h("input", { id: "save-name", type: "text", required: true, maxlength: 200, value: birth.place?.name ?? "" });
  const error = h("p", { class: "error", role: "alert" });
  const button = h("button", { type: "submit" }, "Salvar");
  const form = h("form", { class: "save-chart no-print" },
    h("label", { for: "save-name" }, "Nome para salvar este mapa"),
    h("div", { class: "inline" }, name, button), error);
  form.addEventListener("submit", (e) => {
    e.preventDefault();
    if (!name.value.trim()) return void (error.textContent = "Dê um nome ao mapa.");
    withBusy(button, async () => {
      try {
        const saved = await charts.create(name.value.trim(), birth);
        navigate(`/mapas/${saved.id}`);
      } catch (err) {
        error.textContent = err.message;
      }
    });
  });
  return form;
}

export function renderChart(outlet, _params, signal) {
  document.title = "Algedi · mapa";
  loadLast().then((last) => {
    if (signal.aborted) return;
    if (!last) {
      outlet.append(h("h1", {}, "Mapa"), h("p", {}, "Nenhum mapa calculado. ", h("a", { href: "/" }, "Calcular um mapa")));
      return;
    }
    document.title = `Algedi · ${last.birth.place?.name ?? "mapa"}`;
    outlet.append(...chartView({ title: last.birth.place?.name ?? "Mapa", birth: last.birth, result: last.result }));
    if (session.user && last.birth.place?.tz_id) outlet.append(saveForm(last.birth));
  }).catch((e) => signal.aborted || outlet.append(h("p", { class: "error", role: "alert" }, e.message)));
}

// Prévia do mapa (/mapa): roda e tabelas do último cálculo; com sessão,
// permite salvar. chartView também serve ao mapa salvo (/mapas/{id}).
import { criteriaLabel, loadInterpretations, matchesInterpretation } from "../general-notes.js";
import { renderMarkdown } from "../components/notes-panel.js";
import { h, withBusy } from "../dom.js";
import { charts, compute, fixtureMode, notes } from "../api.js";
import { navigate } from "../router.js";
import { session } from "../session.js";
import { formatBirthLocal, formatDateFull, orb } from "../time-format.js";
import "../components/astro-wheel.js";
import { birthForm } from "../components/birth-form.js";
import { formatLon, glyphFor, ELEMENT_NAMES } from "../glyphs.js";
import { wheelExport } from "../components/wheel-export.js";
import { renderDispositorCycle } from "../wheel/dispositor-cycle.js";
import { antiscia, contraAntiscia } from "../wheel/reflections.js";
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

function matchingNoteReader(notesToRead, analysis) {
  const content = h("article", { class: "matching-note-content" });
  let selected;
  const searchText = (text) => text.toLocaleLowerCase("pt-BR").normalize("NFD").replace(/\p{M}/gu, "");
  const entries = notesToRead.map((note) => {
    const criteria = criteriaLabel(note.criteria);
    const entry = { note, criteria, search: searchText(`${note.title} ${criteria}`) };
    entry.button = h("button", { type: "button", "aria-pressed": "false", onclick: () => showNote(entry) }, note.title);
    entry.item = h("li", {}, entry.button);
    return entry;
  });

  function showNote(entry) {
    if (entry === selected) return;
    selected?.button.setAttribute("aria-pressed", "false");
    selected = entry;
    content.hidden = !entry;
    if (!entry) return;
    entry.button.setAttribute("aria-pressed", "true");
    content.replaceChildren(h("h3", {}, entry.note.title), h("p", { class: "muted" }, entry.criteria),
      h("div", { class: "prose note-body" }, renderMarkdown(entry.note.body)),
      h("button", { type: "button", class: "no-print", onclick: () => {
        analysis.appendInterpretation(entry.note.body);
        analysis.scrollIntoView({ block: "nearest" });
      } }, "Colar ao final"));
  }

  showNote(entries[0]);
  if (entries.length === 1) return content;

  const search = h("input", { type: "search" });
  const empty = h("p", { class: "muted small", role: "status", hidden: true }, "Nenhuma nota encontrada para essa busca.");
  const list = h("ul", { class: "matching-note-list", "aria-label": "Notas correspondentes" }, entries.map((entry) => entry.item));
  search.addEventListener("input", () => {
    const query = searchText(search.value.trim());
    for (const entry of entries) entry.item.hidden = !entry.search.includes(query);
    const first = entries.find((entry) => !entry.item.hidden);
    list.hidden = !first;
    empty.hidden = !!first;
    if (!selected || selected.item.hidden) showNote(first);
    list.scrollTop = 0;
  });
  return h("div", { class: "matching-note-reader" },
    h("div", { class: "matching-note-picker no-print" }, h("label", {}, "Buscar por título ou critério", search), list, empty),
    content);
}

// Cabeçalho, avisos, roda e tabelas. extra: nós a mais nos avisos.
export function chartView({ title, birth, result, extraWarnings = [], reflections = null, analysis = null }) {
  const { chart, time } = result;
  document.body.dataset.chartSect = chart.sect;
  document.body.dataset.chartTheme = session.settings?.chart_theme ?? "sect";
  const warnings = [...chart.warnings, ...(time.warnings ?? [])].map((w) => WARNINGS[w] ?? w);
  const make = (tag) => { const el = h(tag, {}); el.chart = chart; return el; };
  const all = [...warnings.map((w) => h("li", {}, w)), ...extraWarnings];
  const sect = chart.sect === "diurnal" ? "mapa diurno" : "mapa noturno";
  const place = birth.place?.name ?? "";
  const when = formatBirthLocal(birth.date, birth.time);
  const subtitle = `${place} · ${when} · ${time.result.label} · ${sect}`;
  const wheel = h("astro-wheel", {});
  wheel.colors = session.settings?.visual_colors;
  const selectedReflections = reflections ?? { antiscia: !!session.settings?.show_antiscia, contra: !!session.settings?.show_contra_antiscia };
  wheel.reflections = selectedReflections;
  wheel.chart = chart;
  const info = h("aside", { class: "planet-info", "aria-live": "polite" },
    h("p", {}, "Selecione um corpo, ângulo ou aspecto na roda para ver seus dados."));
  wheel.addEventListener("body-select", (event) => {
    if (!event.detail) {
      info.replaceChildren(h("p", {}, "Selecione um corpo, ângulo ou aspecto na roda para ver seus dados."));
      return;
    }
    if (event.detail.kind === "aspect") {
      const a = event.detail.aspect;
      const name = (id) => glyphFor(id)?.name ?? id;
      info.replaceChildren(h("h2", {}, name(a.type)),
        h("p", {}, `${name(a.first)} · ${name(a.second)}`),
        h("dl", {}, h("dt", {}, "Orbe"), h("dd", {}, orb(a.orb)),
          h("dt", {}, "Movimento"), h("dd", {}, a.applying ? "aplicativo" : "separativo")));
      return;
    }
    const { id, kind } = event.detail;
    const angleLongitudes = { asc: chart.angles.asc, dsc: (chart.angles.asc + 180) % 360,
      mc: chart.angles.mc, ic: (chart.angles.mc + 180) % 360 };
    const original = chart.planets.find((p) => p.id === id);
    const body = (kind === "antiscia" || kind === "contra") && original
      ? { longitude: (kind === "antiscia" ? antiscia : contraAntiscia)(original.longitude) }
      : kind === "angle" ? { longitude: angleLongitudes[id] }
      : kind === "planet" ? chart.planets.find((p) => p.id === id)
      : kind === "star" ? chart.fixed_stars.find((s) => s.name === id)
      : id === "north_node" ? chart.nodes.north
      : id === "south_node" ? chart.nodes.south
      : chart.parts.find((p) => p.id === id);
    if (!body) return;
    const pos = formatLon(body.longitude);
    const row = (label, value) => [h("dt", {}, label), h("dd", {}, value)];
    const conjunctions = ["star", "antiscia", "contra"].includes(kind) ? [] : chart.star_conjunctions.filter((c) => c.point === id).sort((a, b) => a.orb - b.orb);
    const details = [h("h2", {}, kind === "star" ? body.name : kind === "angle" ? id.toUpperCase() : `${glyphFor(id)?.name ?? id}${kind === "antiscia" ? " · antíscia" : kind === "contra" ? " · contra-antíscia" : ""}`),
      h("p", {}, `${pos.text} ${pos.sign.name}`),
      h("dl", {}, row("Longitude", `${body.longitude.toFixed(4)}°`),
        Number.isFinite(body.latitude) ? row("Latitude", `${body.latitude.toFixed(4)}°`) : null,
        Number.isFinite(body.speed) ? row("Velocidade", `${body.speed.toFixed(4)}°/dia${body.retrograde ? " · retrógrado" : ""}`) : null,
        body.house != null ? row("Casa", String(body.house)) : null,
        Number.isFinite(body.magnitude) ? row("Magnitude", String(body.magnitude)) : null,
        row("Elemento", ELEMENT_NAMES[pos.sign.element]))];
    if (conjunctions.length) details.push(h("section", { class: "body-stars" }, h("h3", {}, "Estrelas fixas em conjunção"),
      h("ul", {}, conjunctions.map((c) => h("li", {}, `${c.star} · orbe ${orb(c.orb)}`)))));
    info.replaceChildren(...details);
  });
  const form = birthForm({ title: "Local e hora", submitLabel: "Calcular mapa", withName: true,
    nameRequired: false, name: title === place ? "" : title, initial: birth, reflectionOptions: selectedReflections,
    async onSubmit(nextBirth, name, nextReflections) {
      const nextResult = await compute(nextBirth);
      sessionStorage.setItem("algedi_last", JSON.stringify({ birth: nextBirth, result: nextResult, name, reflections: nextReflections }));
      navigate("/mapa");
    },
  });
  if (!analysis) {
    const draft = h("textarea", { rows: 8, "aria-label": "Rascunho da análise" });
    analysis = h("section", {}, h("h2", {}, "Rascunho da análise"),
      h("p", {}, "Salve o mapa para guardar sua análise."), draft);
    analysis.appendInterpretation = (text) => { draft.value += `${draft.value ? "\n\n" : ""}${text}`; draft.focus(); };
    analysis.exportAnalysis = async () => draft.value.trim() ? [{ title: "Rascunho", text: draft.value.trim() }] : [];
  }
  const matches = h("section", { class: "matching-notes", "aria-label": "Notas gerais correspondentes" }, h("h2", {}, "Notas gerais correspondentes"));
  const matchNotice = h("div", { class: "match-notice no-print", "aria-live": "polite" });
  if (session.user) {
    const status = h("p", { class: "muted", role: "status" }, "Buscando notas…");
    matches.append(status);
    loadInterpretations(notes).then((entries) => {
      const found = entries.filter((n) => matchesInterpretation(chart, n.criteria));
      status.textContent = found.length
        ? `${found.length} ${found.length === 1 ? "nota encontrada" : "notas encontradas"}.`
        : "Nenhuma nota corresponde a este mapa.";
      if (found.length) {
        const count = `${found.length} ${found.length === 1 ? "nota geral corresponde" : "notas gerais correspondem"} a este mapa`;
        matchNotice.replaceChildren(h("button", { type: "button", class: "no-print", onclick: () => {
          if (analysisPanel.hidden) analysisButton.click();
          analysisPanel.scrollIntoView({ block: "start" });
        } }, `${count} · Ver na análise`));
        analysisButton.textContent = `Análise (${found.length})`;
        matches.append(matchingNoteReader(found, analysis));
      }
    }).catch((e) => { status.textContent = `Não foi possível carregar as notas: ${e.message}`; });
  } else matches.append(h("p", {}, "Entre na sua conta para consultar suas notas gerais."));
  const analysisPanel = h("div", { class: "planetarium-panel" }, matches, analysis);
  let analysisButton;
  const panels = [
    ["Local", h("div", { class: "planetarium-panel" }, form)],
    ["Dignidades", h("div", { class: "planetarium-panel tables" }, make("dignity-table"))],
    ["Aspectos", h("div", { class: "planetarium-panel tables" }, make("aspect-table"))],
    ["Pontos", h("div", { class: "planetarium-panel tables points-panel" }, make("points-table"), make("stars-table"))],
    ["Análise", analysisPanel],
    ["Exportar", h("div", { class: "planetarium-panel" }, wheelExport(wheel, { title, subtitle, chart, time, birth, warnings: all.map((item) => item.textContent), getAnalysis: () => analysis.exportAnalysis() }))],
  ];
  const panelHost = h("div", { class: "panel-host" });
  const toolbar = h("nav", { class: "planetarium-toolbar no-print", "aria-label": "Ferramentas do mapa" });
  panels.forEach(([label, panel], index) => {
    panel.hidden = index !== 0;
    const close = h("button", { type: "button", class: "panel-close", "aria-label": `Fechar ${label}` }, "×");
    panel.prepend(close);
    const button = h("button", { type: "button", "aria-pressed": index === 0 ? "true" : "false" }, label);
    if (label === "Análise") analysisButton = button;
    const activate = () => {
      panel.hidden = !panel.hidden;
      button.setAttribute("aria-pressed", String(!panel.hidden));
      if (!panel.hidden) panel.scrollIntoView({ block: "nearest", inline: "nearest" });
    };
    button.addEventListener("click", activate);
    close.addEventListener("click", activate);
    toolbar.append(button);
    panelHost.append(panel);
  });
  for (const [label, layer] of [["Casas", "houses"], ["Linhas", "aspects"], ["Estrelas", "stars"], ["Pontos na roda", "points"]]) {
    const button = h("button", { type: "button", "aria-pressed": "true" }, label);
    button.addEventListener("click", () => {
      const hidden = wheel.toggleAttribute(`hide-${layer}`);
      button.setAttribute("aria-pressed", String(!hidden));
    });
    toolbar.append(button);
  }
  return [
    h("div", { class: "planetarium" },
      h("header", { class: "chart-head" }, h("h1", {}, title),
        h("p", {}, `${place} · `, h("time", { datetime: birth.date, title: formatDateFull(birth.date) }, when),
          " · ", h("strong", {}, time.result.label), ` · ${sect}`)),
      all.length ? h("ul", { class: "warnings", role: "note" }, all) : null,
      matchNotice,
      h("div", { class: "planetarium-stage" }, info,
        h("div", { class: "planetarium-wheel" }, wheel, renderDispositorCycle(chart))), toolbar,
      h("div", { class: "planetarium-details" }, panelHost),
      h("div", { class: "planetarium-status" }, `${place} · ${chart.house_system === "placidus" ? "Placidus" : "Casas Iguais"} · tropical · ${sect}`)),
  ];
}

function saveForm(birth, suggestedName = "") {
  const name = h("input", { id: "save-name", type: "text", required: true, maxlength: 200, value: suggestedName || birth.place?.name || "" });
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
    const title = last.name || last.birth.place?.name || "Mapa";
    document.title = `Algedi · ${title}`;
    outlet.append(...chartView({ title, birth: last.birth, result: last.result, reflections: last.reflections }));
    if (session.user && last.birth.place?.tz_id) outlet.append(saveForm(last.birth, last.name));
  }).catch((e) => signal.aborted || outlet.append(h("p", { class: "error", role: "alert" }, e.message)));
}

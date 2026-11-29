// Página inicial (/): dados de nascimento, resolução do fuso antes do
// cálculo e escolha explícita em lacuna ou ambiguidade.
import { h } from "../dom.js";
import { ApiError, compute, resolveTime } from "../api.js";
import { navigate } from "../router.js";
import "../components/city-search.js";
import { parseOffset } from "../time-format.js";

const OPTIONAL_PARTS = [
  ["eros", "Eros"], ["necessity", "Necessidade"], ["courage", "Coragem"],
  ["victory", "Vitória"], ["nemesis", "Nêmesis"],
];
const MODES = [
  ["auto", "Automático (tzdata)"], ["dst", "Forçar horário de verão"],
  ["standard", "Forçar hora padrão"], ["lmt", "Hora média local (LMT)"], ["manual", "Offset manual"],
];

export function renderHome(outlet) {
  document.title = "Algedi · calcular mapa";
  const date = h("input", { id: "date", type: "date", required: true, min: "1800-01-02", max: "2399-12-31" });
  const time = h("input", { id: "time", type: "time", step: 1, required: true });
  const city = h("city-search", {});
  const mode = h("select", { id: "mode" }, MODES.map(([v, t]) => h("option", { value: v }, t)));
  const offset = h("input", { id: "offset", type: "text", inputmode: "numeric", placeholder: "-03:00",
    pattern: "[+\\-]\\d{2}:\\d{2}", disabled: true });
  const node = h("select", { id: "node" }, h("option", { value: "true" }, "Verdadeiro"), h("option", { value: "mean" }, "Médio"));
  const parts = OPTIONAL_PARTS.map(([id, name]) =>
    h("label", { class: "check" }, h("input", { type: "checkbox", name: "parts", value: id }), ` ${name}`));
  const tzOut = h("div", { class: "tz-result", "aria-live": "polite" });
  const error = h("p", { class: "error", role: "alert" });
  let fold = null;
  let resolveSeq = 0; // só a resposta mais recente de /time/resolve vale

  const birth = () => {
    const c = city.value;
    const manual = mode.value === "manual" ? parseOffset(offset.value) : null;
    return {
      date: date.value,
      time: time.value.length === 5 ? `${time.value}:00` : time.value,
      place: c && { city_id: c.id, name: c.name, latitude: c.latitude, longitude: c.longitude, tz_id: c.tz_id },
      time_zone: { mode: mode.value, fold, manual_offset_sec: manual },
      options: {
        node_type: node.value,
        parts: parts.map((l) => l.firstChild).filter((i) => i.checked).map((i) => i.value),
        moieties: null,
      },
    };
  };

  function showResolution(t) {
    if (t.outcome === "resolved" || (t.result && fold !== null)) {
      tzOut.replaceChildren(h("p", {}, "Fuso: ", h("strong", {}, t.result.label), ` (${t.tz_id})`));
      return;
    }
    const what = t.outcome === "gap"
      ? "Essa hora não existiu: o relógio foi adiantado (início do horário de verão)."
      : "Essa hora aconteceu duas vezes: o relógio foi atrasado (fim do horário de verão).";
    tzOut.replaceChildren(h("fieldset", {}, h("legend", {}, what + " Qual vale?"),
      t.options.map((o, i) => h("label", { class: "check" },
        h("input", { type: "radio", name: "fold", value: i, required: true,
          onchange: () => { fold = i; } }), ` ${o.label}`))));
  }

  async function refresh() {
    const mine = ++resolveSeq;
    fold = null;
    tzOut.replaceChildren();
    const b = birth();
    if (!b.date || !b.time || !b.place) return;
    try {
      const t = await resolveTime({
        date: b.date, time: b.time, tz_id: b.place.tz_id, longitude: b.place.longitude, mode: b.time_zone.mode,
        ...(b.time_zone.manual_offset_sec !== null ? { manual_offset_sec: b.time_zone.manual_offset_sec } : {}),
      });
      if (mine === resolveSeq) showResolution(t);
    } catch (e) {
      if (mine === resolveSeq) tzOut.replaceChildren(h("p", { class: "error" }, e.message));
    }
  }

  mode.addEventListener("change", () => { offset.disabled = mode.value !== "manual"; refresh(); });
  for (const el of [date, time, offset]) el.addEventListener("change", refresh);
  city.addEventListener("city-select", refresh);

  const form = h("form", { class: "birth-form", novalidate: true }, h("h1", {}, "Calcular mapa"),
    h("div", { class: "row" }, h("div", {}, h("label", { for: "date" }, "Data"), date),
      h("div", {}, h("label", { for: "time" }, "Hora do relógio (como na certidão)"), time)),
    city, tzOut,
    h("details", {}, h("summary", {}, "Opções"),
      h("div", { class: "row" }, h("div", {}, h("label", { for: "mode" }, "Fuso"), mode),
        h("div", {}, h("label", { for: "offset" }, "Offset manual (±HH:MM)"), offset),
        h("div", {}, h("label", { for: "node" }, "Nodo"), node)),
      h("fieldset", {}, h("legend", {}, "Partes opcionais (além de Fortuna e Espírito)"), parts)),
    error, h("button", { type: "submit", class: "primary" }, "Calcular"));

  form.addEventListener("submit", async (e) => {
    e.preventDefault();
    ++resolveSeq; // resposta atrasada não apaga as opções do 409
    error.textContent = "";
    const b = birth();
    if (!b.date || !b.time) return void (error.textContent = "Informe a data e a hora.");
    if (!b.place) return void (error.textContent = "Escolha a cidade na lista.");
    if (b.time_zone.mode === "manual" && b.time_zone.manual_offset_sec === null) {
      return void (error.textContent = "Offset manual inválido (use ±HH:MM).");
    }
    try {
      const result = await compute(b);
      sessionStorage.setItem("algedi_last", JSON.stringify({ birth: b, result }));
      navigate("/mapa");
    } catch (err) {
      if (err instanceof ApiError && (err.code === "time_gap" || err.code === "time_ambiguous")) {
        showResolution(err.details.time);
        error.textContent = "Escolha uma das opções de fuso acima.";
      } else {
        error.textContent = err.message;
      }
    }
  });
  outlet.append(form);
}


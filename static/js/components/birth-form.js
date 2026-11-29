// Formulário de nascimento (início, novo mapa e edição): resolução do fuso
// antes do cálculo e escolha explícita em lacuna ou ambiguidade.
import { h } from "../dom.js";
import { ApiError, resolveTime } from "../api.js";
import "./city-search.js";
import { parseOffset, formatOffset } from "../time-format.js";

export const OPTIONAL_PARTS = [
  ["eros", "Eros"], ["necessity", "Necessidade"], ["courage", "Coragem"],
  ["victory", "Vitória"], ["nemesis", "Nêmesis"],
];
const MODES = [
  ["auto", "Automático (tzdata)"], ["dst", "Forçar horário de verão"],
  ["standard", "Forçar hora padrão"], ["lmt", "Hora média local (LMT)"], ["manual", "Offset manual"],
];

let seq = 0;

// opts: { title, submitLabel, withName, name, initial (BirthInput), defaults
// (Settings), onSubmit(birth, name) → Promise }. Erros de onSubmit aparecem
// no formulário; time_gap/time_ambiguous mostram as opções de fuso.
export function birthForm({ title, submitLabel, withName = false, name = "", initial = null, defaults = {}, onSubmit }) {
  const p = `bf${++seq}`;
  const id = (s) => `${p}-${s}`;
  const opts = initial?.options ?? { node_type: defaults.node_type, parts: defaults.default_parts, moieties: defaults.moieties };
  const nameIn = withName ? h("input", { id: id("name"), type: "text", required: true, maxlength: 200, value: name }) : null;
  const date = h("input", { id: id("date"), type: "date", required: true, min: "1800-01-02", max: "2399-12-31",
    value: initial?.date ?? "" });
  const time = h("input", { id: id("time"), type: "time", step: 1, required: true, value: initial?.time ?? "" });
  const city = h("city-search", {});
  if (initial?.place) {
    const pl = initial.place;
    city.value = { id: pl.city_id, name: pl.name, latitude: pl.latitude, longitude: pl.longitude, tz_id: pl.tz_id };
  }
  const tz0 = initial?.time_zone ?? {};
  const mode = h("select", { id: id("mode") },
    MODES.map(([v, t]) => h("option", { value: v, selected: v === (tz0.mode ?? "auto") }, t)));
  const offset = h("input", { id: id("offset"), type: "text", inputmode: "numeric", placeholder: "-03:00",
    pattern: "[+\\-]\\d{2}:\\d{2}", disabled: mode.value !== "manual",
    value: tz0.manual_offset_sec != null ? formatOffset(tz0.manual_offset_sec) : "" });
  const node = h("select", { id: id("node") },
    h("option", { value: "true" }, "Verdadeiro"), h("option", { value: "mean", selected: opts.node_type === "mean" }, "Médio"));
  const chosen = new Set(opts.parts ?? []);
  const parts = OPTIONAL_PARTS.map(([pid, label]) =>
    h("label", { class: "check" }, h("input", { type: "checkbox", value: pid, checked: chosen.has(pid) }), ` ${label}`));
  const tzOut = h("div", { class: "tz-result", "aria-live": "polite" });
  const error = h("p", { class: "error", role: "alert" });
  let fold = tz0.fold ?? null;
  let resolveSeq = 0; // só a resposta mais recente de /time/resolve vale

  const birth = () => {
    const c = city.value;
    return {
      date: date.value,
      time: time.value.length === 5 ? `${time.value}:00` : time.value,
      place: c && { city_id: c.id, name: c.name, latitude: c.latitude, longitude: c.longitude, tz_id: c.tz_id },
      time_zone: { mode: mode.value, fold, manual_offset_sec: mode.value === "manual" ? parseOffset(offset.value) : null },
      options: {
        node_type: node.value,
        parts: parts.map((l) => l.firstChild).filter((i) => i.checked).map((i) => i.value),
        moieties: opts.moieties ?? null,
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
        h("input", { type: "radio", name: id("fold"), value: i, required: true, checked: fold === i,
          onchange: () => { fold = i; } }), ` ${o.label}`))));
  }

  async function refresh(keepFold = false) {
    const mine = ++resolveSeq;
    if (!keepFold) fold = null;
    tzOut.replaceChildren();
    const b = birth();
    if (!b.date || !b.time || !b.place) return;
    try {
      const t = await resolveTime({
        date: b.date, time: b.time, tz_id: b.place.tz_id, longitude: b.place.longitude, mode: b.time_zone.mode,
        ...(b.time_zone.manual_offset_sec !== null ? { manual_offset_sec: b.time_zone.manual_offset_sec } : {}),
        ...(fold !== null ? { fold } : {}),
      });
      if (mine === resolveSeq) showResolution(t);
    } catch (e) {
      if (mine === resolveSeq) tzOut.replaceChildren(h("p", { class: "error" }, e.message));
    }
  }

  mode.addEventListener("change", () => { offset.disabled = mode.value !== "manual"; refresh(); });
  for (const el of [date, time, offset]) el.addEventListener("change", () => refresh());
  city.addEventListener("city-select", () => refresh());

  const form = h("form", { class: "birth-form", novalidate: true }, h("h1", {}, title),
    nameIn && h("div", {}, h("label", { for: id("name") }, "Nome do mapa"), nameIn),
    h("div", { class: "row" }, h("div", {}, h("label", { for: id("date") }, "Data"), date),
      h("div", {}, h("label", { for: id("time") }, "Hora do relógio (como na certidão)"), time)),
    city, tzOut,
    h("details", {}, h("summary", {}, "Opções"),
      h("div", { class: "row" }, h("div", {}, h("label", { for: id("mode") }, "Fuso"), mode),
        h("div", {}, h("label", { for: id("offset") }, "Offset manual (±HH:MM)"), offset),
        h("div", {}, h("label", { for: id("node") }, "Nodo"), node)),
      h("fieldset", {}, h("legend", {}, "Partes opcionais (além de Fortuna e Espírito)"), parts)),
    error, h("button", { type: "submit", class: "primary" }, submitLabel));

  form.addEventListener("submit", async (e) => {
    e.preventDefault();
    ++resolveSeq; // resposta atrasada não apaga as opções do 409
    error.textContent = "";
    const b = birth();
    if (nameIn && !nameIn.value.trim()) return void (error.textContent = "Dê um nome ao mapa.");
    if (!b.date || !b.time) return void (error.textContent = "Informe a data e a hora.");
    if (!b.place) return void (error.textContent = "Escolha a cidade na lista.");
    if (b.time_zone.mode === "manual" && b.time_zone.manual_offset_sec === null) {
      return void (error.textContent = "Offset manual inválido (use ±HH:MM).");
    }
    const button = form.querySelector("button[type=submit]");
    button.disabled = true;
    try {
      await onSubmit(b, nameIn?.value.trim());
    } catch (err) {
      if (err instanceof ApiError && (err.code === "time_gap" || err.code === "time_ambiguous")) {
        showResolution(err.details.time);
        error.textContent = "Escolha uma das opções de fuso acima.";
      } else {
        error.textContent = err.message;
      }
    } finally {
      button.disabled = false;
    }
  });
  if (initial) refresh(true);
  return form;
}

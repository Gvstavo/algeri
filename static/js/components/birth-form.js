// Formulário de nascimento (início, novo mapa e edição): resolução do fuso
// antes do cálculo e escolha explícita em lacuna ou ambiguidade.
import { h } from "../dom.js";
import { ApiError, resolveTime } from "../api.js";
import "./city-search.js";
import { parseOffset, formatOffset, formatDateFull, parseDateBR, parseTime24, maskDigits } from "../time-format.js";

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
// (Settings), reflectionOptions e onSubmit(birth, name, reflections) → Promise. Erros de onSubmit aparecem
// no formulário; time_gap/time_ambiguous mostram as opções de fuso.
export function birthForm({ title, submitLabel, withName = false, nameRequired = true, name = "", initial = null, defaults = {}, reflectionOptions = null, onSubmit }) {
  const p = `bf${++seq}`;
  const id = (s) => `${p}-${s}`;
  const opts = initial?.options ?? { node_type: defaults.node_type, parts: defaults.default_parts, moieties: defaults.moieties };
  const nameIn = withName ? h("input", { id: id("name"), type: "text", required: nameRequired, maxlength: 200, value: name }) : null;
  // Campos de texto com máscara: o seletor nativo segue o idioma do navegador.
  const date = h("input", { id: id("date"), type: "text", inputmode: "numeric", autocomplete: "off", required: true,
    placeholder: "DD/MM/AAAA", maxlength: 10, value: initial?.date ? formatDateFull(initial.date) : "" });
  const time = h("input", { id: id("time"), type: "text", inputmode: "numeric", autocomplete: "off", required: true,
    placeholder: "HH:MM", maxlength: 5, value: initial?.time?.slice(0, 5) ?? "" });
  // Reformata a cada inserção e devolve o cursor para depois do mesmo número de algarismos.
  const mask = (el, sep, cuts, max) => el.addEventListener("input", (e) => {
    if (e.inputType?.startsWith("delete")) return;
    const before = el.value.slice(0, el.selectionStart ?? el.value.length).replace(/\D/g, "").length;
    el.value = maskDigits(el.value, sep, cuts, max);
    let pos = 0;
    for (let n = 0; pos < el.value.length && n < before; pos++) if (/\d/.test(el.value[pos])) n++;
    if (el.value[pos] === sep) pos++;
    el.setSelectionRange(pos, pos);
  });
  mask(date, "/", [2, 4], 8);
  mask(time, ":", [2], 4);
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
  const showAntiscia = h("input", { type: "checkbox", checked: reflectionOptions?.antiscia ?? defaults.show_antiscia });
  const showContra = h("input", { type: "checkbox", checked: reflectionOptions?.contra ?? defaults.show_contra_antiscia });
  const tzOut = h("div", { class: "tz-result", "aria-live": "polite" });
  const error = h("p", { class: "error", role: "alert" });
  let fold = tz0.fold ?? null;
  let resolveSeq = 0; // só a resposta mais recente de /time/resolve vale

  const birth = () => {
    const c = city.value;
    return {
      date: parseDateBR(date.value) ?? "",
      // Hora intocada de um mapa salvo mantém os segundos que o campo HH:MM não mostra.
      time: initial?.time?.startsWith(time.value) && time.value.length === 5 ? initial.time : parseTime24(time.value) ?? "",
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
      h("div", {}, h("label", { for: id("time") }, "Hora do relógio"), time)),
    city, tzOut,
    h("details", {}, h("summary", {}, "Opções"),
      h("div", { class: "row" }, h("div", {}, h("label", { for: id("mode") }, "Fuso"), mode),
        h("div", {}, h("label", { for: id("offset") }, "Offset manual (±HH:MM)"), offset),
        h("div", {}, h("label", { for: id("node") }, "Nodo"), node)),
      h("fieldset", {}, h("legend", {}, "Partes opcionais"), parts),
      reflectionOptions && h("fieldset", {}, h("legend", {}, "Reflexões na roda"),
        h("label", { class: "check" }, showAntiscia, " Antíscias"),
        h("label", { class: "check" }, showContra, " Contra-antíscias"))),
    error, h("button", { type: "submit", class: "primary" }, submitLabel));

  form.addEventListener("submit", async (e) => {
    e.preventDefault();
    ++resolveSeq; // resposta atrasada não apaga as opções do 409
    error.textContent = "";
    const b = birth();
    if (nameIn && nameRequired && !nameIn.value.trim()) return void (error.textContent = "Dê um nome ao mapa.");
    if (!b.date) return void (error.textContent = date.value ? "Data inválida (use DD/MM/AAAA, de 1800 a 2399)." : "Informe a data.");
    if (!b.time) return void (error.textContent = time.value ? "Hora inválida (use HH:MM, 24 h)." : "Informe a hora.");
    if (!b.place) return void (error.textContent = "Escolha a cidade na lista.");
    if (b.time_zone.mode === "manual" && b.time_zone.manual_offset_sec === null) {
      return void (error.textContent = "Offset manual inválido (use ±HH:MM).");
    }
    const button = form.querySelector("button[type=submit]");
    button.disabled = true;
    try {
      await onSubmit(b, nameIn?.value.trim(), { antiscia: showAntiscia.checked, contra: showContra.checked });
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

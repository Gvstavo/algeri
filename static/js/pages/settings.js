// Preferências do usuário (/configuracoes).
import { h, withBusy } from "../dom.js";
import { account } from "../api.js";
import { navigate } from "../router.js";
import { applyTheme, applyVisualColors, requireLogin, session } from "../session.js";
import { OPTIONAL_PARTS } from "../components/birth-form.js";
import { formWith } from "../components/account-form.js";
import { SIGNS, PLANET_COLORS } from "../glyphs.js";

const PLANETS = [["sun", "Sol", 7.5], ["moon", "Lua", 6], ["mercury", "Mercúrio", 3.5], ["venus", "Vênus", 3.5],
  ["mars", "Marte", 3.75], ["jupiter", "Júpiter", 4.5], ["saturn", "Saturno", 4.5]];

function settingsForm() {
  if (!session.settings) {
    const retry = h("button", { type: "button" }, "Tentar de novo");
    retry.addEventListener("click", () => withBusy(retry, async () => {
      try {
        session.settings = await account.settings();
        navigate("/configuracoes", { replace: true });
      } catch { /* continua o aviso */ }
    }));
    return h("div", {}, h("p", { class: "error", role: "alert" }, "Não foi possível carregar as preferências."), retry);
  }
  const s = session.settings;
  const showAntiscia = h("input", { type: "checkbox", checked: s.show_antiscia });
  const showContra = h("input", { type: "checkbox", checked: s.show_contra_antiscia });
  const theme = h("select", { id: "set-theme" }, h("option", { value: "night" }, "Céu noturno"),
    h("option", { value: "parchment", selected: s.theme === "parchment" }, "Pergaminho"));
  const chartTheme = h("select", { id: "set-chart-theme" },
    h("option", { value: "system", selected: s.chart_theme === "system" }, "Acompanha o tema do sistema"),
    h("option", { value: "sect", selected: s.chart_theme !== "system" }, "Muda de acordo com a seita"));
  const node = h("select", { id: "set-node" }, h("option", { value: "true" }, "Verdadeiro"),
    h("option", { value: "mean", selected: s.node_type === "mean" }, "Médio"));
  const parts = OPTIONAL_PARTS.map(([id, label]) => h("label", { class: "check" },
    h("input", { type: "checkbox", value: id, checked: s.default_parts.includes(id) }), ` ${label}`));
  const custom = h("input", { type: "checkbox", id: "set-custom", checked: !!s.moieties });
  const colors = s.visual_colors;
  const style = getComputedStyle(document.body);
  const defaultElements = Object.fromEntries(["fire", "earth", "air", "water"].map((id) => [id, style.getPropertyValue(`--color-${id}`).trim()]));
  const defaults = { planets: Object.fromEntries(PLANETS.map(([id]) => [id, PLANET_COLORS[id] === "black" ? "#000000" :
    defaultElements[{ red: "fire", green: "earth", blue: "water" }[PLANET_COLORS[id]]]])),
    elements: defaultElements, signs: Object.fromEntries(SIGNS.map((sign) => [sign.id, defaultElements[sign.element]])) };
  let colorsChanged = false;
  let resetColors = false;
  let visualSave = Promise.resolve();
  const visualStatus = h("p", { role: "status", "aria-live": "polite" });
  const mode = h("select", { id: "set-color-mode" },
    h("option", { value: "elements", selected: colors?.mode !== "signs" }, "Por triplicidade"),
    h("option", { value: "signs", selected: colors?.mode === "signs" }, "Por signo"));
  const palette = (group, entries) => Object.fromEntries(entries.map(([id, label]) => {
    const input = h("input", { type: "color", id: `color-${id}`, value: colors?.[group]?.[id] ?? defaults[group][id] });
    input.addEventListener("input", () => { colorsChanged = true; resetColors = false; });
    input.addEventListener("change", () => { colorsChanged = true; resetColors = false; saveVisual(); });
    return [id, { input, row: h("div", {}, h("label", { for: `color-${id}` }, `${label} · original ${defaults[group][id]}`), input) }];
  }));
  const palettes = {
    planets: palette("planets", PLANETS),
    elements: palette("elements", [["fire", "Fogo"], ["earth", "Terra"], ["air", "Ar"], ["water", "Água"]]),
    signs: palette("signs", SIGNS.map(({ id, name }) => [id, name])),
  };
  const group = (title, p) => h("fieldset", {}, h("legend", {}, title),
    h("div", { class: "row" }, Object.values(p).map(({ row }) => row)));
  const elementGroup = group("Triplicidades", palettes.elements);
  const signGroup = group("Signos", palettes.signs);
  const syncColorMode = () => { elementGroup.hidden = mode.value !== "elements"; signGroup.hidden = mode.value !== "signs"; };
  mode.addEventListener("change", () => { colorsChanged = true; resetColors = false; syncColorMode(); saveVisual(); });
  syncColorMode();
  const reset = h("button", { type: "button" }, "Restaurar cores originais");
  reset.addEventListener("click", () => {
    for (const [key, entries] of Object.entries(palettes)) for (const [id, entry] of Object.entries(entries)) entry.input.value = defaults[key][id];
    mode.value = "elements";
    syncColorMode();
    colorsChanged = true;
    resetColors = true;
    saveVisual();
  });
  function selectedColors() {
    return resetColors ? null : {
      mode: mode.value,
      ...Object.fromEntries(Object.entries(palettes).map(([key, entries]) =>
        [key, Object.fromEntries(Object.entries(entries).map(([id, { input }]) => [id, input.value]))])),
    };
  }
  function saveVisual() {
    const visual = selectedColors();
    visualStatus.className = "";
    visualStatus.textContent = "Salvando cores…";
    visualSave = visualSave.catch(() => {}).then(async () => {
      const saved = await account.saveSettings({ ...session.settings, visual_colors: visual });
      if (!Object.hasOwn(saved, "visual_colors") || (visual === null && saved.visual_colors !== null) || (visual !== null &&
          (saved.visual_colors?.mode !== visual.mode || ["planets", "elements", "signs"].some((key) =>
            Object.entries(visual[key]).some(([id, color]) => saved.visual_colors?.[key]?.[id] !== color))))) {
        throw new Error("O servidor não confirmou as cores. Atualize e reinicie o servidor.");
      }
      session.settings = saved;
      applyVisualColors(session.settings.visual_colors);
      visualStatus.textContent = "Cores salvas.";
    }).catch((err) => {
      visualStatus.className = "error";
      visualStatus.textContent = `Não foi possível salvar as cores: ${err.message}`;
      throw err;
    });
    // O erro também fica visível para quem não enviar o formulário.
    visualSave.catch(() => {});
  }
  const moi = PLANETS.map(([id, label, def]) => h("div", {}, h("label", { for: `moi-${id}` }, label),
    h("input", { id: `moi-${id}`, type: "number", min: 0.25, max: 15, step: 0.25, value: s.moieties?.[id] ?? def,
      disabled: !s.moieties })));
  custom.addEventListener("change", () => moi.forEach((d) => { d.lastChild.disabled = !custom.checked; }));
  const groups = [
    ["geral", "Geral", h("div", {}, h("label", { for: "set-theme" }, "Tema"), theme)],
    ["mapa", "Mapa", h("div", {}, h("label", { for: "set-chart-theme" }, "Tema do mapa"), chartTheme,
      h("label", { for: "set-node" }, "Nodo padrão"), node,
      h("fieldset", {}, h("legend", {}, "Partes opcionais marcadas por padrão"), parts))],
    ["reflexoes", "Antíscia", h("fieldset", {}, h("legend", {}, "Exibir na roda"),
      h("label", { class: "check" }, showAntiscia, " Antíscia"),
      h("label", { class: "check" }, showContra, " Contra-antíscia"))],
    ["visual", "Visual", h("div", {}, group("Planetas", palettes.planets),
      h("label", { for: "set-color-mode" }, "Cores do zodíaco"), mode, elementGroup, signGroup, reset, visualStatus)],
    ["orbes", "Orbes", h("fieldset", {}, h("legend", {}, "Orbes (moieties)"),
      h("label", { class: "check" }, custom, " Usar valores próprios (senão, os de Lilly)"),
      h("div", { class: "row" }, moi))],
  ];
  const tabs = groups.map(([id, label], i) => h("button", {
    type: "button", role: "tab", id: `settings-tab-${id}`, "aria-controls": `settings-panel-${id}`,
    "aria-selected": i === 0 ? "true" : "false", tabindex: i === 0 ? "0" : "-1",
  }, label));
  const panels = groups.map(([id, , content], i) => h("div", {
    role: "tabpanel", id: `settings-panel-${id}`, "aria-labelledby": `settings-tab-${id}`,
    hidden: i !== 0, tabindex: "0", class: "settings-panel",
  }, content));
  const activate = (index, focus = false) => {
    tabs.forEach((tab, i) => {
      tab.setAttribute("aria-selected", String(i === index));
      tab.tabIndex = i === index ? 0 : -1;
      panels[i].hidden = i !== index;
    });
    if (focus) tabs[index].focus();
  };
  tabs.forEach((tab, i) => {
    tab.addEventListener("click", () => activate(i));
    tab.addEventListener("keydown", (event) => {
      let next;
      if (event.key === "ArrowRight") next = (i + 1) % tabs.length;
      else if (event.key === "ArrowLeft") next = (i + tabs.length - 1) % tabs.length;
      else if (event.key === "Home") next = 0;
      else if (event.key === "End") next = tabs.length - 1;
      else return;
      event.preventDefault();
      activate(next, true);
    });
  });
  return formWith([
    h("div", { class: "settings-tabs", role: "tablist", "aria-label": "Categorias de configurações" }, tabs),
    ...panels,
  ], "Salvar preferências", async () => {
    await visualSave;
    const body = {
      theme: theme.value, chart_theme: chartTheme.value, node_type: node.value,
      show_antiscia: showAntiscia.checked, show_contra_antiscia: showContra.checked,
      default_parts: parts.map((l) => l.firstChild).filter((i) => i.checked).map((i) => i.value),
      moieties: custom.checked
        ? Object.fromEntries(PLANETS.map(([id], i) => [id, Number(moi[i].lastChild.value)])) : null,
    };
    if (colorsChanged) body.visual_colors = selectedColors();
    session.settings = await account.saveSettings(body);
    applyTheme(session.settings.theme);
    applyVisualColors(session.settings.visual_colors);
  }, "Preferências salvas.");
}

export function renderSettings(outlet) {
  if (!requireLogin(outlet, "Configurações")) return;
  document.title = "Algedi · configurações";
  outlet.append(h("h1", {}, "Configurações"),
    h("section", { class: "account-section" }, h("h2", {}, "Preferências"), settingsForm()));
}

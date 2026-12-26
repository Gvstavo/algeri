// Preferências do usuário (/configuracoes).
import { h, withBusy } from "../dom.js";
import { account } from "../api.js";
import { navigate } from "../router.js";
import { applyTheme, requireLogin, session } from "../session.js";
import { OPTIONAL_PARTS } from "../components/birth-form.js";
import { formWith } from "../components/account-form.js";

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
    const body = {
      theme: theme.value, chart_theme: chartTheme.value, node_type: node.value,
      show_antiscia: showAntiscia.checked, show_contra_antiscia: showContra.checked,
      default_parts: parts.map((l) => l.firstChild).filter((i) => i.checked).map((i) => i.value),
      moieties: custom.checked
        ? Object.fromEntries(PLANETS.map(([id], i) => [id, Number(moi[i].lastChild.value)])) : null,
    };
    session.settings = await account.saveSettings(body);
    applyTheme(session.settings.theme);
  }, "Preferências salvas.");
}

export function renderSettings(outlet) {
  if (!requireLogin(outlet, "Configurações")) return;
  document.title = "Algedi · configurações";
  outlet.append(h("h1", {}, "Configurações"),
    h("section", { class: "account-section" }, h("h2", {}, "Preferências"), settingsForm()));
}

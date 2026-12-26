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
  const theme = h("select", { id: "set-theme" }, h("option", { value: "night" }, "Céu noturno"),
    h("option", { value: "parchment", selected: s.theme === "parchment" }, "Pergaminho"));
  const node = h("select", { id: "set-node" }, h("option", { value: "true" }, "Verdadeiro"),
    h("option", { value: "mean", selected: s.node_type === "mean" }, "Médio"));
  const parts = OPTIONAL_PARTS.map(([id, label]) => h("label", { class: "check" },
    h("input", { type: "checkbox", value: id, checked: s.default_parts.includes(id) }), ` ${label}`));
  const custom = h("input", { type: "checkbox", id: "set-custom", checked: !!s.moieties });
  const moi = PLANETS.map(([id, label, def]) => h("div", {}, h("label", { for: `moi-${id}` }, label),
    h("input", { id: `moi-${id}`, type: "number", min: 0.25, max: 15, step: 0.25, value: s.moieties?.[id] ?? def,
      disabled: !s.moieties })));
  custom.addEventListener("change", () => moi.forEach((d) => { d.lastChild.disabled = !custom.checked; }));
  return formWith([
    h("div", { class: "row" }, h("div", {}, h("label", { for: "set-theme" }, "Tema"), theme),
      h("div", {}, h("label", { for: "set-node" }, "Nodo padrão"), node)),
    h("fieldset", {}, h("legend", {}, "Partes opcionais marcadas por padrão"), parts),
    h("fieldset", {}, h("legend", {}, "Orbes (moieties)"),
      h("label", { class: "check" }, custom, " Usar valores próprios (senão, os de Lilly)"),
      h("div", { class: "row" }, moi)),
  ], "Salvar preferências", async () => {
    const body = {
      theme: theme.value, node_type: node.value,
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

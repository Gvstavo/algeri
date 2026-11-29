// Conta (/conta): preferências, senha, exportação (LGPD) e exclusão.
import { h, withBusy } from "../dom.js";
import { account, auth } from "../api.js";
import { navigate } from "../router.js";
import { applyTheme, requireLogin, session, signedIn, signedOut } from "../session.js";
import { OPTIONAL_PARTS } from "../components/birth-form.js";

const PLANETS = [["sun", "Sol", 7.5], ["moon", "Lua", 6], ["mercury", "Mercúrio", 3.5], ["venus", "Vênus", 3.5],
  ["mars", "Marte", 3.75], ["jupiter", "Júpiter", 4.5], ["saturn", "Saturno", 4.5]];

function section(title, ...children) {
  return h("section", { class: "account-section" }, h("h2", {}, title), ...children);
}

// action(form) devolve false para cancelar sem mensagem.
function formWith(children, submitLabel, action, okText, { buttonClass = "primary" } = {}) {
  const msg = h("p", { role: "status", "aria-live": "polite" });
  const button = h("button", { type: "submit", class: buttonClass }, submitLabel);
  const form = h("form", { novalidate: true }, ...children, msg, button);
  form.addEventListener("submit", (e) => {
    e.preventDefault();
    msg.className = "";
    msg.textContent = "";
    withBusy(button, async () => {
      try {
        if ((await action(form)) !== false) msg.textContent = okText;
      } catch (err) {
        msg.className = "error";
        msg.textContent = err.message;
      }
    });
  });
  return form;
}

function settingsForm() {
  if (!session.settings) {
    const retry = h("button", { type: "button" }, "Tentar de novo");
    retry.addEventListener("click", () => withBusy(retry, async () => {
      try {
        session.settings = await account.settings();
        navigate("/conta", { replace: true });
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

function passwordForm() {
  const cur = h("input", { id: "pw-cur", type: "password", autocomplete: "current-password", required: true });
  const next = h("input", { id: "pw-new", type: "password", autocomplete: "new-password", minlength: 10, maxlength: 256, required: true });
  return formWith([
    h("label", { for: "pw-cur" }, "Senha atual"), cur,
    h("label", { for: "pw-new" }, "Nova senha (10 a 256 caracteres)"), next,
    h("p", { class: "muted small" }, "As outras sessões abertas serão encerradas."),
  ], "Trocar senha", async (form) => {
    await account.password(cur.value, next.value);
    await signedIn(await auth.me()); // sessão e CSRF novos
    form.reset();
  }, "Senha trocada.");
}

function exportBlock() {
  const msg = h("p", { role: "status", "aria-live": "polite" });
  const button = h("button", { type: "button" }, "Baixar meus dados (JSON)");
  button.addEventListener("click", async () => {
    msg.textContent = "";
    try {
      const url = URL.createObjectURL(await account.exportData());
      const a = h("a", { href: "#", download: "algedi-dados.json" });
      a.href = url; // blob: só via propriedade (h() aceita caminho local ou https)
      a.click();
      setTimeout(() => URL.revokeObjectURL(url), 1000);
    } catch (err) {
      msg.className = "error";
      msg.textContent = err.message;
    }
  });
  return [h("p", {}, "Conta, preferências, mapas (com os dados de nascimento) e notas, num arquivo JSON."), button, msg];
}

function deleteForm() {
  const pw = h("input", { id: "del-pw", type: "password", autocomplete: "current-password", required: true });
  return formWith([
    h("p", {}, "Apaga a conta, os mapas e as notas. Não dá para desfazer."),
    h("label", { for: "del-pw" }, "Confirme com a senha"), pw,
  ], "Excluir minha conta", async () => {
    if (!confirm("Excluir a conta e todos os dados? Não dá para desfazer.")) return false;
    await account.remove(pw.value);
    signedOut();
    navigate("/", { replace: true });
    return false;
  }, "", { buttonClass: "danger" });
}

export function renderAccount(outlet) {
  if (!requireLogin(outlet, "Conta")) return;
  document.title = "Algedi · conta";
  const u = session.user;
  const del = deleteForm();
  outlet.append(h("h1", {}, "Conta"),
    h("p", { class: "muted" }, `${u.display_name} · ${u.email}`),
    section("Preferências", settingsForm()),
    section("Senha", passwordForm()),
    section("Meus dados", ...exportBlock()),
    section("Excluir conta", del));
}

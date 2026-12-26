// Conta (/conta): senha, exportação (LGPD) e exclusão.
import { h } from "../dom.js";
import { account, auth } from "../api.js";
import { navigate } from "../router.js";
import { requireLogin, session, signedIn, signedOut } from "../session.js";
import { formWith } from "../components/account-form.js";

function section(title, ...children) {
  return h("section", { class: "account-section" }, h("h2", {}, title), ...children);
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
    section("Senha", passwordForm()),
    section("Meus dados", ...exportBlock()),
    section("Excluir conta", del));
}

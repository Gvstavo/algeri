// Entrar (/entrar) e criar conta (/cadastro).
import { h } from "../dom.js";
import { ApiError, auth } from "../api.js";
import { navigate } from "../router.js";
import { signedIn } from "../session.js";

// Só caminhos internos (evita redirecionamento aberto).
function nextPath() {
  const n = new URLSearchParams(location.search).get("next");
  return n && /^\/(?!\/)[\w\-/]*$/.test(n) ? n : "/mapas";
}

function field(id, label, attrs) {
  return h("div", {}, h("label", { for: id }, label), h("input", { id, required: true, ...attrs }));
}

function authForm({ title, fields, submitLabel, footer, onSubmit }) {
  const error = h("p", { class: "error", role: "alert" });
  const form = h("form", { class: "auth-form", novalidate: true }, h("h1", {}, title), ...fields, error,
    h("button", { type: "submit", class: "primary" }, submitLabel), footer);
  form.addEventListener("submit", async (e) => {
    e.preventDefault();
    error.textContent = "";
    const button = form.querySelector("button[type=submit]");
    button.disabled = true;
    try {
      await signedIn(await onSubmit(new FormData(form)));
      navigate(nextPath(), { replace: true });
    } catch (err) {
      error.textContent = err instanceof ApiError && err.details.retry_after_sec
        ? `${err.message} (aguarde ${err.details.retry_after_sec} s)` : err.message;
    } finally {
      button.disabled = false;
    }
  });
  return form;
}

export function renderLogin(outlet) {
  document.title = "Algedi · entrar";
  outlet.append(authForm({
    title: "Entrar",
    submitLabel: "Entrar",
    fields: [
      field("login-email", "E-mail", { name: "email", type: "email", autocomplete: "email", maxlength: 254 }),
      field("login-password", "Senha", { name: "password", type: "password", autocomplete: "current-password" }),
    ],
    footer: h("p", {}, "Não tem conta? ", h("a", { href: "/cadastro" }, "Criar conta")),
    onSubmit: (f) => auth.login(f.get("email"), f.get("password")),
  }));
}

export function renderRegister(outlet) {
  document.title = "Algedi · criar conta";
  outlet.append(authForm({
    title: "Criar conta",
    submitLabel: "Criar conta",
    fields: [
      field("reg-name", "Nome", { name: "display_name", type: "text", autocomplete: "name", maxlength: 100 }),
      field("reg-email", "E-mail", { name: "email", type: "email", autocomplete: "email", maxlength: 254 }),
      field("reg-password", "Senha (10 a 256 caracteres)", {
        name: "password", type: "password", autocomplete: "new-password", minlength: 10, maxlength: 256 }),
    ],
    footer: h("p", {}, "Já tem conta? ", h("a", { href: "/entrar" }, "Entrar")),
    onSubmit: (f) => auth.register(f.get("email"), f.get("password"), f.get("display_name")),
  }));
}

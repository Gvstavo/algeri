import { h, withBusy } from "../dom.js";

// action(form) devolve false para cancelar sem mensagem.
export function formWith(children, submitLabel, action, okText, { buttonClass = "primary" } = {}) {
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


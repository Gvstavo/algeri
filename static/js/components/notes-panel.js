// Lista de notas com criação, edição e exclusão. O markdown é renderizado
// com marked e saneado pelo DOMPurify (nunca HTML do usuário sem saneamento).
import { h, withBusy } from "../dom.js";
import { notes as notesApi } from "../api.js";
import { marked } from "../../vendor/marked/marked.esm.js";
import DOMPurify from "../../vendor/dompurify/purify.es.mjs";

// Imagens só locais ou https (sem http: nem data: arbitrário).
DOMPurify.addHook("uponSanitizeAttribute", (node, data) => {
  if (data.attrName === "src" && !/^(\/(?!\/)|https:\/\/)/i.test(data.attrValue)) data.keepAttr = false;
});

export function renderMarkdown(md) {
  const html = marked.parse(md ?? "", { async: false, gfm: true });
  const frag = DOMPurify.sanitize(html, { RETURN_DOM_FRAGMENT: true, FORBID_TAGS: ["style", "form", "input"] });
  for (const a of frag.querySelectorAll("a")) a.setAttribute("rel", "noopener noreferrer nofollow");
  return frag;
}

const fmtDate = (iso) => new Date(iso).toLocaleString("pt-BR", { dateStyle: "short", timeStyle: "short" });
let seq = 0;

function editor({ title = "", body = "", submitLabel, onSave, onCancel }) {
  const p = `ne${++seq}`;
  const t = h("input", { id: `${p}-t`, type: "text", maxlength: 200, value: title, required: true });
  const b = h("textarea", { id: `${p}-b`, rows: 8, maxlength: 32768 });
  b.value = body;
  const error = h("p", { class: "error", role: "alert" });
  const save = h("button", { type: "submit", class: "primary" }, submitLabel);
  const form = h("form", { class: "note-editor no-print" },
    h("label", { for: t.id }, "Título"), t,
    h("label", { for: b.id }, "Texto (markdown)"), b, error,
    h("div", { class: "actions" }, save,
      onCancel && h("button", { type: "button", class: "ghost", onclick: onCancel }, "Cancelar")));
  form.addEventListener("submit", (e) => {
    e.preventDefault();
    if (!t.value.trim()) return void (error.textContent = "Dê um título à nota.");
    error.textContent = "";
    withBusy(save, async () => {
      try {
        await onSave(t.value.trim(), b.value);
      } catch (err) {
        error.textContent = err.message;
      }
    });
  });
  return form;
}

// opts: { heading, list(cursor) → {notes, next_cursor}, create(title, body) → Note,
// showChartLink }
export function notesPanel({ heading, list, create, showChartLink = false }) {
  const items = h("div", { class: "notes" });
  const status = h("p", { class: "muted", "aria-live": "polite" });
  const more = h("button", { type: "button", class: "ghost no-print", hidden: true }, "Carregar mais");
  let cursor = null;

  function noteNode(n) {
    const box = h("article", { class: "note" });
    const show = () => box.replaceChildren(
      h("header", {}, h("h3", {}, n.title),
        h("p", { class: "muted small" }, `Atualizada em ${fmtDate(n.updated_at)}`,
          showChartLink && n.chart_id ? [" · ", h("a", { href: `/mapas/${n.chart_id}` }, "ver mapa")] : null)),
      h("div", { class: "prose note-body" }, renderMarkdown(n.body_md)),
      h("div", { class: "actions no-print" },
        h("button", { type: "button", class: "ghost", onclick: edit }, "Editar"),
        h("button", { type: "button", class: "ghost danger", onclick: remove }, "Excluir")));
    const edit = () => box.replaceChildren(editor({
      title: n.title, body: n.body_md, submitLabel: "Salvar", onCancel: show,
      async onSave(title, body) { n = await notesApi.update(n.id, title, body); show(); },
    }));
    async function remove() {
      if (!confirm(`Excluir a nota "${n.title}"?`)) return;
      try {
        await notesApi.remove(n.id);
        box.remove();
      } catch (err) {
        status.textContent = err.message;
      }
    }
    show();
    return box;
  }

  async function load() {
    try {
      const page = await list(cursor);
      items.append(...page.notes.map(noteNode));
      cursor = page.next_cursor;
      more.hidden = !cursor;
      status.textContent = items.childElementCount ? "" : "Nenhuma nota ainda.";
    } catch (err) {
      status.textContent = err.message;
    }
  }
  more.addEventListener("click", () => withBusy(more, load));

  const add = editor({
    submitLabel: "Adicionar nota",
    async onSave(title, body) {
      const n = await create(title, body);
      items.prepend(noteNode(n));
      status.textContent = "";
      add.reset();
    },
  });
  load();
  return h("section", { class: "notes-panel", "aria-label": heading }, h("h2", {}, heading), add, status, items, more);
}

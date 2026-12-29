// Lista de notas com criação, edição e exclusão. O markdown é renderizado
// com marked e saneado pelo DOMPurify (nunca HTML do usuário sem saneamento).
import { h, withBusy } from "../dom.js";
import { notes as notesApi } from "../api.js";
import { formatTimestamp } from "../time-format.js";
import { decodeInterpretation } from "../general-notes.js";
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

let seq = 0;

function editor({ title = "", body = "", submitLabel, onSave, onCancel, rich = false, showTitle = true }) {
  const p = `ne${++seq}`;
  const t = h("input", { id: `${p}-t`, type: "text", maxlength: 200, value: title, required: true });
  const b = rich
    ? h("div", { id: `${p}-b`, class: "rich-editor", contenteditable: "true", role: "textbox", "aria-multiline": "true", "aria-labelledby": `${p}-label` })
    : h("textarea", { id: `${p}-b`, rows: 8, maxlength: 32768 });
  if (!rich) b.value = body;
  const tools = rich && h("div", { class: "rich-toolbar", role: "group", "aria-label": "Formatação do texto" },
    ...[["Negrito", "bold"], ["Itálico", "italic"], ["Sublinhado", "underline"],
      ["Tachado", "strikeThrough"], ["Parágrafo", "formatBlock", "p"],
      ["Título", "formatBlock", "h3"], ["Subtítulo", "formatBlock", "h4"],
      ["Citação", "formatBlock", "blockquote"], ["Lista", "insertUnorderedList"],
      ["Lista numerada", "insertOrderedList"], ["Desfazer", "undo"], ["Refazer", "redo"]].map(([label, command, value]) => {
      const button = h("button", { type: "button", title: label, "aria-label": label }, label);
      button.addEventListener("mousedown", (event) => event.preventDefault());
      button.addEventListener("click", () => { b.focus(); document.execCommand(command, false, value ?? null); });
      return button;
    }));
  if (rich) {
    b.addEventListener("paste", (event) => {
      event.preventDefault();
      document.execCommand("insertText", false, event.clipboardData.getData("text/plain"));
    });
    b.addEventListener("drop", (event) => event.preventDefault());
  }
  const error = h("p", { class: "error", role: "alert" });
  const save = h("button", { type: "submit", class: "primary" }, submitLabel);
  const form = h("form", { class: "note-editor no-print" },
    showTitle ? [h("label", { for: t.id }, "Título"), t] : null,
    h("label", { id: `${p}-label`, for: b.id }, rich ? "Texto da análise" : "Texto (markdown)"), tools, b, error,
    h("div", { class: "actions" }, save,
      onCancel && h("button", { type: "button", class: "ghost", onclick: onCancel }, "Cancelar")));
  form.addEventListener("submit", (e) => {
    e.preventDefault();
    if (showTitle && !t.value.trim()) return void (error.textContent = "Dê um título à nota.");
    error.textContent = "";
    withBusy(save, async () => {
      try {
        const content = rich ? DOMPurify.sanitize(b.innerHTML, { ALLOWED_TAGS: ["p", "div", "br", "b", "strong", "i", "em", "u", "s", "strike", "h3", "h4", "blockquote", "ul", "ol", "li"], ALLOWED_ATTR: [] }) : b.value;
        if (content.length > 32768) return void (error.textContent = "O texto é longo demais.");
        await onSave(showTitle ? t.value.trim() : title || "Análise", content);
      } catch (err) {
        error.textContent = err.message;
      }
    });
  });
  return form;
}

// opts: { heading, list(cursor) → {notes, next_cursor}, create(title, body) → Note,
// showChartLink }
export function notesPanel({ heading, list, create, showChartLink = false, rich = false }) {
  const items = h("div", { class: "notes" });
  const status = h("p", { class: "muted", "aria-live": "polite" });
  const more = h("button", { type: "button", class: "ghost no-print", hidden: true }, "Carregar mais");
  let cursor = null;

  function noteNode(n) {
    const box = h("article", { class: "note" });
    const show = () => box.replaceChildren(
      h("header", {}, h("h3", {}, n.title),
        h("p", { class: "muted small" }, `Atualizada em ${formatTimestamp(n.updated_at)}`,
          showChartLink && n.chart_id ? [" · ", h("a", { href: `/mapas/${n.chart_id}` }, "ver mapa")] : null)),
      h("div", { class: "prose note-body" }, renderMarkdown(decodeInterpretation(n.body_md)?.body ?? n.body_md)),
      h("div", { class: "actions no-print" },
        decodeInterpretation(n.body_md) ? h("a", { href: "/notas-gerais" }, "Editar interpretação") : h("button", { type: "button", class: "ghost", onclick: edit }, "Editar"),
        h("button", { type: "button", class: "ghost danger", onclick: remove }, "Excluir")));
    const edit = () => box.replaceChildren(editor({
      title: n.title, body: n.body_md, submitLabel: "Salvar", onCancel: show, showTitle: !rich,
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
    submitLabel: rich ? "Salvar análise" : "Adicionar nota", rich, showTitle: !rich,
    async onSave(title, body) {
      const n = await create(title, body);
      items.prepend(noteNode(n));
      status.textContent = "";
      add.reset();
      if (rich) add.querySelector(".rich-editor").replaceChildren();
    },
  });
  load();
  const panel = h("section", { class: "notes-panel", "aria-label": heading }, h("h2", {}, heading), add, status, items, more);
  panel.exportAnalysis = async () => {
    const texts = [];
    let next = null;
    do {
      const page = await list(next);
      for (const note of page.notes) {
        const container = h("div", {}, renderMarkdown(decodeInterpretation(note.body_md)?.body ?? note.body_md));
        texts.push({ title: note.title, text: analysisText(container) });
      }
      next = page.next_cursor;
    } while (next);
    const draft = add.querySelector(rich ? ".rich-editor" : "textarea");
    const text = rich ? analysisText(draft) : draft.value.trim();
    if (text) texts.push({ title: "Rascunho", text });
    return texts;
  };
  panel.appendInterpretation = (text) => {
    const target = add.querySelector(rich ? ".rich-editor" : "textarea");
    if (rich) {
      if (target.textContent.trim()) target.append(h("p", {}, ""));
      for (const line of text.split("\n")) target.append(h("p", {}, line || " "));
    } else target.value += `${target.value ? "\n\n" : ""}${text}`;
    target.focus();
  };
  return panel;
}

// Preserva separações de parágrafos ao extrair texto de conteúdo formatado.
function analysisText(root) {
  const blocks = new Set(["P", "DIV", "H3", "H4", "BLOCKQUOTE", "LI", "BR"]);
  const walk = (node) => {
    if (node.nodeType === 3) return node.nodeValue;
    const content = [...node.childNodes].map(walk).join("");
    return blocks.has(node.nodeName) ? `${content}\n` : content;
  };
  return walk(root).replace(/\n{3,}/g, "\n\n").trim();
}

import { h, withBusy } from "../dom.js";
import { numberedPagination } from "../components/pagination.js";
import { notes } from "../api.js";
import { requireLogin } from "../session.js";
import { PLANETS, SIGNS, ASPECTS } from "../glyphs.js";
import { criteriaLabel, encodeInterpretation, loadInterpretations, paginateInterpretations } from "../general-notes.js";

export function renderGeneralNotes(outlet, _params, signal) {
  if (!requireLogin(outlet, "Notas gerais")) return;
  document.title = "Algedi · notas gerais";
  const items = h("tbody", {});
  const status = h("p", { class: "muted", role: "status" });
  const search = h("input", { id: "general-note-search", type: "search", placeholder: "Buscar pelo título ou critério" });
  const dialog = h("dialog", { class: "general-note-dialog", "aria-labelledby": "general-note-dialog-title" });
  let entries = [];
  let pageNumber = 1;
  const pagination = h("nav", { class: "actions numbered-pagination", "aria-label": "Páginas de notas gerais", hidden: true });
  signal.addEventListener("abort", () => { if (dialog.open) dialog.close(); });
  const select = (id, label, values, required = false) => {
    const field = h("select", { id, required }, h("option", { value: "" }, required ? "Selecione" : "Qualquer"),
      ...values.map(([value, name]) => h("option", { value }, name)));
    return [h("label", { for: id }, label), field];
  };
  function edit(note = null) {
    const c = note?.criteria ?? {};
    const star = h("input", { id: "gn-star", list: "gn-star-options", maxlength: 100, placeholder: "Qualquer estrela" });
    const stars = "Hamal,Algol,Alcyone,Aldebaran,Rigel,Capella,Elnath,Betelgeuse,Alhena,Sirius,Canopus,Adara,Pollux,Procyon,Algieba,Regulus,Alkaid,Algorab,Spica,Arcturus,Mimosa,Acrux,Alphecca,Hadar,Rigil Kentaurus,Dschubba,Antares,Sabik,Nunki,Vega,Altair,Deneb Algedi,Fomalhaut,Deneb,Achernar".split(",");
    const fields = [
      select("gn-planet", "Planeta", Object.entries(PLANETS), true),
      select("gn-sign", "Signo do planeta", SIGNS.map((s) => [s.id, s.name])),
      select("gn-house", "Casa do planeta", Array.from({ length: 12 }, (_, i) => [String(i + 1), `Casa ${i + 1}`])),
      select("gn-aspect", "Aspecto", Object.entries(ASPECTS)),
      select("gn-other", "Outro planeta no aspecto", Object.entries(PLANETS)),
      select("gn-other-sign", "Signo do outro planeta", SIGNS.map((s) => [s.id, s.name])),
      [h("label", { for: "gn-star" }, "Estrelas fixas em conjunção"), star],
    ];
    const keys = ["planet", "sign", "house", "aspect", "other", "otherSign", "star"];
    fields.forEach(([, field], i) => { field.value = c[keys[i]] ?? ""; });
    const title = h("input", { id: "gn-title", maxlength: 200, required: true, value: note?.title ?? "" });
    const body = h("textarea", { id: "gn-body", rows: 8, maxlength: 32000, required: true });
    body.value = note?.body ?? "";
    const error = h("p", { class: "error", role: "alert" });
    const submit = h("button", { type: "submit", class: "primary" }, note ? "Salvar alterações" : "Adicionar nota");
    const form = h("form", { class: "note-editor" }, ...fields.flat(), h("datalist", { id: "gn-star-options" }, ...stars.map((name) => h("option", { value: name }))),
      h("p", { class: "muted" }, "Os campos do aspecto filtram o mesmo outro planeta. Deixe-os em branco para aceitar qualquer aspecto."),
      h("label", { for: title.id }, "Título"), title, h("label", { for: body.id }, "Observação (markdown)"), body, error,
      h("div", { class: "actions" }, submit, h("button", { type: "button", onclick: () => dialog.close() }, "Cancelar")));
    form.addEventListener("submit", (event) => {
      event.preventDefault();
      const criteria = Object.fromEntries(fields.map(([, field], i) => [keys[i], field.value]));
      if (criteria.other && criteria.other === criteria.planet) { error.textContent = "Escolha outro planeta para o aspecto."; return; }
      if (!title.value.trim() || !body.value.trim()) { error.textContent = "Preencha o título e a observação."; return; }
      withBusy(submit, async () => {
        try {
          const encoded = encodeInterpretation(criteria, body.value);
          if (note) await notes.update(note.id, title.value.trim(), encoded);
          else await notes.create(title.value.trim(), encoded);
          dialog.close(); await load();
        } catch (e) { error.textContent = e.message; }
      });
    });
    dialog.replaceChildren(h("div", { class: "page-head" },
      h("h2", { id: "general-note-dialog-title" }, note ? "Editar nota" : "Nova nota"),
      h("button", { type: "button", class: "ghost", "aria-label": "Fechar", onclick: () => dialog.close() }, "×")), form);
    dialog.showModal();
  }
  function renderList() {
    const page = paginateInterpretations(entries, search.value, pageNumber);
    pageNumber = page.current;
    items.replaceChildren(...page.items.map((n) => {
      const open = h("button", { type: "button", class: "note-title-link", onclick: () => edit(n) }, n.title);
      const remove = h("button", { type: "button", class: "danger", "aria-label": `Excluir nota ${n.title}` }, "Excluir");
      remove.addEventListener("click", () => {
        if (!confirm(`Excluir a nota “${n.title}”?`)) return;
        withBusy(remove, async () => {
          try { await notes.remove(n.id); await load(); } catch (e) { status.textContent = e.message; }
        });
      });
      return h("tr", {}, h("td", {}, open), h("td", {}, criteriaLabel(n.criteria)),
        h("td", {}, h("div", { class: "actions" },
          h("button", { type: "button", onclick: () => edit(n) }, "Editar"), remove)));
    }));
    status.textContent = page.total ? "" : search.value.trim() ? "Nenhuma nota encontrada." : "Nenhuma interpretação cadastrada.";
    numberedPagination(pagination, page.current, page.pages, (selected) => {
      pageNumber = selected;
      renderList();
    });
  }
  async function load() {
    try {
      const loaded = await loadInterpretations(notes);
      if (signal.aborted) return;
      entries = loaded;
      renderList();
    } catch (e) { if (!signal.aborted) status.textContent = e.message; }
  }
  search.addEventListener("input", () => { pageNumber = 1; renderList(); });
  outlet.append(
    h("div", { class: "page-head" }, h("h1", {}, "Notas gerais"),
      h("button", { type: "button", class: "primary", onclick: () => edit() }, "Nova nota")),
    h("label", { for: search.id }, "Buscar"), search,
    h("table", { class: "data list" }, h("caption", { class: "visually-hidden" }, "Notas gerais"),
      h("thead", {}, h("tr", {}, h("th", { scope: "col" }, "Título"),
        h("th", { scope: "col" }, "Critérios"), h("th", { scope: "col" }, "Ações"))), items),
    status, pagination, dialog);
  load();
}

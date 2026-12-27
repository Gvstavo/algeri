// Mapas salvos: lista (/mapas), novo (/mapas/novo), ver (/mapas/{id}) e
// editar (/mapas/{id}/editar).
import { h, withBusy } from "../dom.js";
import { numberedPagination } from "../components/pagination.js";
import { charts } from "../api.js";
import { navigate } from "../router.js";
import { currentSettings, requireLogin } from "../session.js";
import { birthForm } from "../components/birth-form.js";
import { notesPanel } from "../components/notes-panel.js";
import { chartView } from "./chart.js";
import { formatBirthLocal, formatDateFull, formatOffset } from "../time-format.js";

const fail = (outlet, signal, e) => signal.aborted || outlet.append(h("p", { class: "error", role: "alert" },
  e.status === 404 ? "Mapa não encontrado." : e.message));

export function renderChartList(outlet, _params, signal) {
  if (!requireLogin(outlet, "Meus mapas")) return;
  document.title = "Algedi · meus mapas";
  const search = h("input", { id: "chart-q", type: "search", maxlength: 200, placeholder: "Buscar pelo nome" });
  const body = h("tbody", {});
  const status = h("p", { class: "muted", "aria-live": "polite" });
  const pagination = h("nav", { class: "actions numbered-pagination", "aria-label": "Páginas de mapas", hidden: true });
  let cursors = [null];
  let currentPage = 1;
  let reqSeq = 0;

  async function load(reset, selected = 1) {
    const mine = ++reqSeq;
    if (reset) cursors = [null];
    const cursor = cursors[selected - 1];
    try {
      const page = await charts.list({ q: search.value.trim(), cursor });
      if (mine !== reqSeq || signal.aborted) return;
      body.replaceChildren(...page.charts.map((c) => {
        const [d, t] = c.birth_local.split("T");
        const remove = h("button", { type: "button", class: "ghost danger", "aria-label": `Excluir mapa ${c.name}` }, "Excluir");
        remove.addEventListener("click", () => {
          if (!confirm(`Excluir o mapa "${c.name}" e as notas dele?`)) return;
          withBusy(remove, async () => {
            try {
              await charts.remove(c.id);
              if (!signal.aborted) await load(true);
            } catch (e) {
              if (!signal.aborted) status.textContent = e.message;
            }
          });
        });
        return h("tr", {}, h("td", {}, h("a", { href: `/mapas/${c.id}` }, c.name)),
          h("td", { class: "num" }, h("time", { datetime: d, title: formatDateFull(d) }, formatBirthLocal(d, t))), h("td", {}, c.place_name),
          h("td", { class: "no-print" }, remove));
      }));
      currentPage = selected;
      if (cursors[selected] !== page.next_cursor) {
        cursors = cursors.slice(0, selected);
        if (page.next_cursor) cursors.push(page.next_cursor);
      }
      numberedPagination(pagination, currentPage, cursors.length, (number) => load(false, number));
      status.textContent = body.childElementCount ? "" : search.value.trim() ? "Nenhum mapa com esse nome." : "Nenhum mapa salvo ainda.";
    } catch (e) {
      if (mine === reqSeq) status.textContent = e.message;
    }
  }
  let timer = 0;
  search.addEventListener("input", () => { reqSeq++; pagination.hidden = true; clearTimeout(timer); timer = setTimeout(() => load(true), 250); });
  signal.addEventListener("abort", () => clearTimeout(timer));
  outlet.append(
    h("div", { class: "page-head" }, h("h1", {}, "Meus mapas"), h("a", { class: "button primary", href: "/mapas/novo" }, "Novo mapa")),
    h("label", { for: "chart-q" }, "Buscar"), search,
    h("table", { class: "data list" }, h("caption", { class: "visually-hidden" }, "Mapas salvos"),
      h("thead", {}, h("tr", {}, h("th", { scope: "col" }, "Nome"), h("th", { scope: "col" }, "Nascimento"),
        h("th", { scope: "col" }, "Local"), h("th", { scope: "col", class: "no-print" }, "Ações"))), body),
    status, pagination);
  load(true);
}

export function renderChartNew(outlet) {
  if (!requireLogin(outlet, "Novo mapa")) return;
  document.title = "Algedi · novo mapa";
  outlet.append(birthForm({
    title: "Novo mapa", submitLabel: "Salvar mapa", withName: true, defaults: currentSettings(),
    async onSubmit(birth, name) {
      const saved = await charts.create(name, birth);
      navigate(`/mapas/${saved.id}`, { replace: true });
    },
  }));
}

export function renderChartEdit(outlet, { id }, signal) {
  if (!requireLogin(outlet, "Editar mapa")) return;
  document.title = "Algedi · editar mapa";
  charts.get(id).then((c) => {
    if (signal.aborted) return;
    outlet.append(birthForm({
      title: `Editar “${c.name}”`, submitLabel: "Salvar alterações", withName: true, name: c.name, initial: c.birth,
      async onSubmit(birth, name) {
        await charts.update(id, name, birth);
        navigate(`/mapas/${id}`, { replace: true });
      },
    }));
  }).catch((e) => fail(outlet, signal, e));
}

export function renderChartShow(outlet, { id }, signal) {
  if (!requireLogin(outlet, "Mapa")) return;
  charts.get(id).then((c) => {
    if (signal.aborted) return;
    document.title = `Algedi · ${c.name}`;
    const extra = [];
    const changed = c.warnings.find((w) => w.code === "tz_offset_changed");
    if (changed) {
      const update = h("button", { type: "button", class: "ghost no-print" }, "Recalcular com a tzdata atual");
      update.addEventListener("click", () => withBusy(update, async () => {
        try {
          await charts.update(id, c.name, c.birth); // o PUT resolve de novo com a tzdata atual
          navigate(`/mapas/${id}`, { replace: true });
        } catch (e) {
          update.replaceWith(h("span", { class: "error" }, e.message));
        }
      }));
      extra.push(h("li", {}, `A tzdata atual dá outro offset para esta data (${formatOffset(changed.recalculated_offset_sec)}); `
        + `o mapa usa o salvo (${formatOffset(c.saved_time.utc_offset_sec)}). `, update));
    }
    async function remove() {
      if (!confirm(`Excluir o mapa "${c.name}" e as notas dele?`)) return;
      try {
        await charts.remove(id);
        navigate("/mapas", { replace: true });
      } catch (e) {
        alert(e.message);
      }
    }
    outlet.append(
      ...chartView({ title: c.name, birth: c.birth, result: c, extraWarnings: extra,
        analysis: notesPanel({
          heading: "Análises deste mapa",
          list: (cursor) => charts.notes(id, cursor),
          create: (title, body) => charts.addNote(id, title, body),
          rich: true,
        }) }),
      h("div", { class: "actions no-print" },
        h("a", { class: "button", href: `/mapas/${id}/editar` }, "Editar"),
        h("button", { type: "button", onclick: () => print() }, "Imprimir"),
        h("button", { type: "button", class: "danger", onclick: remove }, "Excluir")));
  }).catch((e) => fail(outlet, signal, e));
}

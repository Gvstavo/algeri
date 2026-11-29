// Notas (/notas): gerais (sem mapa) e, em outra aba, todas.
import { h } from "../dom.js";
import { notes } from "../api.js";
import { requireLogin } from "../session.js";
import { notesPanel } from "../components/notes-panel.js";

export function renderNotes(outlet) {
  if (!requireLogin(outlet, "Notas")) return;
  document.title = "Algedi · notas";
  const all = new URLSearchParams(location.search).get("todas") === "1";
  outlet.append(h("h1", {}, "Notas"),
    h("nav", { class: "tabs no-print", "aria-label": "Filtro de notas" },
      h("a", { href: "/notas", "aria-current": all ? null : "page" }, "Gerais"),
      h("a", { href: "/notas?todas=1", "aria-current": all ? "page" : null }, "Todas (inclusive de mapas)")),
    notesPanel({
      heading: all ? "Todas as notas" : "Notas gerais",
      list: (cursor) => notes.list({ general: !all, cursor }),
      create: (title, body) => notes.create(title, body),
      showChartLink: true,
    }));
}

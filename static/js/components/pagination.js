import { h } from "../dom.js";

// Exibe uma janela de até cinco páginas e mantém a página atual identificada.
export function numberedPagination(nav, current, total, onSelect) {
  nav.hidden = total <= 1;
  const start = Math.max(1, Math.min(current - 2, total - 4));
  const end = Math.min(total, start + 4);
  const button = (page, label) => h("button", { type: "button", "aria-label": `Página ${page}`,
    "aria-current": page === current ? "page" : null, onclick: () => onSelect(page) }, label);
  const children = [];
  if (start > 1) children.push(button(start - 1, "‹"));
  for (let page = start; page <= end; page++) children.push(button(page, String(page)));
  if (end < total) children.push(button(end + 1, "›"));
  nav.replaceChildren(...children);
}

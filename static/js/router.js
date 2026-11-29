// Roteador da SPA (History API). Links internos são interceptados; o
// servidor devolve index.html para rotas desconhecidas fora de /api.

const routes = new Map();
let outlet = null;

export function route(path, render) {
  routes.set(path, render);
}

export function navigate(path, { replace = false } = {}) {
  if (replace) history.replaceState(null, "", path);
  else history.pushState(null, "", path);
  render();
}

function render() {
  const page = routes.get(location.pathname) ?? routes.get("*");
  outlet.replaceChildren();
  page(outlet);
  outlet.focus({ preventScroll: true }); // leitores de tela anunciam a nova página
  window.scrollTo(0, 0);
}

export function start(container) {
  outlet = container;
  window.addEventListener("popstate", render);
  document.addEventListener("click", (e) => {
    const a = e.target.closest("a[href]");
    if (!a || a.target || a.origin !== location.origin || e.metaKey || e.ctrlKey || e.shiftKey) return;
    if (a.pathname.startsWith("/api/") || a.hasAttribute("download") || !routes.has(a.pathname)) return;
    e.preventDefault();
    navigate(a.pathname + a.search);
  });
  render();
}

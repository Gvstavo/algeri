// Roteador da SPA (History API). Links internos são interceptados; o
// servidor devolve index.html para rotas desconhecidas fora de /api.
// Padrões com parâmetros: route("/mapas/:id", (outlet, { id }, signal) => …).
// signal (AbortSignal) é abortado quando o usuário sai da página: respostas
// assíncronas atrasadas não devem escrever no outlet depois disso.
import { compile, match } from "./route-match.js";

const routes = [];
let fallback = null;
let outlet = null;
let current = null;
const listeners = [];

export function route(path, render) {
  if (path === "*") return void (fallback = render);
  routes.push({ ...compile(path), render });
}

// Chamado a cada troca de página (ex.: marcar o link atual no menu).
export const onNavigate = (fn) => listeners.push(fn);

export function navigate(path, { replace = false } = {}) {
  if (replace) history.replaceState(null, "", path);
  else history.pushState(null, "", path);
  render();
}

function render() {
  current?.abort();
  delete document.body.dataset.chartSect;
  delete document.body.dataset.chartTheme;
  current = new AbortController();
  const m = match(routes, location.pathname);
  outlet.replaceChildren();
  (m ? m.route.render : fallback)(outlet, m ? m.params : {}, current.signal);
  listeners.forEach((fn) => fn(location.pathname));
  outlet.focus({ preventScroll: true }); // leitores de tela anunciam a nova página
  window.scrollTo(0, 0);
}

export function start(container) {
  outlet = container;
  window.addEventListener("popstate", render);
  document.addEventListener("click", (e) => {
    const a = e.target.closest("a[href]");
    if (!a || a.target || a.origin !== location.origin || e.metaKey || e.ctrlKey || e.shiftKey) return;
    if (a.pathname.startsWith("/api/") || a.hasAttribute("download") || !match(routes, a.pathname)) return;
    e.preventDefault();
    navigate(a.pathname + a.search);
  });
  render();
}

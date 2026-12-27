// Ponto de entrada da SPA.
import { h } from "./dom.js";
import { ApiError, account, auth, fixtureMode, meta } from "./api.js";
import { navigate, onNavigate, route, start } from "./router.js";
import { applyTheme, loadSession, onSessionChange, session, signedOut } from "./session.js";
import { renderHome } from "./pages/home.js";
import { renderChart } from "./pages/chart.js";
import { renderAbout, renderNotFound } from "./pages/about.js";
import { renderLogin, renderRegister } from "./pages/auth.js";
import { renderChartEdit, renderChartList, renderChartNew, renderChartShow } from "./pages/charts.js";
import { renderGeneralNotes } from "./pages/general-notes.js";
import { renderNotes } from "./pages/notes.js";
import { renderAccount } from "./pages/account.js";
import { renderSettings } from "./pages/settings.js";

route("/", renderHome);
route("/mapa", renderChart);
route("/sobre", renderAbout);
route("/entrar", renderLogin);
route("/cadastro", renderRegister);
route("/mapas", renderChartList);
route("/mapas/novo", renderChartNew);
route("/mapas/:id", renderChartShow);
route("/mapas/:id/editar", renderChartEdit);
route("/notas", renderNotes);
route("/notas-gerais", renderGeneralNotes);
route("/conta", renderAccount);
route("/configuracoes", renderSettings);
route("*", renderNotFound);

// Tema: o da conta (com sessão) ou a escolha local.
const saved = localStorage.getItem("algedi_theme");
if (saved === "night" || saved === "parchment") document.documentElement.dataset.theme = saved;
const toggle = document.getElementById("theme-toggle");
const syncToggle = () => {
  const night = document.documentElement.dataset.theme !== "parchment";
  toggle.setAttribute("aria-pressed", String(!night));
  toggle.textContent = night ? "Tema claro" : "Tema escuro";
};
toggle.addEventListener("click", async () => {
  applyTheme(document.documentElement.dataset.theme === "parchment" ? "night" : "parchment");
  syncToggle();
  if (session.user && session.settings) { // preferências desconhecidas: não grava por cima
    try {
      session.settings = await account.saveSettings({ ...session.settings, theme: document.documentElement.dataset.theme });
    } catch { /* fica só local */ }
  }
});
syncToggle();

// Menu: muda com a sessão; o link da página atual leva aria-current.
const nav = document.getElementById("main-nav");
function markCurrent(path) {
  for (const a of nav.querySelectorAll("a")) {
    const p = a.getAttribute("href");
    const on = p === "/" ? path === "/" : path === p || path.startsWith(`${p}/`);
    if (on) a.setAttribute("aria-current", "page");
    else a.removeAttribute("aria-current");
  }
}
function renderNav() {
  const link = (href, text) => h("a", { href }, text);
  const logout = h("button", { type: "button", class: "ghost" }, "Sair");
  // Só sai no front se o servidor apagou a sessão (ou ela já não existia):
  // senão o cookie continua valendo e a próxima pessoa entraria na conta.
  logout.addEventListener("click", async () => {
    try {
      await auth.logout();
    } catch (e) {
      if (!(e instanceof ApiError) || e.status !== 401) {
        alert(`Não foi possível sair: ${e.message} Tente de novo.`);
        return;
      }
    }
    signedOut();
    navigate("/");
  });
  nav.replaceChildren(link("/", "Calcular"),
    ...(sessionStorage.getItem("algedi_last") ? [link("/mapa", "Mapa atual")] : []),
    ...(session.user
      ? [link("/mapas", "Mapas"), link("/notas-gerais", "Notas Gerais"), link("/conta", "Conta"), link("/configuracoes", "Configurações"), link("/sobre", "Sobre"), logout]
      : [link("/sobre", "Sobre"), link("/entrar", "Entrar"), link("/cadastro", "Criar conta")]));
  markCurrent(location.pathname);
}
onSessionChange(() => { renderNav(); syncToggle(); });
onNavigate(renderNav);

// Rodapé: link do código-fonte (AGPL §13).
meta().then((m) => {
  const link = document.getElementById("source-link");
  if (m.source_url && /^https:\/\//.test(m.source_url)) link.href = m.source_url;
}).catch(() => {});

if (fixtureMode()) {
  document.body.prepend(h("p", { class: "fixture-banner", role: "status" },
    "Modo fixtures: os dados são de exemplo (static/fixtures/), não do seu mapa. ",
    h("a", { href: "/?fixtures=0" }, "Desligar")));
}

// A sessão vem antes da primeira página (páginas de conta dependem dela).
loadSession().finally(() => start(document.getElementById("main")));

// Ponto de entrada da SPA.
import { h } from "./dom.js";
import { fixtureMode, meta } from "./api.js";
import { route, start } from "./router.js";
import { renderHome } from "./pages/home.js";
import { renderChart } from "./pages/chart.js";
import { renderAbout, renderNotFound } from "./pages/about.js";

route("/", renderHome);
route("/mapa", renderChart);
route("/sobre", renderAbout);
route("*", renderNotFound);

// Tema: preferência local até existirem as configurações da conta (fase 7).
const saved = localStorage.getItem("algedi_theme");
if (saved === "night" || saved === "parchment") document.documentElement.dataset.theme = saved;
document.getElementById("theme-toggle").addEventListener("click", () => {
  const next = document.documentElement.dataset.theme === "parchment" ? "night" : "parchment";
  document.documentElement.dataset.theme = next;
  localStorage.setItem("algedi_theme", next);
});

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

start(document.getElementById("main"));

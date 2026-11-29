// Página de conferência da roda com as fixtures (só em dev).
import "../components/astro-wheel.js";

const wheel = document.getElementById("wheel");
const select = document.getElementById("fixture");
const params = new URLSearchParams(location.search);
if (params.get("theme")) document.documentElement.dataset.theme = params.get("theme");
if (params.get("fixture")) select.value = params.get("fixture");

async function load() {
  const res = await fetch(`/fixtures/${select.value}.json`);
  if (!res.ok) throw new Error(`fixture: HTTP ${res.status}`);
  wheel.chart = (await res.json()).chart;
}
const reload = () => load().catch((e) => console.error(e));
select.addEventListener("change", reload);
document.getElementById("theme").addEventListener("click", () => {
  const root = document.documentElement;
  root.dataset.theme = root.dataset.theme === "parchment" ? "night" : "parchment";
});
reload();

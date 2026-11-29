// Sobre (/sobre).
import { h } from "../dom.js";

export function renderAbout(outlet) {
  document.title = "Algedi · sobre";
  outlet.append(h("article", { class: "prose" },
    h("h1", {}, "Sobre o Algedi"),
    h("p", {}, "Mapas astrais tradicionais: os sete planetas clássicos, casas Placidus, aspectos ptolomaicos, dignidades essenciais (pontuação de Lilly), faces, decanos, partes, nodos e estrelas fixas."),
    h("p", {}, "Efemérides: Swiss Ephemeris. Fusos: tzdata da IANA. Cidades: GeoNames (CC BY 4.0)."),
    h("p", {}, "Software livre sob a licença AGPL-3.0, sem fins comerciais.")));
}

export function renderNotFound(outlet) {
  document.title = "Algedi · página não encontrada";
  outlet.append(h("h1", {}, "Página não encontrada"), h("p", {}, h("a", { href: "/" }, "Voltar ao início")));
}

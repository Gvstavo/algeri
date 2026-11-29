// <dignity-table>: regentes da posição de cada planeta (domicílio, exaltação,
// triplicidade, termo, face e decano), debilidades e pontuação de Lilly.
// A célula fica destacada (e marcada em texto) quando o planeta é o regente.
import { h } from "../dom.js";
import { caption, glyphOnly, label, position } from "./format.js";

const COLS = [
  ["domicile", "Domicílio"], ["exaltation", "Exaltação"], ["triplicity", "Triplicidade"],
  ["term", "Termo"], ["face", "Face"], ["decan", "Decano"],
];

class DignityTable extends HTMLElement {
  set chart(chart) {
    const rows = chart.planets.map((p) => {
      const d = p.dignity;
      const cells = COLS.map(([key]) => {
        const ruler = p.rulers[key];
        const own = key !== "decan" && d[key];
        return h("td", { class: own ? "own" : "" }, glyphOnly(ruler),
          own ? h("span", { class: "visually-hidden" }, " (próprio)") : null);
      });
      const debility = [d.detriment && "exílio", d.fall && "queda", d.peregrine && "peregrino"]
        .filter(Boolean).join(", ");
      return h("tr", {},
        h("th", { scope: "row" }, label(p.id)),
        h("td", {}, position(p.longitude, p.retrograde)),
        cells,
        h("td", {}, debility || "—"),
        h("td", { class: `num score ${d.score > 0 ? "pos-score" : d.score < 0 ? "neg-score" : ""}` },
          d.score > 0 ? `+${d.score}` : String(d.score)));
    });
    this.replaceChildren(h("table", { class: "data" },
      caption("Dignidades essenciais (pontuação de Lilly)"),
      h("thead", {}, h("tr", {},
        h("th", { scope: "col" }, "Planeta"), h("th", { scope: "col" }, "Posição"),
        COLS.map(([, t]) => h("th", { scope: "col" }, t)),
        h("th", { scope: "col" }, "Debilidades"), h("th", { scope: "col" }, "Pontos"))),
      h("tbody", {}, rows)));
  }
}
customElements.define("dignity-table", DignityTable);

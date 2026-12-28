// <dignity-table>: regentes da posição de cada planeta (domicílio, exaltação,
// triplicidade, termo, face e decano), estado (dignidades maiores, júbilo e
// debilidades) e pontuação de Lilly. A célula fica destacada (e marcada em
// texto) quando o planeta é o regente. O júbilo é acidental e não pontua.
import { h } from "../dom.js";
import { solarState } from "./solar-state.js";
import { caption, glyphOnly, label, position } from "./format.js";

// [chave, abreviação, nome completo]
const COLS = [
  ["domicile", "Dom.", "Domicílio"], ["exaltation", "Exalt.", "Exaltação"],
  ["triplicity", "Trip.", "Triplicidade"], ["term", "Termo", "Termo (egípcio)"],
  ["face", "Face", "Face"], ["decan", "Dec.", "Decano"],
];

// Marcas do estado: dignidades maiores, júbilo e debilidades.
function stateTags(p, sun) {
  const d = p.dignity;
  const solar = solarState(p, sun);
  const tags = [
    solar && [solar, solar === "cazimi" ? "good" : "bad"],
    d.domicile && ["domicílio", "good"],
    d.exaltation && ["exaltado", "good"],
    [1, 4, 7, 10].includes(p.house) && ["Angular", "good"],
    p.joy && [`júbilo (casa ${p.house})`, "good"],
    d.detriment && ["exílio", "bad"],
    d.fall && ["queda", "bad"],
    d.peregrine && ["peregrino", "bad"],
  ].filter(Boolean);
  if (!tags.length) return h("span", { class: "muted" }, "—");
  return h("span", { class: "tags" }, tags.map(([text, kind]) => h("span", { class: `tag ${kind}` }, text)));
}

class DignityTable extends HTMLElement {
  set chart(chart) {
    const sun = chart.planets.find((p) => p.id === "sun");
    const rows = chart.planets.map((p) => {
      const d = p.dignity;
      const cells = COLS.map(([key]) => {
        const own = key !== "decan" && d[key];
        return h("td", { class: own ? "own" : "" }, glyphOnly(p.rulers[key]),
          own ? h("span", { class: "visually-hidden" }, " (próprio)") : null);
      });
      return h("tr", {},
        h("th", { scope: "row" }, label(p.id)),
        h("td", { class: "nowrap" }, position(p.longitude, p.retrograde)),
        h("td", { class: "num" }, String(p.house)),
        cells,
        h("td", { class: "state" }, stateTags(p, sun)),
        h("td", { class: `num score ${d.score > 0 ? "pos-score" : d.score < 0 ? "neg-score" : ""}` },
          d.score > 0 ? `+${d.score}` : String(d.score)));
    });
    this.replaceChildren(h("table", { class: "data compact" },
      caption("Dignidades essenciais (pontuação de Lilly)"),
      h("thead", {}, h("tr", {},
        h("th", { scope: "col" }, "Planeta"), h("th", { scope: "col" }, "Posição"),
        h("th", { scope: "col" }, "Casa"),
        COLS.map(([, short, full]) => h("th", { scope: "col" }, h("abbr", { title: full }, short))),
        h("th", { scope: "col" }, "Estado"),
        h("th", { scope: "col" }, h("abbr", { title: "Pontos de Lilly" }, "Pts.")))),
      h("tbody", {}, rows)));
  }
}
customElements.define("dignity-table", DignityTable);

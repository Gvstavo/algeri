// <points-table>: ângulos, cúspides, nodos, partes e almutens.
import { h } from "../dom.js";
import { caption, glyphOnly, label, position } from "./format.js";
import { norm } from "../wheel/geometry.js";

const rulerList = (r) => r
  ? h("span", { class: "rulers" }, glyphOnly(r.domicile), " ", glyphOnly(r.exaltation), " ",
      glyphOnly(r.triplicity), " ", glyphOnly(r.term), " ", glyphOnly(r.face))
  : h("span", { class: "muted" }, "—");

class PointsTable extends HTMLElement {
  set chart(chart) {
    const { asc, mc, asc_rulers: ascR, mc_rulers: mcR } = chart.angles;
    const pointRows = [
      ["ASC", asc, ascR], ["MC", mc, mcR], ["DSC", norm(asc + 180), null], ["IC", norm(mc + 180), null],
    ].map(([name, lon, r]) => h("tr", {}, h("th", { scope: "row" }, name),
      h("td", {}, position(lon)), h("td", {}, rulerList(r))));
    for (const [id, n] of [["north_node", chart.nodes.north], ["south_node", chart.nodes.south]]) {
      pointRows.push(h("tr", {}, h("th", { scope: "row" }, label(id)),
        h("td", {}, position(n.longitude, n.retrograde)), h("td", {}, h("span", { class: "muted" }, "—"))));
    }
    for (const p of chart.parts) {
      pointRows.push(h("tr", {}, h("th", { scope: "row" }, label(p.id)),
        h("td", {}, position(p.longitude)), h("td", {}, rulerList(p.rulers))));
    }

    const almuten = Object.entries({ asc: "Ascendente", mc: "Meio do Céu", fortune: "Fortuna" })
      .map(([k, name]) => {
        const a = chart.almuten[k];
        return h("tr", {}, h("th", { scope: "row" }, name),
          h("td", {}, a.planets.map((p, i) => [i ? ", " : "", label(p)])),
          h("td", { class: "num" }, String(a.score)));
      });

    const houses = chart.cusps.map((lon, i) =>
      h("tr", {}, h("th", { scope: "row", class: "num" }, String(i + 1)), h("td", {}, position(lon))));

    this.replaceChildren(
      h("table", { class: "data" }, caption("Ângulos, nodos e partes"),
        h("thead", {}, h("tr", {}, ["Ponto", "Posição", "Regentes (dom., exalt., trip., termo, face)"]
          .map((t) => h("th", { scope: "col" }, t)))),
        h("tbody", {}, pointRows)),
      h("table", { class: "data" }, caption("Almutens"),
        h("thead", {}, h("tr", {}, ["Ponto", "Almuten", "Pontos"].map((t) => h("th", { scope: "col" }, t)))),
        h("tbody", {}, almuten)),
      h("table", { class: "data" },
        caption(`Cúspides (${chart.house_system === "placidus" ? "Placidus" : "Casas Iguais"})`),
        h("thead", {}, h("tr", {}, ["Casa", "Cúspide"].map((t) => h("th", { scope: "col" }, t)))),
        h("tbody", {}, houses)));
  }
}
customElements.define("points-table", PointsTable);

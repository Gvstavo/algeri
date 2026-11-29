// <stars-table>: conjunções de estrelas fixas com planetas, ângulos, nodos e Fortuna.
import { h } from "../dom.js";
import { caption, label, orb, position } from "./format.js";

const ANGLES = { asc: "ASC", mc: "MC", dsc: "DSC", ic: "IC" };

class StarsTable extends HTMLElement {
  set chart(chart) {
    const stars = new Map(chart.fixed_stars.map((s) => [s.name, s]));
    const rows = [...chart.star_conjunctions].sort((a, b) => a.orb - b.orb).map((c) => {
      const s = stars.get(c.star);
      const kind = [s?.royal && "real", s?.behenian && "beheniana"].filter(Boolean).join(", ");
      return h("tr", {},
        h("th", { scope: "row" }, c.star), h("td", {}, s ? position(s.longitude) : "—"),
        h("td", { class: "num" }, s ? s.magnitude.toFixed(2) : "—"), h("td", {}, kind || "—"),
        h("td", {}, ANGLES[c.point] ?? label(c.point)), h("td", { class: "num" }, orb(c.orb)));
    });
    this.replaceChildren(h("table", { class: "data" }, caption("Estrelas fixas em conjunção"),
      h("thead", {}, h("tr", {}, ["Estrela", "Posição", "Mag.", "Tipo", "Com", "Orbe"]
        .map((t) => h("th", { scope: "col" }, t)))),
      h("tbody", {}, rows.length ? rows : h("tr", {}, h("td", { colspan: 6 }, "Nenhuma conjunção dentro do orbe.")))));
  }
}
customElements.define("stars-table", StarsTable);

// <aspect-table>: aspectos ptolomaicos com orbe e aplicativo/separativo.
import { h } from "../dom.js";
import { caption, label, orb } from "./format.js";

class AspectTable extends HTMLElement {
  set chart(chart) {
    const rows = [...chart.aspects].sort((a, b) => a.orb - b.orb).map((a) =>
      h("tr", {},
        h("td", {}, label(a.first)), h("td", {}, label(a.type)), h("td", {}, label(a.second)),
        h("td", { class: "num" }, orb(a.orb)),
        h("td", {}, a.applying ? "aplicativo" : "separativo")));
    this.replaceChildren(h("table", { class: "data" },
      caption("Aspectos (por orbe)"),
      h("thead", {}, h("tr", {},
        ["Planeta", "Aspecto", "Planeta", "Orbe", "Movimento"].map((t) => h("th", { scope: "col" }, t)))),
      h("tbody", {}, rows.length ? rows : h("tr", {}, h("td", { colspan: 5 }, "Nenhum aspecto dentro do orbe.")))));
  }
}
customElements.define("aspect-table", AspectTable);

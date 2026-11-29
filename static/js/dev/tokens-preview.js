// Página de conferência visual dos tokens e do sprite (só em dev).
import { glyph, PLANETS, SIGNS, ASPECTS, POINTS, ELEMENT_NAMES } from "../glyphs.js";

function cell(content, caption, className = "") {
  const div = document.createElement("div");
  div.className = `cell ${className}`;
  div.append(content, caption);
  return div;
}

const elements = document.getElementById("elements");
for (const [el, name] of Object.entries(ELEMENT_NAMES)) {
  const sw = document.createElement("div");
  sw.className = "swatch";
  sw.style.background = `color-mix(in srgb, var(--color-${el}) calc(var(--element-sector-opacity) * 100%), transparent)`;
  sw.style.border = `2px solid var(--color-${el})`;
  elements.append(cell(sw, name, `el-${el}`));
}

const grid = document.getElementById("glyphs");
const add = (id, name, className) => grid.append(cell(glyph(id, name), name, className));
for (const [id, name] of Object.entries(PLANETS)) add(id, name);
for (const s of SIGNS) add(s.id, s.name, `el-${s.element}`);
for (const [id, name] of Object.entries(ASPECTS)) add(id, name);
for (const [, [id, name]] of Object.entries(POINTS)) add(id, name);
add("star", "Estrela fixa");
add("retrograde", "Retrógrado");

document.getElementById("theme").addEventListener("click", () => {
  const root = document.documentElement;
  root.dataset.theme = root.dataset.theme === "parchment" ? "night" : "parchment";
});

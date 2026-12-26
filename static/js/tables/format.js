// Formatação comum das tabelas: nomes em pt-BR, posições e orbes.
import { formatLon, glyph, glyphFor } from "../glyphs.js";
import { h } from "../dom.js";

export const nameOf = (id) => glyphFor(id)?.name ?? id;

// Glifo + nome de um planeta, ponto ou aspecto.
export function label(id) {
  const info = glyphFor(id);
  return h("span", { class: "label" }, glyph(info?.glyph ?? "lot"), " ", info?.name ?? id);
}

// Só o glifo, com o nome acessível (para células compactas).
export function glyphOnly(id) {
  if (!id) return h("span", { class: "muted" }, "—");
  const info = glyphFor(id);
  return glyph(info?.glyph ?? "lot", info?.name ?? id);
}

// "24°27′ ♉" com o glifo do signo e o nome acessível.
export function position(lon, retrograde = false) {
  const { sign, text } = formatLon(lon);
  return h("span", { class: `pos el-${sign.element} sign-${sign.id}` },
    h("span", { class: "num" }, text), " ", glyph(sign.id, sign.name),
    retrograde ? h("abbr", { title: "retrógrado", class: "retro" }, " R") : null);
}

export { orb } from "../time-format.js";

export const caption = (text) => h("caption", {}, text);

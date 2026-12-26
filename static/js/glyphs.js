// Glifos do sprite static/glyphs/glyphs.svg e nomes em pt-BR dos ids da API.
// Monta os elementos com createElementNS (nunca innerHTML).

const SVG_NS = "http://www.w3.org/2000/svg";
export const SPRITE_URL = "/glyphs/glyphs.svg";

export const PLANETS = {
  sun: "Sol", moon: "Lua", mercury: "Mercúrio", venus: "Vênus",
  mars: "Marte", jupiter: "Júpiter", saturn: "Saturno",
};

// Cores dos glifos planetários, independentes das cores dos signos.
export const PLANET_COLORS = {
  sun: "red", mars: "red", jupiter: "red", moon: "blue",
  mercury: "green", venus: "green", saturn: "black",
};

// Na ordem do zodíaco, com o elemento de cada signo.
export const SIGNS = [
  ["aries", "Áries", "fire"], ["taurus", "Touro", "earth"],
  ["gemini", "Gêmeos", "air"], ["cancer", "Câncer", "water"],
  ["leo", "Leão", "fire"], ["virgo", "Virgem", "earth"],
  ["libra", "Libra", "air"], ["scorpio", "Escorpião", "water"],
  ["sagittarius", "Sagitário", "fire"], ["capricorn", "Capricórnio", "earth"],
  ["aquarius", "Aquário", "air"], ["pisces", "Peixes", "water"],
].map(([id, name, element]) => ({ id, name, element }));

export const ASPECTS = {
  conjunction: "Conjunção", sextile: "Sextil", square: "Quadratura",
  trine: "Trígono", opposition: "Oposição",
};

// Pontos da API → id do glifo. Partes opcionais usam o glifo genérico "lot".
export const POINTS = {
  north_node: ["north-node", "Nodo Norte"],
  south_node: ["south-node", "Nodo Sul"],
  fortune: ["fortune", "Parte da Fortuna"],
  spirit: ["spirit", "Parte do Espírito"],
  eros: ["lot", "Parte de Eros"],
  necessity: ["lot", "Parte da Necessidade"],
  courage: ["lot", "Parte da Coragem"],
  victory: ["lot", "Parte da Vitória"],
  nemesis: ["lot", "Parte de Nêmesis"],
};

export const ELEMENT_NAMES = { fire: "Fogo", earth: "Terra", air: "Ar", water: "Água" };

// Glifo e nome de qualquer id da API (planeta, signo, aspecto ou ponto).
const LOOKUP = new Map([
  ...Object.entries(PLANETS).map(([id, name]) => [id, { glyph: id, name }]),
  ...SIGNS.map((s) => [s.id, { glyph: s.id, name: s.name }]),
  ...Object.entries(ASPECTS).map(([id, name]) => [id, { glyph: id, name }]),
  ...Object.entries(POINTS).map(([id, [g, name]]) => [id, { glyph: g, name }]),
]);
const SPRITE_IDS = new Set([...[...LOOKUP.values()].map((v) => v.glyph), "star", "retrograde"]);

export function glyphFor(apiId) {
  return LOOKUP.get(apiId) ?? null;
}

// Signo e texto "grau°minuto′" no signo, arredondando a longitude inteira
// ao minuto (29°59,7′ de Virgem vira 0°00′ de Libra, nunca "30°00′").
export function formatLon(longitude) {
  const t = Math.round((((longitude % 360) + 360) % 360) * 60) % 21600;
  const sign = SIGNS[Math.floor(t / 1800)];
  const deg = Math.floor(t / 60) % 30;
  const min = t % 60;
  return { sign, text: `${deg}°${String(min).padStart(2, "0")}′` };
}

export function signAt(longitude) {
  const i = Math.floor((((longitude % 360) + 360) % 360) / 30);
  return SIGNS[i];
}

// <svg class="glyph"><use href="…#id"/></svg>. Com label, o glifo tem
// role="img" e aria-label; sem label, é decorativo (aria-hidden).
// Id fora do sprite vira o glifo genérico "lot".
export function glyph(id, label) {
  if (!SPRITE_IDS.has(id)) id = "lot";
  const svg = document.createElementNS(SVG_NS, "svg");
  svg.setAttribute("class", `glyph${PLANET_COLORS[id] ? ` planet-${PLANET_COLORS[id]} body-${id}` : ""}`);
  if (label) {
    svg.setAttribute("role", "img");
    svg.setAttribute("aria-label", label);
  } else {
    svg.setAttribute("aria-hidden", "true");
  }
  const use = document.createElementNS(SVG_NS, "use");
  use.setAttribute("href", `${SPRITE_URL}#${id}`);
  svg.append(use);
  return svg;
}

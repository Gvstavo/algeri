// <astro-wheel>: a roda do mapa em SVG. Recebe o Chart da API (docs/api.md)
// pela propriedade `chart`. Camadas, de fora para dentro: zodíaco → graus e
// decanos → cúspides → planetas (com anti-colisão) → nodos e partes →
// estrelas fixas → aspectos no centro. Só createElementNS/textContent.

import { SIGNS, PLANETS, glyphFor, formatLon, SPRITE_URL, PLANET_COLORS } from "../glyphs.js";
import { norm, polar, spread } from "../wheel/geometry.js";
import { antiscia, contraAntiscia } from "../wheel/reflections.js";

const NS = "http://www.w3.org/2000/svg";
const SIZE = 600;
const C = SIZE / 2;
const R = {
  outer: 292, zodiacIn: 248, glyphSign: 282,
  degreeIn: 234, star: 240,
  planet: 204, planetDeg: 180, planetTick: 234,
  houseNum: 112, aspect: 96,
};
const MIN_SEP = 9; // espaço para as áreas de interação dos corpos

// Limites do domínio (docs/api.md): o excedente indica resposta corrompida.
const MAX = { planets: 7, parts: 7, aspects: 64, stars: 64, conjunctions: 256 };

const finite = (x) => typeof x === "number" && Number.isFinite(x);
const list = (x, max) => Array.isArray(x) && x.length <= max;

// Confere a forma do Chart antes de desenhar (nada de roda pela metade).
function isValidChart(c) {
  return (
    c && c.angles && finite(c.angles.asc) && finite(c.angles.mc) &&
    Array.isArray(c.cusps) && c.cusps.length === 12 && c.cusps.every(finite) &&
    list(c.planets, MAX.planets) && c.planets.every((p) => typeof p.id === "string" && finite(p.longitude)) &&
    c.nodes && c.nodes.north && c.nodes.south && finite(c.nodes.north.longitude) && finite(c.nodes.south.longitude) &&
    list(c.parts, MAX.parts) && c.parts.every((p) => typeof p.id === "string" && finite(p.longitude)) &&
    list(c.aspects, MAX.aspects) && c.aspects.every((a) => finite(a.orb)) &&
    list(c.fixed_stars, MAX.stars) && c.fixed_stars.every((s) => typeof s.name === "string" && finite(s.longitude)) &&
    list(c.star_conjunctions, MAX.conjunctions)
  );
}

const HARMONIC = new Set(["trine", "sextile"]);
const TENSE = new Set(["square", "opposition"]);

const STYLE = `
:host { display: block; max-width: 100%; color: var(--color-text); }
svg { width: 100%; height: auto; display: block; font-family: var(--font-data); }
.ring { fill: none; stroke: var(--color-border); stroke-width: 1; }
.sector { stroke: none; }
.sector.fire { fill: var(--color-fire); }
.sector.earth { fill: var(--color-earth); }
.sector.air { fill: var(--color-air); }
.sector.water { fill: var(--color-water); }
.sector { fill-opacity: var(--element-sector-opacity, 0.18); }
.sign { stroke-width: 1.6; }
.ruler { color: var(--color-text); }
.fire { color: var(--color-fire); } .earth { color: var(--color-earth); }
.air { color: var(--color-air); } .water { color: var(--color-water); }
.tick { stroke: var(--color-text-muted); stroke-width: 0.6; }
.tick.decan { stroke-width: 1.2; }
.cusp { stroke: var(--color-text-muted); stroke-width: 0.8; }
.angle { stroke: var(--color-accent); stroke-width: 2; }
.angle-label { fill: var(--color-accent-strong); font-size: 13px; font-weight: 600; }
.angle-control { cursor: pointer; }
.angle-control:focus { outline: none; }
.angle-hit { fill: transparent; pointer-events: all; }
.angle-control:hover .angle-hit, .angle-control:focus .angle-hit, .angle-control.selected .angle-hit { fill: var(--color-accent); fill-opacity: .15; stroke: var(--color-accent); stroke-width: 1; }
.house-num { fill: var(--color-text-muted); font-size: 11px; }
.g { fill: none; stroke: currentColor; stroke-width: 1.5; stroke-linecap: round; stroke-linejoin: round; }
.planet { color: var(--color-text); cursor: pointer; }
.planet-red { color: var(--color-fire); }
.planet-blue { color: var(--color-water); }
.planet-green { color: var(--color-earth); }
.planet-black { color: #000; }
.planet-black > .g { filter: drop-shadow(0 0 2px #fff) drop-shadow(0 0 1px #fff); }
.reflection { cursor: pointer; }
.reflection > .g { opacity: .48; }
.reflection-label { fill: var(--color-text); font-size: 9px; font-weight: 600; pointer-events: none; }
.reflection:hover .planet-marker, .reflection:focus .planet-marker, .reflection.selected .planet-marker { visibility: visible; }
.reflection:focus { outline: none; }
.point { cursor: pointer; }
.planet-hit { fill: transparent; stroke: none; pointer-events: all; }
.planet-marker { visibility: hidden; fill: none; stroke: var(--color-accent); stroke-width: 1.4; pointer-events: none; }
.planet:hover .planet-marker, .planet:focus-visible .planet-marker, .planet.selected .planet-marker,
.point:hover .planet-marker, .point:focus .planet-marker, .point.selected .planet-marker { visibility: visible; }
.planet:focus, .point:focus { outline: none; }
:host([hide-houses]) .houses, :host([hide-aspects]) .aspects, :host([hide-stars]) .stars, :host([hide-points]) .point, :host([hide-points]) .point-label, :host([hide-points]) .point-leader { display: none; }
.stars { pointer-events: visiblePainted; }
.star-mark:focus, .star-mark.selected { outline: none; stroke: var(--color-accent); stroke-width: 2; }
.star-mark { fill: var(--color-text); stroke: none; }
.star-mark.conjunction { fill: var(--color-accent); }
.point { color: var(--color-accent); }
.deg { fill: var(--color-text-muted); font-size: 10px; font-variant-numeric: tabular-nums; }
.leader { stroke: var(--color-text-muted); stroke-width: 0.6; }
.star-mark { color: var(--color-accent-strong); }
.aspect { stroke-width: 1.2; fill: none; }
.aspect.harmonic { stroke: var(--color-water); }
.aspect.tense { stroke: var(--color-fire); }
.aspect.separating { stroke-dasharray: 4 3; }
.aspect-control { cursor: pointer; outline: none; }
.aspect-hit { stroke: transparent; stroke-width: 10; pointer-events: stroke; }
.aspect-control:hover .aspect, .aspect-control:focus-visible .aspect, .aspect-control.selected .aspect { stroke-width: 3; }
.error { color: var(--color-danger); font-family: var(--font-data); }
`;

function el(name, attrs = {}, parent) {
  const n = document.createElementNS(NS, name);
  for (const [k, v] of Object.entries(attrs)) n.setAttribute(k, String(v));
  if (parent) parent.append(n);
  return n;
}

function title(parent, text) {
  el("title", {}, parent).textContent = text;
}

function glyphAt(parent, id, x, y, size, cls) {
  const g = el("g", { class: cls }, parent);
  el("use", {
    href: `${SPRITE_URL}#${id}`, class: "g",
    x: x - size / 2, y: y - size / 2, width: size, height: size,
  }, g);
  return g;
}

function sectorPath(r1, r2, lonA, lonB, asc) {
  const [x1, y1] = polar(C, C, r2, lonA, asc);
  const [x2, y2] = polar(C, C, r2, lonB, asc);
  const [x3, y3] = polar(C, C, r1, lonB, asc);
  const [x4, y4] = polar(C, C, r1, lonA, asc);
  // Anti-horário na tela = sweep 0 no SVG.
  return `M${x1} ${y1}A${r2} ${r2} 0 0 0 ${x2} ${y2}L${x3} ${y3}A${r1} ${r1} 0 0 1 ${x4} ${y4}Z`;
}

const fmtDeg = (lon) => formatLon(lon).text;

class AstroWheel extends HTMLElement {
  #chart = null;
  #reflections = { antiscia: false, contra: false };
  #baseSheet;

  constructor() {
    super();
    const root = this.attachShadow({ mode: "open" });
    const sheet = new CSSStyleSheet();
    sheet.replaceSync(STYLE); // folha construída: compatível com CSP sem inline
    this.#baseSheet = sheet;
    root.adoptedStyleSheets = [sheet];
  }

  set colors(value) {
    const rules = [];
    const hex = (v) => typeof v === "string" && /^#[0-9a-f]{6}$/i.test(v);
    for (const id of Object.keys(PLANET_COLORS)) {
      const color = value?.planets?.[id];
      if (hex(color)) rules.push(`.body-${id} { color: ${color}; }`);
    }
    for (const sign of SIGNS) {
      const color = value?.mode === "signs" ? value?.signs?.[sign.id] : value?.elements?.[sign.element];
      if (hex(color)) rules.push(`.sector.sign-${sign.id} { fill: ${color}; } .sign.sign-${sign.id} { color: ${color}; }`);
    }
    const sheet = new CSSStyleSheet();
    sheet.replaceSync(rules.join("\n"));
    this.shadowRoot.adoptedStyleSheets = [this.#baseSheet, sheet];
  }

  set chart(value) {
    this.#chart = value;
    this.#render();
  }

  set reflections(value) {
    this.#reflections = { antiscia: !!value?.antiscia, contra: !!value?.contra };
    if (this.#chart) this.#render();
  }

  get chart() {
    return this.#chart;
  }

  #render() {
    const root = this.shadowRoot;
    const chart = this.#chart;
    if (!chart) {
      root.replaceChildren();
      return;
    }
    if (!isValidChart(chart)) {
      const p = document.createElement("p");
      p.className = "error";
      p.setAttribute("role", "alert");
      p.textContent = "Não foi possível desenhar a roda: dados do mapa inválidos.";
      root.replaceChildren(p);
      return;
    }
    const asc = chart.angles.asc;
    const svg = el("svg", { viewBox: `0 0 ${SIZE} ${SIZE}`, role: "group", "aria-label": "Roda do mapa astral" });
    title(svg, "Roda do mapa astral");

    this.#zodiac(svg, asc);
    this.#rulers(svg, asc);
    this.#degrees(svg, asc);
    this.#cusps(svg, chart, asc);
    const bodies = this.#bodies(svg, chart, asc);
    this.#reflectedBodies(svg, chart, asc);
    this.#stars(svg, chart, asc);
    this.#aspects(svg, chart, asc, bodies);
    // Mantém os controles dos ângulos acima das linhas e dos demais anéis.
    const angles = el("g", { class: "houses angle-controls" }, svg);
    svg.querySelectorAll(".angle-control").forEach((control) => angles.append(control));
    root.replaceChildren(svg); // anexa só o desenho completo
  }

  #zodiac(svg, asc) {
    const g = el("g", { class: "zodiac" }, svg);
    SIGNS.forEach((s, i) => {
      const a = i * 30;
      el("path", { class: `sector ${s.element} sign-${s.id}`, d: sectorPath(R.zodiacIn, R.outer, a, a + 30, asc) }, g);
      const [x, y] = polar(C, C, R.glyphSign, a + 15, asc);
      const sg = glyphAt(g, s.id, x, y, 17, `sign ${s.element} sign-${s.id}`);
      title(sg, s.name);
    });
    for (const r of [R.outer, R.zodiacIn, R.degreeIn, R.aspect]) {
      el("circle", { class: "ring", cx: C, cy: C, r }, g);
    }
    for (let a = 0; a < 360; a += 30) {
      const [x1, y1] = polar(C, C, R.zodiacIn, a, asc);
      const [x2, y2] = polar(C, C, R.outer, a, asc);
      el("line", { class: "ring", x1, y1, x2, y2 }, g);
    }
  }

  #rulers(svg, asc) {
    const g = el("g", { class: "rulers" }, svg);
    // Limites exclusivos dos termos egípcios, conforme dignity_tables.c.
    const terms = [
      [["jupiter",6],["venus",12],["mercury",20],["mars",25],["saturn",30]],
      [["venus",8],["mercury",14],["jupiter",22],["saturn",27],["mars",30]],
      [["mercury",6],["jupiter",12],["venus",17],["mars",24],["saturn",30]],
      [["mars",7],["venus",13],["mercury",19],["jupiter",26],["saturn",30]],
      [["jupiter",6],["venus",11],["saturn",18],["mercury",24],["mars",30]],
      [["mercury",7],["venus",17],["jupiter",21],["mars",28],["saturn",30]],
      [["saturn",6],["mercury",14],["jupiter",21],["venus",28],["mars",30]],
      [["mars",7],["venus",11],["mercury",19],["jupiter",24],["saturn",30]],
      [["jupiter",12],["venus",17],["mercury",21],["saturn",26],["mars",30]],
      [["mercury",7],["jupiter",14],["venus",22],["saturn",26],["mars",30]],
      [["mercury",7],["venus",13],["jupiter",20],["mars",25],["saturn",30]],
      [["venus",12],["jupiter",16],["mercury",19],["mars",28],["saturn",30]],
    ];
    const domicile = ["mars", "venus", "mercury", "moon", "sun", "mercury", "venus", "mars", "jupiter", "saturn", "saturn", "jupiter"];
    for (const r of [260, 272]) el("circle", { class: "ring", cx: C, cy: C, r }, g);
    function divider(lon, inner, outer) {
      const [x1, y1] = polar(C, C, inner, lon, asc);
      const [x2, y2] = polar(C, C, outer, lon, asc);
      el("line", { class: "ring", x1, y1, x2, y2 }, g);
    }
    function ruler(sign, start, end, radius, id, label) {
      const [x, y] = polar(C, C, radius, sign * 30 + (start + end) / 2, asc);
      const mark = glyphAt(g, id, x, y, 9, "ruler");
      title(mark, `${label}: ${PLANETS[id]} · ${SIGNS[sign].name} ${start}°–${end}°`);
    }
    for (let sign = 0; sign < 12; sign++) {
      let start = 0;
      for (const [id, end] of terms[sign]) {
        divider(sign * 30 + start, 260, 272);
        ruler(sign, start, end, 266, id, "Termo");
        start = end;
      }
      for (let part = 0; part < 3; part++) {
        divider(sign * 30 + part * 10, R.zodiacIn, 260);
        ruler(sign, part * 10, (part + 1) * 10, 254, domicile[(sign + 4 * part) % 12], "Decano");
      }
    }
  }

  #degrees(svg, asc) {
    const g = el("g", { class: "degrees", "aria-hidden": "true" }, svg);
    for (let a = 0; a < 360; a++) {
      const decan = a % 10 === 0;
      const len = decan ? 10 : a % 5 === 0 ? 6 : 3;
      const [x1, y1] = polar(C, C, R.zodiacIn, a, asc);
      const [x2, y2] = polar(C, C, R.zodiacIn - len, a, asc);
      el("line", { class: decan ? "tick decan" : "tick", x1, y1, x2, y2 }, g);
    }
  }

  #cusps(svg, chart, asc) {
    const g = el("g", { class: "houses" }, svg);
    const cusps = chart.cusps;
    cusps.forEach((lon, i) => {
      // Cúspides 1 e 7 são o eixo ASC/DSC; os eixos vêm de chart.angles
      // (nas Casas Iguais a cúspide 10 não é o MC).
      if (i !== 0 && i !== 6) {
        const [x1, y1] = polar(C, C, R.aspect, lon, asc);
        const [x2, y2] = polar(C, C, R.degreeIn, lon, asc);
        el("line", { class: "cusp", x1, y1, x2, y2 }, g);
      }
      const next = cusps[(i + 1) % 12];
      const mid = lon + norm(next - lon) / 2;
      const [tx, ty] = polar(C, C, R.houseNum, mid, asc);
      const t = el("text", { class: "house-num", x: tx, y: ty, "text-anchor": "middle", "dominant-baseline": "central" }, g);
      t.textContent = String(i + 1);
    });
    // Os quatro ângulos: nome, grau exato e signo, junto da cúspide.
    const { asc: a, mc } = chart.angles;
    const axes = [[a, "ASC"], [norm(a + 180), "DSC"], [mc, "MC"], [norm(mc + 180), "IC"]];
    // Rótulos com anti-colisão (em latitudes altas o MC fica perto do ASC).
    const labelAt = spread(axes.map(([lon]) => lon - 5), 18);
    for (const [k, [lon, label]] of axes.entries()) {
      const [ax1, ay1] = polar(C, C, R.aspect, lon, asc);
      const [ax2, ay2] = polar(C, C, R.outer + 6, lon, asc);
      el("line", { class: "angle", x1: ax1, y1: ay1, x2: ax2, y2: ay2 }, g);
      const [x, y] = polar(C, C, R.houseNum + 24, labelAt[k], asc);
      const control = el("g", { class: "angle-control", tabindex: 0, role: "button" }, g);
      el("rect", { class: "angle-hit", x: x - 27, y: y - 20, width: 54, height: 38, rx: 4 }, control);
      const t = el("text", { class: "angle-label", x, y: y - 7, "text-anchor": "middle", "dominant-baseline": "central" }, control);
      t.textContent = label;
      const { sign, text } = formatLon(lon);
      const d = el("text", { class: "deg", x: x - 5, y: y + 8, "text-anchor": "middle", "dominant-baseline": "central" }, control);
      d.textContent = text;
      glyphAt(control, sign.id, x + 22, y + 8, 11, `sign ${sign.element} sign-${sign.id}`);
      const description = `${label} ${text} ${sign.name}`;
      control.setAttribute("aria-label", description);
      title(control, description);
      const select = () => {
        const deselect = control.classList.contains("selected");
        svg.querySelectorAll(".selected").forEach((node) => node.classList.remove("selected"));
        if (deselect) {
          this.dispatchEvent(new CustomEvent("body-select", { detail: null, bubbles: true, composed: true }));
          return;
        }
        control.classList.add("selected");
        this.dispatchEvent(new CustomEvent("body-select", { detail: { kind: "angle", id: label.toLowerCase() }, bubbles: true, composed: true }));
      };
      control.addEventListener("click", select);
      control.addEventListener("keydown", (event) => {
        if (event.key === "Enter" || event.key === " ") { event.preventDefault(); select(); }
      });
    }
  }

  // Planetas, nodos e partes no mesmo anel, com anti-colisão.
  #bodies(svg, chart, asc) {
    const items = [
      ...chart.planets.map((p) => ({ id: p.id, lon: p.longitude, retro: p.retrograde, cls: "planet" })),
      { id: "north_node", lon: chart.nodes.north.longitude, retro: false, cls: "point" },
      { id: "south_node", lon: chart.nodes.south.longitude, retro: false, cls: "point" },
      ...chart.parts.map((p) => ({ id: p.id, lon: p.longitude, retro: false, cls: "point" })),
    ];
    const shown = spread(items.map((i) => i.lon), MIN_SEP);
    const g = el("g", { class: "bodies" }, svg);
    items.forEach((it, k) => {
      const info = glyphFor(it.id) ?? { glyph: "lot", name: it.id };
      const [tx1, ty1] = polar(C, C, R.planetTick, it.lon, asc);
      const [tx2, ty2] = polar(C, C, R.planetTick - 6, it.lon, asc);
      el("line", { class: it.cls === "point" ? "leader point-leader" : "leader", x1: tx1, y1: ty1, x2: tx2, y2: ty2 }, g);
      const [lx, ly] = polar(C, C, R.planet + 13, shown[k], asc);
      el("line", { class: it.cls === "point" ? "leader point-leader" : "leader", x1: tx2, y1: ty2, x2: lx, y2: ly }, g);
      const [x, y] = polar(C, C, R.planet, shown[k], asc);
      const bg = glyphAt(g, info.glyph, x, y, it.cls === "planet" ? 22 : 17,
        it.cls === "planet" && PLANET_COLORS[it.id] ? `${it.cls} planet-${PLANET_COLORS[it.id]} body-${it.id}` : it.cls);
      const label = `${info.name} ${fmtDeg(it.lon)}${it.retro ? " retrógrado" : ""}`;
      title(bg, label);
      {
        const hit = el("circle", { class: "planet-hit", cx: x, cy: y, r: 15 });
        bg.prepend(hit);
        const marker = el("g", { class: "planet-marker", "aria-hidden": "true" }, bg);
        el("circle", { cx: x, cy: y, r: 15 }, marker);
        el("circle", { cx: x, cy: y, r: 19 }, marker);
        for (const [x1, y1, x2, y2] of [
          [x - 30, y, x - 23, y], [x + 23, y, x + 30, y],
          [x, y - 30, x, y - 23], [x, y + 23, x, y + 30],
        ]) el("line", { x1, y1, x2, y2 }, marker);
        bg.setAttribute("tabindex", "0");
        bg.setAttribute("role", "button");
        bg.setAttribute("aria-label", label);
        const select = () => {
          const deselect = it.cls === "planet" && bg.classList.contains("selected");
          svg.querySelectorAll(".selected").forEach((node) => node.classList.remove("selected"));
          if (deselect) {
            this.dispatchEvent(new CustomEvent("body-select", { detail: null, bubbles: true, composed: true }));
            return;
          }
          bg.classList.add("selected");
          this.dispatchEvent(new CustomEvent("body-select", { detail: { kind: it.cls, id: it.id }, bubbles: true, composed: true }));
        };
        bg.addEventListener("click", select);
        bg.addEventListener("keydown", (event) => {
          if (event.key === "Enter" || event.key === " ") { event.preventDefault(); select(); }
        });
      }
      const [dx, dy] = polar(C, C, R.planetDeg, shown[k], asc);
      const t = el("text", { class: it.cls === "point" ? "deg point-label" : "deg", x: dx, y: dy, "text-anchor": "middle", "dominant-baseline": "central" }, g);
      t.textContent = fmtDeg(it.lon) + (it.retro ? " R" : "");
    });
    return new Map(items.map((it) => [it.id, it.lon]));
  }

  // Posições refletidas são apenas uma camada visual, sem alterar os aspectos.
  #reflectedBodies(svg, chart, asc) {
    const items = chart.planets.flatMap((p) => [
      ...(this.#reflections.antiscia ? [{ id: p.id, kind: "antiscia", lon: antiscia(p.longitude) }] : []),
      ...(this.#reflections.contra ? [{ id: p.id, kind: "contra", lon: contraAntiscia(p.longitude) }] : []),
    ]);
    if (!items.length) return;
    const shown = spread(items.map((item) => item.lon), MIN_SEP);
    const layer = el("g", { class: "reflections" }, svg);
    items.forEach((item, i) => {
      const [x, y] = polar(C, C, 153, shown[i], asc);
      const name = `${glyphFor(item.id)?.name ?? item.id} · ${item.kind === "contra" ? "contra-antíscia" : "antíscia"} ${fmtDeg(item.lon)}`;
      const group = glyphAt(layer, item.id, x, y, 19, `reflection planet-${PLANET_COLORS[item.id] ?? ""} body-${item.id}`);
      group.prepend(el("circle", { class: "planet-hit", cx: x, cy: y, r: 13 }));
      const marker = el("g", { class: "planet-marker", "aria-hidden": "true" }, group);
      el("circle", { cx: x, cy: y, r: 14 }, marker);
      if (item.kind === "contra") {
        el("text", { class: "reflection-label", x: x + 9, y: y + 11 }, group).textContent = "C";
      }
      title(group, name);
      group.setAttribute("tabindex", "0");
      group.setAttribute("role", "button");
      group.setAttribute("aria-label", name);
      const select = () => {
        svg.querySelectorAll(".selected").forEach((node) => node.classList.remove("selected"));
        group.classList.add("selected");
        this.dispatchEvent(new CustomEvent("body-select", { detail: { kind: item.kind, id: item.id }, bubbles: true, composed: true }));
      };
      group.addEventListener("click", select);
      group.addEventListener("keydown", (event) => {
        if (event.key === "Enter" || event.key === " ") { event.preventDefault(); select(); }
      });
    });
  }

  // Estrelas ficam no anel externo, separadas dos glifos planetários.
  #stars(svg, chart, asc) {
    const g = el("g", { class: "stars" }, svg);
    const names = new Set(chart.star_conjunctions.map((c) => c.star));
    for (const s of chart.fixed_stars) {
      const [x, y] = polar(C, C, R.star, s.longitude, asc);
      const radius = names.has(s.name) ? 2.6 : 1.6;
      const points = Array.from({ length: 16 }, (_, i) => {
        const angle = i * Math.PI / 8 - Math.PI / 2;
        const r = i % 2 ? radius * 0.4 : radius;
        return `${x + r * Math.cos(angle)},${y + r * Math.sin(angle)}`;
      }).join(" ");
      const sg = el("polygon", { class: names.has(s.name) ? "star-mark conjunction" : "star-mark", points }, g);
      const label = `${s.name} ${fmtDeg(s.longitude)} ${formatLon(s.longitude).sign.name}${names.has(s.name) ? ", em conjunção" : ""}`;
      sg.setAttribute("tabindex", "0");
      sg.setAttribute("role", "button");
      sg.setAttribute("aria-label", label);
      title(sg, label);
      const select = () => {
        svg.querySelectorAll(".selected").forEach((node) => node.classList.remove("selected"));
        sg.classList.add("selected");
        this.dispatchEvent(new CustomEvent("body-select", { detail: { kind: "star", id: s.name }, bubbles: true, composed: true }));
      };
      sg.addEventListener("click", select);
      sg.addEventListener("keydown", (event) => {
        if (event.key === "Enter" || event.key === " ") { event.preventDefault(); select(); }
      });
    }
  }

  #aspects(svg, chart, asc, lons) {
    const g = el("g", { class: "aspects" }, svg);
    for (const a of chart.aspects) {
      if (!HARMONIC.has(a.type) && !TENSE.has(a.type)) continue; // conjunção: sem linha
      if (!lons.has(a.first) || !lons.has(a.second)) continue;
      const [x1, y1] = polar(C, C, R.aspect, lons.get(a.first), asc);
      const [x2, y2] = polar(C, C, R.aspect, lons.get(a.second), asc);
      const cls = `aspect ${HARMONIC.has(a.type) ? "harmonic" : "tense"} ${a.applying ? "applying" : "separating"}`;
      const first = glyphFor(a.first)?.name ?? a.first;
      const second = glyphFor(a.second)?.name ?? a.second;
      const type = glyphFor(a.type)?.name ?? a.type;
      const description = `${first} ${type} ${second}, orbe ${a.orb.toFixed(1)}°, ${a.applying ? "aplicativo" : "separativo"}`;
      const control = el("g", { class: "aspect-control", tabindex: 0, role: "button", "aria-label": description }, g);
      el("line", { class: cls, x1, y1, x2, y2 }, control);
      el("line", { class: "aspect-hit", x1, y1, x2, y2, "aria-hidden": "true" }, control);
      title(control, description);
      const select = () => {
        const deselect = control.classList.contains("selected");
        svg.querySelectorAll(".selected").forEach((node) => node.classList.remove("selected"));
        if (!deselect) control.classList.add("selected");
        this.dispatchEvent(new CustomEvent("body-select", {
          detail: deselect ? null : { kind: "aspect", aspect: a }, bubbles: true, composed: true,
        }));
      };
      control.addEventListener("click", select);
      control.addEventListener("keydown", (event) => {
        if (event.key === "Enter" || event.key === " ") { event.preventDefault(); select(); }
      });
    }
  }
}

customElements.define("astro-wheel", AstroWheel);

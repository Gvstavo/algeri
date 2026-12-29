// Exportação da roda (<astro-wheel>) em SVG, PNG e PDF, no próprio navegador.
// O SVG sai autossuficiente: estilos com as cores do tema já resolvidas e os
// glifos do sprite copiados para <defs> (um SVG usado como imagem não carrega
// recursos externos). Fontes: as do sistema (web fonts não entram).
import { SPRITE_URL } from "../glyphs.js";
import { buildPdf } from "./pdf.js";
import { chartReport } from "./report.js";
import { cycleText } from "./dispositor-cycle.js";
import { nameOf } from "../tables/format.js";

const NS = "http://www.w3.org/2000/svg";
const SIZE = 600;

// Cores do tema pedido (ou do atual): lidas de um elemento com data-theme.
function themeReader(theme) {
  const probe = document.createElement("div");
  if (theme) probe.dataset.theme = theme;
  probe.hidden = true;
  document.body.append(probe);
  const cs = getComputedStyle(probe);
  const read = (name) => cs.getPropertyValue(name).trim();
  return { read, done: () => probe.remove() };
}

// var(--x) e var(--x, fallback), repetido para vars aninhadas. Limite: o
// fallback não pode ter parênteses (ex.: rgb(...)); o que sobrar sem
// resolver é avisado no console.
export function resolveVars(css, read) {
  for (let i = 0; i < 4 && css.includes("var("); i++) {
    css = css.replace(/var\((--[\w-]+)(?:,\s*([^()]*))?\)/g, (_, n, fb) => read(n) || (fb ?? "").trim());
  }
  if (css.includes("var(")) console.warn("exportação: var() sem resolver no estilo da roda");
  return css;
}

let sprite = null;
async function spriteDoc() {
  sprite ??= fetch(SPRITE_URL).then((r) => {
    if (!r.ok) throw new Error("Não foi possível carregar os glifos.");
    return r.text();
  }).then((t) => new DOMParser().parseFromString(t, "image/svg+xml"))
    .catch((e) => { sprite = null; throw e; }); // falha passageira não fica em cache
  return sprite;
}

// Devolve o texto do SVG autossuficiente. theme: "night" | "parchment" | null
// (o atual); background: cor do fundo (padrão: a do tema).
export async function wheelSvg(wheel, theme = null, background = null, visibleLayers = false) {
  const src = wheel.shadowRoot?.querySelector("svg");
  if (!src) throw new Error("A roda ainda não foi desenhada.");
  const svg = src.cloneNode(true);
  svg.querySelectorAll(".selected").forEach((element) => element.classList.remove("selected"));
  if (visibleLayers) {
    for (const [attr, selector] of [["hide-houses", ".houses"], ["hide-aspects", ".aspects"], ["hide-stars", ".stars"],
      ["hide-points", ".point, .point-label, .point-leader"]]) {
      if (wheel.hasAttribute(attr)) svg.querySelectorAll(selector).forEach((element) => element.remove());
    }
  }
  svg.setAttribute("xmlns", NS);
  svg.setAttribute("width", SIZE);
  svg.setAttribute("height", SIZE);
  const { read, done } = themeReader(theme);
  try {
    const rules = [...wheel.shadowRoot.adoptedStyleSheets].flatMap((s) => [...s.cssRules].map((r) => r.cssText))
      .filter((t) => !t.startsWith(":host"));
    const style = document.createElementNS(NS, "style");
    // O tamanho fixo vem depois das regras do componente (svg { width: 100% }):
    // sem tamanho intrínseco, alguns navegadores não desenham o SVG no canvas.
    style.textContent = resolveVars(`svg { color: var(--color-text); font-family: var(--font-data); }\n${rules.join("\n")}\n`
      + `svg { width: ${SIZE}px; height: ${SIZE}px; }`, read);
    const bg = document.createElementNS(NS, "rect");
    for (const [k, v] of Object.entries({ x: 0, y: 0, width: SIZE, height: SIZE, fill: background ?? (read("--color-bg") || "#fff") })) {
      bg.setAttribute(k, v);
    }
    const defs = document.createElementNS(NS, "defs");
    const doc = await spriteDoc();
    const ids = new Set();
    for (const use of svg.querySelectorAll("use")) {
      const id = (use.getAttribute("href") ?? "").split("#")[1];
      if (!id) continue;
      ids.add(id);
      use.setAttribute("href", `#${id}`);
    }
    for (const id of ids) {
      const sym = doc.getElementById(id);
      if (sym) defs.append(document.importNode(sym, true));
    }
    svg.prepend(style, defs, bg);
  } finally {
    done();
  }
  return new XMLSerializer().serializeToString(svg);
}

export async function rasterize(svgText, scale, mime, quality) {
  // A política de imagens do servidor permite data:, mas não URLs blob:.
  const url = await new Promise((ok, fail) => {
    const reader = new FileReader();
    reader.onload = () => ok(reader.result);
    reader.onerror = () => fail(new Error("Não foi possível preparar a imagem."));
    reader.readAsDataURL(new Blob([svgText], { type: "image/svg+xml;charset=utf-8" }));
  });
  const img = new Image();
  img.decoding = "sync";
  await new Promise((ok, fail) => {
    img.onload = ok;
    img.onerror = () => fail(new Error("Não foi possível gerar a imagem."));
    img.src = url;
  });
  const canvas = document.createElement("canvas");
  canvas.width = canvas.height = SIZE * scale;
  const ctx = canvas.getContext("2d");
  ctx.drawImage(img, 0, 0, canvas.width, canvas.height);
  const blob = await new Promise((ok) => canvas.toBlob(ok, mime, quality));
  if (!blob) throw new Error("Não foi possível gerar a imagem.");
  return { blob, width: canvas.width, height: canvas.height };
}

export async function wheelSvgBlob(wheel) {
  return new Blob([await wheelSvg(wheel)], { type: "image/svg+xml" });
}

export async function wheelPngBlob(wheel, scale = 3) {
  return (await rasterize(await wheelSvg(wheel, null, null, true), scale, "image/png")).blob;
}

export function pdfSections({ chart, time, birth, warnings, analysis = [], complete = true }) {
  const sections = [];
  if (complete) {
    const cycle = cycleText(chart);
    sections.push({ title: "Ciclo", lines: [cycle.chain.map(nameOf).join(" > "), cycle.status].filter(Boolean) });
  }
  sections.push(...analysis.map((item) => ({ title: item.title || "Análise", lines: item.text.split("\n") })));
  if (complete) sections.push(...chartReport({ chart, time, birth, warnings }));
  return sections;
}

// PDF em A4 com fundo branco e tema pergaminho; cores personalizadas são mantidas.
export async function wheelPdfBlob(wheel, { title, subtitle, chart, time, birth, warnings, analysis = [], complete = true }) {
  const { blob, width, height } = await rasterize(await wheelSvg(wheel, "parchment", "#ffffff", true), 3, "image/jpeg", 0.92);
  const jpeg = new Uint8Array(await blob.arrayBuffer());
  const sections = pdfSections({ chart, time, birth, warnings, analysis, complete });
  return new Blob([buildPdf({ jpeg, width, height, title, subtitle, sections })], { type: "application/pdf" });
}

// Nome de arquivo seguro a partir do título do mapa.
export function fileBase(title) {
  const s = String(title).normalize("NFD").replace(/[\u0300-\u036f]/g, "").toLowerCase()
    .replace(/[^a-z0-9]+/g, "-").replace(/^-+|-+$/g, "").slice(0, 60);
  return `algedi-${s || "mapa"}`;
}

// Testes de static/js/wheel/pdf.js e do nome de arquivo da exportação (node:test).
import { test } from "node:test";
import assert from "node:assert/strict";
import { buildPdf, pdfString } from "../../static/js/wheel/pdf.js";
import { fileBase, pdfSections, rasterize, resolveVars, wheelSvg } from "../../static/js/wheel/export.js";
import { readFileSync } from "node:fs";

test("as duas opções incluem análise; o PDF completo inclui ciclo e tabelas", () => {
  const { chart, time } = JSON.parse(readFileSync(new URL("../../static/fixtures/compute-sao-paulo-1990.json", import.meta.url)));
  const args = { chart, time, birth: { date: "1990-05-15", time: "10:30:00", place: { name: "São Paulo" } },
    analysis: [{ title: "Análise", text: "Primeiro parágrafo\nSegundo parágrafo" }] };
  const simple = pdfSections({ ...args, complete: false });
  const complete = pdfSections({ ...args, complete: true });
  assert.equal(complete[0].title, "Ciclo");
  assert.ok(complete[0].lines.length >= 1);
  assert.deepEqual(complete.slice(1, 1 + simple.length), simple);
  assert.deepEqual(simple[0].lines, ["Primeiro parágrafo", "Segundo parágrafo"]);
  assert.ok(!simple.some((section) => section.title === "Ciclo"));
  assert.ok(complete.some((section) => section.title === "Planetas e dignidades"));
});

test("pdfString escapa e codifica em WinAnsi", () => {
  assert.equal(pdfString("a(b)\\c"), "(a\\(b\\)\\\\c)");
  assert.equal(pdfString("São"), "(S\\343o)");
  assert.equal(pdfString("UTC−03:00"), "(UTC-03:00)");
  assert.equal(pdfString("♈"), "(?)");
});

test("buildPdf: estrutura e xref coerentes", () => {
  const jpeg = new Uint8Array([0xff, 0xd8, 0xff, 0xd9]);
  const pdf = buildPdf({ jpeg, width: 10, height: 10, title: "Ana", subtitle: "São Paulo" });
  const text = new TextDecoder("latin1").decode(pdf);
  assert.ok(text.startsWith("%PDF-1.4\n"));
  assert.ok(text.trimEnd().endsWith("%%EOF"));
  const startxref = Number(/startxref\n(\d+)/.exec(text)[1]);
  assert.equal(text.slice(startxref, startxref + 4), "xref");
  // Cada entrada do xref aponta para "n 0 obj".
  const entries = [...text.slice(startxref).matchAll(/^(\d{10}) 00000 n $/gm)].map((m) => Number(m[1]));
  assert.equal(entries.length, 6);
  entries.forEach((off, i) => assert.equal(text.slice(off, off + `${i + 1} 0 obj`.length), `${i + 1} 0 obj`));
  assert.match(text, /\/Length 4 >>\nstream\n/);
  const content = /<< \/Length (\d+) >>\nstream\n([\s\S]*?)\nendstream/.exec(text);
  assert.equal(Number(content[1]), content[2].length); // conteúdo só ASCII
  for (const line of text.slice(startxref).split("\n").slice(2, 9)) assert.equal(line.length + 1, 20);
  assert.match(text, /\(S\\343o Paulo\) Tj/);
});

test("fileBase", () => {
  assert.equal(fileBase("Ana Lúcia — 1990"), "algedi-ana-lucia-1990");
  assert.equal(fileBase("***"), "algedi-mapa");
});

test("buildPdf corta texto longo", () => {
  const pdf = buildPdf({ jpeg: new Uint8Array([0xff, 0xd9]), width: 1, height: 1, title: "x".repeat(300) });
  const text = new TextDecoder("latin1").decode(pdf);
  assert.match(text, /\(x+\.\.\.\) Tj/);
});

test("buildPdf pagina o relatório sem perder linhas", () => {
  const lines = Array.from({ length: 120 }, (_, i) => `Registro ${i + 1}`);
  const pdf = buildPdf({ jpeg: new Uint8Array([0xff, 0xd9]), width: 1, height: 1,
    title: "Mapa", sections: [{ title: "Aspectos", lines }] });
  const text = new TextDecoder("latin1").decode(pdf);
  const count = Number(/\/Type \/Pages \/Kids \[[^\]]+\] \/Count (\d+)/.exec(text)[1]);
  assert.ok(count > 2);
  assert.match(text, /\(Aspectos\) Tj/);
  for (const line of lines) assert.ok(text.includes(`(${line}) Tj`));
  const startxref = Number(/startxref\n(\d+)/.exec(text)[1]);
  const entries = [...text.slice(startxref).matchAll(/^(\d{10}) 00000 n $/gm)].map((m) => Number(m[1]));
  entries.forEach((offset, i) => assert.equal(text.slice(offset, offset + `${i + 1} 0 obj`.length), `${i + 1} 0 obj`));
});

test("resolveVars", () => {
  const vars = { "--a": "#111", "--b": "var(--a)" };
  const read = (n) => vars[n] ?? "";
  assert.equal(resolveVars("fill: var(--a);", read), "fill: #111;");
  assert.equal(resolveVars("o: var(--x, 0.18);", read), "o: 0.18;");
});

test("SVG usado por PNG e PDF preserva a folha de cores personalizadas", async () => {
  const original = { document: globalThis.document, getComputedStyle: globalThis.getComputedStyle,
    DOMParser: globalThis.DOMParser, XMLSerializer: globalThis.XMLSerializer, fetch: globalThis.fetch };
  const wheel = {
    hasAttribute: () => false,
    shadowRoot: {
      querySelector: () => ({ cloneNode: () => ({
        querySelectorAll: () => [], setAttribute() {}, prepend(...nodes) { this.nodes = nodes; },
      }) }),
      adoptedStyleSheets: [
        { cssRules: [{ cssText: ".sector.fire { fill: var(--color-fire); }" }] },
        { cssRules: [{ cssText: ".sector.sign-aries { fill: #123456; }" },
          { cssText: ".body-sun { color: #abcdef; }" }] },
      ],
    },
  };
  globalThis.document = {
    body: { append() {} },
    createElement: () => ({ dataset: {}, remove() {} }),
    createElementNS: () => ({ setAttribute() {}, textContent: "" }),
  };
  globalThis.getComputedStyle = (probe) => ({ getPropertyValue: () => probe.dataset.theme === "parchment" ? "#a8332e" : "#e06a5f" });
  globalThis.fetch = async () => ({ ok: true, text: async () => "<svg/>" });
  globalThis.DOMParser = class { parseFromString() { return { getElementById: () => null }; } };
  globalThis.XMLSerializer = class { serializeToString(svg) { return svg.nodes[0].textContent; } };
  try {
    for (const theme of [null, "parchment"]) {
      const svg = await wheelSvg(wheel, theme, null, true);
      assert.match(svg, /\.sector\.sign-aries\s*\{\s*fill:\s*#123456/);
      assert.match(svg, /\.body-sun\s*\{\s*color:\s*#abcdef/);
      assert.ok(svg.indexOf("#123456") > svg.indexOf(".sector.fire"));
    }
  } finally {
    Object.assign(globalThis, original);
  }
});

test("rasterização carrega a imagem com URL data permitida pela política do servidor", async () => {
  const original = { FileReader: globalThis.FileReader, Image: globalThis.Image, document: globalThis.document };
  let source;
  globalThis.FileReader = class {
    readAsDataURL(blob) {
      assert.match(blob.type, /^image\/svg\+xml/);
      this.result = "data:image/svg+xml;base64,PHN2Zy8+";
      this.onload();
    }
  };
  globalThis.Image = class {
    set src(value) { source = value; this.onload(); }
  };
  globalThis.document = { createElement: () => ({
    getContext: () => ({ drawImage() {} }),
    toBlob: (callback, mime) => callback(new Blob(["imagem"], { type: mime })),
  }) };
  try {
    for (const mime of ["image/png", "image/jpeg"]) {
      const result = await rasterize("<svg/>", 3, mime);
      assert.match(source, /^data:image\/svg\+xml/);
      assert.equal(result.blob.type, mime);
      assert.equal(result.width, 1800);
    }
  } finally {
    Object.assign(globalThis, original);
  }
});

test("buildPdf pagina tabelas, repete cabeçalhos e preserva células longas", () => {
  const rows = Array.from({ length: 90 }, (_, i) => [`Planeta ${i + 1}`, `Registro ${i + 1}`]);
  rows[0][1] = "Conteúdo longo que deve continuar em outra linha sem perder informação";
  const pdf = buildPdf({ jpeg: new Uint8Array([0xff, 0xd9]), width: 1, height: 1,
    sections: [{ title: "Dados", columns: ["Corpo", "Descrição"], widths: [0.7, 0.3], rows }] });
  const text = new TextDecoder("latin1").decode(pdf);
  assert.ok((text.match(/\(Corpo\) Tj/g) ?? []).length > 1);
  assert.ok(text.includes(pdfString("Dados (continuação)")));
  assert.match(text, /\(Planeta 90\) Tj/);
  assert.ok(text.includes("informa\\347\\343o"));
});

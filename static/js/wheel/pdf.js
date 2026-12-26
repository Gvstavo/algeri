// PDF mínimo (uma página A4) com uma imagem JPEG e duas linhas de texto em
// Helvetica. Sem dependências e sem DOM: testável com node --test.

const enc = new TextEncoder();

// Texto → string literal de PDF em WinAnsi (Latin-1). Fora do Latin-1 vira
// equivalente ASCII ou "?"; ( ) \ e não-ASCII viram escapes octais.
export function pdfString(text) {
  const map = { "−": "-", "–": "-", "—": "-", "·": "·", "′": "'", "″": '"' };
  let out = "(";
  for (const ch of String(text)) {
    const c = (map[ch] ?? ch).codePointAt(0);
    if (c === 0x28 || c === 0x29 || c === 0x5c) out += "\\" + String.fromCharCode(c);
    else if (c >= 0x20 && c < 0x7f) out += String.fromCharCode(c);
    else if (c >= 0xa0 && c <= 0xff) out += "\\" + c.toString(8).padStart(3, "0");
    else out += "?";
  }
  return out + ")";
}

// jpeg: Uint8Array (DCT); width/height em pixels. Devolve Uint8Array do PDF.
// Corta o texto com reticências para caber na largura (Helvetica: ~0,5 em por caractere).
function fit(text, size, width) {
  const max = Math.floor(width / (size * 0.5));
  const chars = [...String(text)];
  return chars.length <= max ? String(text) : `${chars.slice(0, max - 3).join("")}...`;
}

export function buildPdf({ jpeg, width, height, title = "", subtitle = "", sections = [] }) {
  const W = 595.28, H = 841.89, M = 48;
  const side = W - 2 * M;
  const imgH = side * (height / width);
  const content = [
    `q ${side.toFixed(2)} 0 0 ${imgH.toFixed(2)} ${M} ${(H - 120 - imgH).toFixed(2)} cm /Im0 Do Q`,
    `BT /F1 18 Tf ${M} ${H - 70} Td ${pdfString(fit(title, 18, side))} Tj ET`,
    `BT /F1 10 Tf ${M} ${H - 90} Td ${pdfString(fit(subtitle, 10, side))} Tj ET`,
  ].join("\n");
  const pages = [];
  let lines = [];
  let y = H - M;
  const newPage = () => { if (lines.length) pages.push(lines.join("\n")); lines = []; y = H - M; };
  const write = (text, size, indent = 0) => {
    if (y < M + 18) newPage();
    lines.push(`BT /F1 ${size} Tf ${M + indent} ${y.toFixed(2)} Td ${pdfString(text)} Tj ET`);
    y -= size + 5;
  };
  for (const section of sections) {
    if (y < M + 65) newPage();
    y -= 8;
    write(section.title, 13);
    for (const line of section.lines) {
      const words = String(line).trim().split(/\s+/);
      let current = "";
      for (const word of words) {
        const next = current ? `${current} ${word}` : word;
        if (next.length > 100 && current) { write(current, 9); current = word; }
        else current = next;
      }
      if (current) write(current, 9);
    }
  }
  newPage();
  const kids = [3, ...pages.map((_, i) => 7 + i * 2)];
  const objs = [
    "<< /Type /Catalog /Pages 2 0 R >>",
    `<< /Type /Pages /Kids [${kids.map((id) => `${id} 0 R`).join(" ")}] /Count ${kids.length} >>`,
    `<< /Type /Page /Parent 2 0 R /MediaBox [0 0 ${W} ${H}] /Resources << /XObject << /Im0 4 0 R >> `
      + "/Font << /F1 6 0 R >> >> /Contents 5 0 R >>",
    [`<< /Type /XObject /Subtype /Image /Width ${width} /Height ${height} /ColorSpace /DeviceRGB `
      + `/BitsPerComponent 8 /Filter /DCTDecode /Length ${jpeg.length} >>\nstream\n`, jpeg, "\nendstream"],
    `<< /Length ${enc.encode(content).length} >>\nstream\n${content}\nendstream`,
    "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>",
  ];
  pages.forEach((page, i) => {
    const contentId = 8 + i * 2;
    objs.push(`<< /Type /Page /Parent 2 0 R /MediaBox [0 0 ${W} ${H}] /Resources << /Font << /F1 6 0 R >> >> /Contents ${contentId} 0 R >>`);
    objs.push(`<< /Length ${enc.encode(page).length} >>\nstream\n${page}\nendstream`);
  });
  const chunks = [];
  let len = 0;
  const push = (x) => { const b = typeof x === "string" ? enc.encode(x) : x; chunks.push(b); len += b.length; };
  push("%PDF-1.4\n");
  push(new Uint8Array([0x25, 0xe2, 0xe3, 0xcf, 0xd3, 0x0a])); // comentário binário (arquivo com stream binário)
  const offsets = [];
  objs.forEach((o, i) => {
    offsets.push(len);
    push(`${i + 1} 0 obj\n`);
    (Array.isArray(o) ? o : [o]).forEach(push);
    push("\nendobj\n");
  });
  const xref = len;
  push(`xref\n0 ${objs.length + 1}\n0000000000 65535 f \n`);
  offsets.forEach((o) => push(`${String(o).padStart(10, "0")} 00000 n \n`));
  push(`trailer\n<< /Size ${objs.length + 1} /Root 1 0 R >>\nstartxref\n${xref}\n%%EOF\n`);
  const out = new Uint8Array(len);
  let p = 0;
  for (const c of chunks) { out.set(c, p); p += c.length; }
  return out;
}

// PDF A4 com roda e relatório paginado em tabelas. Sem dependências ou DOM.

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
  // Quebra as células sem truncar conteúdo e calcula a altura de cada linha.
  const wrap = (value, width, size = 8) => {
    const limit = Math.max(4, Math.floor(width / (size * 0.57)));
    const words = String(value ?? "—").split(/\s+/);
    const result = [];
    let current = "";
    for (let word of words) {
      while (word.length > limit) {
        if (current) { result.push(current); current = ""; }
        result.push(word.slice(0, limit));
        word = word.slice(limit);
      }
      if (current && `${current} ${word}`.length > limit) { result.push(current); current = ""; }
      current = current ? `${current} ${word}` : word;
    }
    if (current || !result.length) result.push(current);
    return result;
  };
  for (const section of sections) {
    // Compatibilidade com relatórios textuais anteriores.
    if (!section.columns) {
      if (y < M + 65) newPage();
      y -= 8;
      write(section.title, 13);
      for (const line of section.lines) for (const part of wrap(line, side, 9)) write(part, 9);
      continue;
    }
    const widths = section.widths ?? section.columns.map(() => 1 / section.columns.length);
    const cells = (row, size) => section.columns.map((_, i) => wrap(row[i], side * widths[i] - 10, size));
    const heightOf = (row) => Math.max(...row.map((cell) => cell.length)) * 11 + 8;
    const drawRow = (row, header = false) => {
      const size = header ? 8 : 8.5;
      const wrapped = cells(row, size);
      const height = heightOf(wrapped);
      if (header) lines.push(`q 0.91 0.94 0.94 rg ${M} ${(y - height + 3).toFixed(2)} ${side.toFixed(2)} ${height.toFixed(2)} re f Q`);
      let x = M;
      wrapped.forEach((cell, i) => {
        cell.forEach((line, j) => lines.push(`BT /F1 ${size} Tf ${(x + 5).toFixed(2)} ${(y - 8 - j * 11).toFixed(2)} Td ${pdfString(line)} Tj ET`));
        x += side * widths[i];
      });
      y -= height;
      lines.push(`q 0.72 0.78 0.79 RG 0.4 w ${M} ${y.toFixed(2)} m ${(M + side).toFixed(2)} ${y.toFixed(2)} l S Q`);
    };
    const headerHeight = heightOf(cells(section.columns, 8));
    const rows = section.rows.length ? section.rows : [["Nenhum registro."]];
    const firstHeight = heightOf(cells(rows[0], 8.5));
    if (y - 30 - headerHeight - firstHeight < M) newPage();
    y -= 10;
    write(section.title, 13);
    drawRow(section.columns, true);
    for (const row of rows) {
      const rowHeight = heightOf(cells(row, 8.5));
      if (y - rowHeight < M) {
        newPage();
        write(`${section.title} (continuação)`, 11);
        drawRow(section.columns, true);
      }
      drawRow(row);
    }
    y -= 8;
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

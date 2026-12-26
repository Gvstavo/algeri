// Kit comum dos protótipos: nomes, formatação, geometria e uma roda genérica
// estilizada por CSS (classes w-*). Script clássico (não módulo) para abrir
// por file:// sem servidor. Depende de shared/sample-chart.js.
(function () {
  "use strict";
  const NS = "http://www.w3.org/2000/svg";

  const SIGNS = ["aries", "taurus", "gemini", "cancer", "leo", "virgo",
    "libra", "scorpio", "sagittarius", "capricorn", "aquarius", "pisces"];
  const ELEMENTS = ["fire", "earth", "air", "water"];
  const NAMES = {
    sun: "Sol", moon: "Lua", mercury: "Mercúrio", venus: "Vênus", mars: "Marte",
    jupiter: "Júpiter", saturn: "Saturno", "north-node": "Nodo Norte",
    "south-node": "Nodo Sul", fortune: "Fortuna", spirit: "Espírito",
    aries: "Áries", taurus: "Touro", gemini: "Gêmeos", cancer: "Câncer", leo: "Leão",
    virgo: "Virgem", libra: "Libra", scorpio: "Escorpião", sagittarius: "Sagitário",
    capricorn: "Capricórnio", aquarius: "Aquário", pisces: "Peixes",
    conjunction: "Conjunção", sextile: "Sextil", square: "Quadratura",
    trine: "Trígono", opposition: "Oposição",
    fire: "Fogo", earth: "Terra", air: "Ar", water: "Água",
    eros: "Eros", necessity: "Necessidade", courage: "Coragem", victory: "Vitória", nemesis: "Nêmesis",
  };
  const name = (id) => NAMES[id] || id;
  const HARD = new Set(["square", "opposition"]);

  const norm = (a) => ((a % 360) + 360) % 360;
  const signIndex = (lon) => Math.floor(norm(lon) / 30);
  const elementOf = (sign) => ELEMENTS[SIGNS.indexOf(sign) % 4];

  /** 24.456 → "24°27′" */
  function deg(x) {
    let d = Math.floor(x), m = Math.round((x - d) * 60);
    if (m === 60) { d += 1; m = 0; }
    return `${d}°${String(m).padStart(2, "0")}′`;
  }
  /** Longitude eclíptica → { sign, text: "24°27′ Touro" } */
  function lonText(lon) {
    const s = SIGNS[signIndex(lon)];
    return { sign: s, deg: deg(norm(lon) % 30), text: `${deg(norm(lon) % 30)} ${name(s)}` };
  }

  function el(tag, attrs = {}, parent) {
    const n = document.createElementNS(NS, tag);
    for (const [k, v] of Object.entries(attrs)) n.setAttribute(k, v);
    if (parent) parent.append(n);
    return n;
  }
  function glyph(id, x, y, size, cls, parent) {
    const u = el("use", { href: `#${id}`, x: x - size / 2, y: y - size / 2,
      width: size, height: size, class: `glyph ${cls || ""}` }, parent);
    return u;
  }
  /** Glifo HTML (para tabelas): <svg class="glyph"><use/></svg> com rótulo acessível. */
  function glyphHTML(id, label) {
    const s = document.createElementNS(NS, "svg");
    s.setAttribute("class", "glyph");
    if (label) { s.setAttribute("role", "img"); s.setAttribute("aria-label", label); }
    else s.setAttribute("aria-hidden", "true");
    el("use", { href: `#${id}` }, s);
    return s;
  }

  function injectSprite() {
    const holder = document.createElement("div");
    holder.hidden = true;
    const s = document.createElementNS(NS, "svg");
    s.innerHTML = window.GLYPH_SYMBOLS; // conteúdo nosso, fixo (sprite do projeto)
    holder.append(s);
    document.body.prepend(holder);
  }

  /** Corpos e pontos do mapa, num formato único. */
  function bodies(chart) {
    const out = chart.planets.map((p) => ({ id: p.id, kind: "planet", lon: p.longitude, retro: p.retrograde, data: p }));
    out.push({ id: "north-node", kind: "node", lon: chart.nodes.north.longitude, data: chart.nodes.north });
    out.push({ id: "south-node", kind: "node", lon: chart.nodes.south.longitude, data: chart.nodes.south });
    for (const p of chart.parts) out.push({ id: p.id, glyph: ["fortune", "spirit"].includes(p.id) ? p.id : "lot", kind: "part", lon: p.longitude, data: p });
    for (const b of out) b.glyph = b.glyph || b.id;
    return out;
  }

  /** Anti-colisão simples: afasta longitudes de exibição até ficarem a minGap°. */
  function spread(items, minGap) {
    const s = items.map((it) => ({ it, d: norm(it.lon) })).sort((a, b) => a.d - b.d);
    for (let pass = 0; pass < 40; pass++) {
      let moved = false;
      for (let i = 0; i < s.length; i++) {
        const a = s[i], b = s[(i + 1) % s.length];
        let gap = norm(b.d - a.d);
        if (gap < minGap) { const push = (minGap - gap) / 2; a.d = norm(a.d - push); b.d = norm(b.d + push); moved = true; }
      }
      if (!moved) break;
    }
    for (const x of s) x.it.show = x.d;
    return items;
  }

  /**
   * Roda genérica. ASC à esquerda, longitudes crescendo no sentido anti-horário.
   * opts: size, r = { outer, signIn, tickIn, houseIn, body, aspect }, glyph sizes,
   *       layers = { houses, aspects, stars, points }, decorate(api) depois de desenhar.
   * Todas as formas levam classes w-* para o tema estilizar.
   */
  function drawWheel(svg, chart, opts = {}) {
    const size = opts.size || 600, c = size / 2;
    const r = Object.assign({ outer: 290, signIn: 248, tickIn: 236, houseIn: 214, body: 190, aspect: 150, stars: 258 }, opts.r || {});
    const asc = chart.angles.asc;
    svg.setAttribute("viewBox", `0 0 ${size} ${size}`);
    svg.textContent = "";
    const P = (lon, rad) => {
      const t = (180 + (lon - asc)) * Math.PI / 180;
      return [c + rad * Math.cos(t), c - rad * Math.sin(t)];
    };
    const arc = (r1, r2, a1, a2) => {
      const [x1, y1] = P(a1, r1), [x2, y2] = P(a2, r1), [x3, y3] = P(a2, r2), [x4, y4] = P(a1, r2);
      return `M${x1} ${y1}A${r1} ${r1} 0 0 0 ${x2} ${y2}L${x3} ${y3}A${r2} ${r2} 0 0 1 ${x4} ${y4}Z`;
    };
    const L = {};
    for (const k of ["bg", "zodiac", "ticks", "houses", "stars", "aspects", "bodies", "angles", "top"]) L[k] = el("g", { class: `w-layer w-${k}` }, svg);

    el("circle", { cx: c, cy: c, r: r.outer, class: "w-ring w-ring-outer" }, L.bg);
    // Zodíaco: setores dos elementos + glifos.
    SIGNS.forEach((s, i) => {
      const e = ELEMENTS[i % 4];
      el("path", { d: arc(r.outer, r.signIn, i * 30, i * 30 + 30), class: `w-sector el-${e}` }, L.zodiac);
      const [x, y] = P(i * 30 + 15, (r.outer + r.signIn) / 2);
      const g = glyph(s, x, y, opts.signGlyph || 24, `w-sign el-${e}`, L.zodiac);
      g.append(Object.assign(document.createElementNS(NS, "title"), { textContent: name(s) }));
    });
    el("circle", { cx: c, cy: c, r: r.signIn, class: "w-ring" }, L.zodiac);
    // Graus: traço a cada 1°, maior a cada 5° e 10°.
    for (let d = 0; d < 360; d++) {
      const len = d % 10 === 0 ? 1 : d % 5 === 0 ? 0.6 : 0.3;
      const [x1, y1] = P(d, r.signIn), [x2, y2] = P(d, r.signIn - (r.signIn - r.tickIn) * len);
      el("line", { x1, y1, x2, y2, class: `w-tick${d % 30 === 0 ? " w-tick-sign" : ""}` }, L.ticks);
    }
    el("circle", { cx: c, cy: c, r: r.tickIn, class: "w-ring" }, L.ticks);
    // Casas.
    chart.cusps.forEach((cu, i) => {
      const [x1, y1] = P(cu, r.tickIn), [x2, y2] = P(cu, r.aspect);
      el("line", { x1, y1, x2, y2, class: `w-cusp${i % 3 === 0 ? " w-cusp-angular" : ""}` }, L.houses);
      const next = chart.cusps[(i + 1) % 12];
      const mid = cu + norm(next - cu) / 2;
      const [tx, ty] = P(mid, r.aspect - 12);
      const t = el("text", { x: tx, y: ty, class: "w-house-num", "text-anchor": "middle", "dominant-baseline": "central" }, L.houses);
      t.textContent = String(i + 1);
    });
    el("circle", { cx: c, cy: c, r: r.aspect, class: "w-ring w-ring-inner" }, L.houses);
    // Estrelas fixas (pontos no anel externo).
    for (const s of chart.fixed_stars) {
      const [x, y] = P(s.longitude, r.stars);
      const dot = el("circle", { cx: x, cy: y, r: Math.max(0.8, 3 - s.magnitude), class: `w-star${s.magnitude < 1.5 ? " w-star-bright" : ""}` }, L.stars);
      dot.append(Object.assign(document.createElementNS(NS, "title"), { textContent: `${s.name} · ${lonText(s.longitude).text} · mag. ${s.magnitude}` }));
    }
    // Corpos com anti-colisão.
    const bs = spread(bodies(chart).filter((b) => b.kind !== "part" || ["fortune", "spirit"].includes(b.id)), opts.minGap || 7);
    const byId = {};
    for (const b of bs) {
      const [px, py] = P(b.lon, r.tickIn), [qx, qy] = P(b.lon, r.tickIn - 6);
      el("line", { x1: px, y1: py, x2: qx, y2: qy, class: "w-body-tick" }, L.bodies);
      const [gx, gy] = P(b.show, r.body);
      const g = el("g", { class: `w-body w-${b.kind}`, "data-id": b.id, tabindex: "0", role: "img",
        "aria-label": `${name(b.id)} ${lonText(b.lon).text}${b.retro ? " retrógrado" : ""}` }, L.bodies);
      el("circle", { cx: gx, cy: gy, r: (opts.bodyGlyph || 26) * 0.62, class: "w-body-halo" }, g);
      glyph(b.glyph, gx, gy, opts.bodyGlyph || 26, "w-body-glyph", g);
      const [lx, ly] = P(b.show, r.body - (opts.labelOffset || 26));
      const t = el("text", { x: lx, y: ly, class: "w-body-deg", "text-anchor": "middle", "dominant-baseline": "central" }, g);
      t.textContent = deg(norm(b.lon) % 30).replace("′", "");
      if (b.retro) glyph("retrograde", gx + 13, gy + 11, 10, "w-retro", g);
      b.el = g; b.anchor = P(b.lon, r.aspect); byId[b.id] = b;
    }
    // Aspectos.
    for (const a of chart.aspects) {
      const A = byId[a.first], B = byId[a.second];
      if (!A || !B || a.type === "conjunction") continue;
      el("line", { x1: A.anchor[0], y1: A.anchor[1], x2: B.anchor[0], y2: B.anchor[1],
        class: `w-aspect w-${a.type} ${HARD.has(a.type) ? "w-hard" : "w-soft"}`, "data-a": a.first, "data-b": a.second }, L.aspects);
    }
    // Ângulos ASC/MC.
    for (const [lbl, lon] of [["ASC", asc], ["DSC", asc + 180], ["MC", chart.angles.mc], ["FC", chart.angles.mc + 180]]) {
      const [x1, y1] = P(lon, r.outer + 4), [x2, y2] = P(lon, r.aspect);
      el("line", { x1, y1, x2, y2, class: `w-angle w-angle-${lbl.toLowerCase()}` }, L.angles);
      const [tx, ty] = P(lon, r.outer + 16);
      const t = el("text", { x: tx, y: ty, class: "w-angle-label", "text-anchor": "middle", "dominant-baseline": "central" }, L.angles);
      t.textContent = lbl;
    }
    const api = { svg, chart, P, arc, el, glyph, c, r, layers: L, bodies: byId, asc };
    if (opts.decorate) opts.decorate(api);
    return api;
  }

  /** Preenche um <tbody> com as dignidades dos 7 planetas. */
  function dignityRows(tbody, chart) {
    const flags = [["domicile", "Dom"], ["exaltation", "Exa"], ["triplicity", "Tri"], ["term", "Ter"], ["face", "Fac"]];
    for (const p of chart.planets) {
      const tr = document.createElement("tr");
      const th = document.createElement("th"); th.scope = "row";
      th.append(glyphHTML(p.id), " " + name(p.id));
      tr.append(th);
      const pos = lonText(p.longitude);
      const td = document.createElement("td");
      td.append(pos.deg + " ", glyphHTML(pos.sign), " " + name(pos.sign));
      if (p.retrograde) td.append(" ", glyphHTML("retrograde", "retrógrado"));
      td.className = `el-${elementOf(pos.sign)}-text`;
      tr.append(td);
      for (const [k] of flags) {
        const c = document.createElement("td");
        c.append(glyphHTML(p.rulers[k], name(p.rulers[k])));
        if (p.dignity[k]) { c.classList.add("own"); c.title = "dignidade própria"; c.append(" ✓"); }
        tr.append(c);
      }
      const sc = document.createElement("td");
      const v = p.dignity.score;
      sc.textContent = (v > 0 ? "+" : v < 0 ? "−" : "") + Math.abs(v);
      sc.className = `num ${v > 0 ? "pos" : v < 0 ? "neg" : ""}`;
      const tags = [];
      if (p.dignity.peregrine) tags.push("peregrino");
      if (p.dignity.detriment) tags.push("exílio");
      if (p.dignity.fall) tags.push("queda");
      if (tags.length) sc.title = tags.join(", ");
      tr.append(sc);
      tbody.append(tr);
    }
  }

  function aspectRows(tbody, chart) {
    for (const a of chart.aspects) {
      const tr = document.createElement("tr");
      const td1 = document.createElement("td"); td1.append(glyphHTML(a.first), " " + name(a.first));
      const td2 = document.createElement("td"); td2.append(glyphHTML(a.type), " " + name(a.type));
      td2.className = HARD.has(a.type) ? "hard" : "soft";
      const td3 = document.createElement("td"); td3.append(glyphHTML(a.second), " " + name(a.second));
      const td4 = document.createElement("td"); td4.className = "num"; td4.textContent = deg(a.orb);
      const td5 = document.createElement("td"); td5.textContent = a.applying ? "aplicativo" : "separativo";
      tr.append(td1, td2, td3, td4, td5);
      tbody.append(tr);
    }
  }

  /** Detalhe de um corpo para painéis de informação. */
  function describe(chart, id) {
    const b = bodies(chart).find((x) => x.id === id);
    if (!b) return null;
    const pos = lonText(b.lon);
    const house = (() => {
      for (let i = 0; i < 12; i++) {
        const a = chart.cusps[i], z = chart.cusps[(i + 1) % 12];
        if (norm(b.lon - a) < norm(z - a)) return i + 1;
      }
      return 0;
    })();
    const d = b.data.dignity;
    return { id, name: name(id), glyph: b.glyph, pos, house, retro: !!b.retro, lon: norm(b.lon),
      lat: b.data.latitude, speed: b.data.speed, score: d ? d.score : null,
      peregrine: d ? d.peregrine : null, element: elementOf(pos.sign),
      aspects: chart.aspects.filter((a) => a.first === id || a.second === id) };
  }

  window.Kit = { SIGNS, ELEMENTS, NAMES, name, deg, lonText, norm, elementOf, el, glyph, glyphHTML,
    injectSprite, bodies, spread, drawWheel, dignityRows, aspectRows, describe, HARD };
})();

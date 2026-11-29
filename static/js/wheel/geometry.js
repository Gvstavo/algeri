// Geometria da roda (funções puras, sem DOM).

export const norm = (deg) => ((deg % 360) + 360) % 360;

// Ângulo de tela (graus, anti-horário a partir das 3 h) de uma longitude,
// com o Ascendente às 9 h e o zodíaco correndo no sentido anti-horário.
export const screenAngle = (lon, asc) => 180 + norm(lon - asc);

// Coordenadas SVG (y para baixo) de uma longitude num raio.
export function polar(cx, cy, r, lon, asc) {
  const a = (screenAngle(lon, asc) * Math.PI) / 180;
  return [cx + r * Math.cos(a), cy - r * Math.sin(a)];
}

// Distância angular com sinal de a para b, em (−180, 180].
export function delta(a, b) {
  const d = norm(b - a);
  return d > 180 ? d - 360 : d;
}

/*
 * Anti-colisão: devolve, para cada longitude, a posição de exibição, de
 * modo que vizinhos fiquem a pelo menos minSep graus. Os grupos próximos
 * são espalhados em leque em torno do centro do grupo, preservando a ordem.
 */
export function spread(longitudes, minSep) {
  const n = longitudes.length;
  if (n === 0) return [];
  if (n * minSep >= 360) minSep = 360 / n;
  const order = longitudes.map((lon, i) => ({ lon: norm(lon), i })).sort((a, b) => a.lon - b.lon);

  // Começa o percurso no maior vão, para nenhum grupo atravessar o corte.
  let start = 0;
  let widest = -1;
  for (let k = 0; k < n; k++) {
    const gap = norm(order[k].lon - order[(k + n - 1) % n].lon) || 360;
    if (gap > widest) { widest = gap; start = k; }
  }
  const seq = [...order.slice(start), ...order.slice(0, start)];
  const base = seq[0].lon;
  const pos = seq.map((p) => base + norm(p.lon - base)); // crescente, sem volta

  // Une grupos até não haver sobreposição (algoritmo de agrupamento).
  let groups = pos.map((p) => ({ items: [p], center: p }));
  const half = (gr) => ((gr.items.length - 1) * minSep) / 2;
  let merged = true;
  while (merged) {
    merged = false;
    // Volta: o último grupo encosta no primeiro (+360°)? Ele passa para o
    // início, com as posições −360°, e entra na fusão normal.
    if (groups.length > 1) {
      const first = groups[0];
      const last = groups[groups.length - 1];
      if (first.center - half(first) + 360 - (last.center + half(last)) < minSep) {
        groups.pop();
        groups.unshift({ items: last.items.map((x) => x - 360), center: last.center - 360 });
        seq.unshift(...seq.splice(seq.length - last.items.length));
      }
    }
    for (let g = 0; g + 1 < groups.length; g++) {
      const a = groups[g];
      const b = groups[g + 1];
      const aEnd = a.center + half(a);
      const bStart = b.center - half(b);
      if (bStart - aEnd < minSep) {
        const items = [...a.items, ...b.items];
        const center = items.reduce((s, x) => s + x, 0) / items.length;
        groups.splice(g, 2, { items, center });
        merged = true;
        break;
      }
    }
  }

  const out = new Array(n);
  let k = 0;
  for (const g of groups) {
    const first = g.center - ((g.items.length - 1) * minSep) / 2;
    g.items.forEach((_, j) => {
      out[seq[k].i] = norm(first + j * minSep);
      k++;
    });
  }
  return out;
}

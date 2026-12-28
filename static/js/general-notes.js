// Critérios estruturados são guardados junto da nota para acompanhar a exportação da conta.
import { PLANETS, SIGNS, ASPECTS } from "./glyphs.js";

const PREFIX = "<!-- algedi-interpretacao-v1 ";
export function encodeInterpretation(criteria, body) {
  return `${PREFIX}${JSON.stringify(criteria)} -->\n${body}`;
}
export function decodeInterpretation(body) {
  if (!body?.startsWith(PREFIX)) return null;
  const end = body.indexOf(" -->\n");
  if (end < 0) return null;
  try {
    const criteria = JSON.parse(body.slice(PREFIX.length, end));
    if (!Object.hasOwn(PLANETS, criteria.planet)) return null;
    return { criteria, body: body.slice(end + 5) };
  } catch { return null; }
}
export function matchesInterpretation(chart, c) {
  const planet = chart.planets.find((p) => p.id === c.planet);
  if (!planet || (c.sign && planet.sign !== c.sign) || (c.house && planet.house !== Number(c.house))) return false;
  if (c.star && !(chart.star_conjunctions ?? []).some((s) => s.point === c.planet && s.star.toLocaleLowerCase("pt-BR") === c.star.trim().toLocaleLowerCase("pt-BR"))) return false;
  if (!c.aspect && !c.other && !c.otherSign) return true;
  return chart.aspects.some((a) => {
    const otherId = a.first === c.planet ? a.second : a.second === c.planet ? a.first : null;
    if (!otherId || (c.aspect && a.type !== c.aspect) || (c.other && otherId !== c.other)) return false;
    const other = chart.planets.find((p) => p.id === otherId);
    return !!other && (!c.otherSign || other.sign === c.otherSign);
  });
}
export function criteriaLabel(c) {
  return [PLANETS[c.planet], c.sign && `em ${SIGNS.find((s) => s.id === c.sign)?.name}`,
    c.house && `na casa ${c.house}`, c.aspect && ASPECTS[c.aspect], c.other && PLANETS[c.other],
    c.otherSign && `em ${SIGNS.find((s) => s.id === c.otherSign)?.name}`, c.star && `conjunção com ${c.star}`].filter(Boolean).join(" · ");
}
// A busca considera todo o acervo; a paginação limita as linhas exibidas.
export function paginateInterpretations(entries, query, page, pageSize = 20) {
  const text = query.trim().toLocaleLowerCase("pt-BR");
  const filtered = entries.filter((n) => `${n.title} ${criteriaLabel(n.criteria)} ${n.body}`.toLocaleLowerCase("pt-BR").includes(text));
  const pages = Math.max(1, Math.ceil(filtered.length / pageSize));
  const current = Math.max(1, Math.min(page, pages));
  return { items: filtered.slice((current - 1) * pageSize, current * pageSize), current, pages, total: filtered.length };
}
export async function loadInterpretations(notes) {
  let cursor = null;
  const result = [];
  do {
    const page = await notes.list({ general: true, cursor });
    for (const note of page.notes) {
      const parsed = decodeInterpretation(note.body_md);
      if (parsed) result.push({ ...note, ...parsed });
    }
    cursor = page.next_cursor;
  } while (cursor);
  return result;
}

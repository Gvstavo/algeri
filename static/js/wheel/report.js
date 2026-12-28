// Dados do relatório em tabelas, preparados a partir do resultado da API.
import { formatLon, glyphFor } from "../glyphs.js";
import { formatBirthLocal, orb } from "../time-format.js";
import { norm } from "./geometry.js";
import { solarState } from "../tables/solar-state.js";

const name = (id) => ({ asc: "ASC", dsc: "DSC", mc: "MC", ic: "IC" })[id] ?? glyphFor(id)?.name ?? id;
const position = (lon) => { const p = formatLon(lon); return `${p.text} ${p.sign.name}`; };
const rulers = (r) => r ? ["domicile", "exaltation", "triplicity", "term", "face", "decan"]
  .map((key) => name(r[key] ?? "—")).join(" / ") : "—";

export function chartReport({ chart, time, birth, warnings = [] }) {
  const sections = [];
  const add = (title, columns, rows, widths) => sections.push({ title, columns, rows, widths });
  const result = time.result ?? {};
  add("Dados do mapa", ["Informação", "Valor"], [
    ["Local", birth.place?.name ?? "—"], ["Nascimento", formatBirthLocal(birth.date, birth.time)],
    ["Fuso", result.label ?? "—"], ["Zona", time.tz_id ?? birth.place?.tz_id ?? "—"],
    ["Fonte / tzdata", `${result.source ?? "—"} / ${time.tzdata_version ?? "—"}`],
    ["Coordenadas", `${chart.input.latitude}° / ${chart.input.longitude}°`],
    ["Nodos", chart.input.node_type === "mean" ? "Médios" : "Verdadeiros"],
    ["Sistema", `${chart.house_system === "placidus" ? "Placidus" : "Casas Iguais"} · Zodíaco tropical · Mapa ${chart.sect === "diurnal" ? "diurno" : "noturno"}`],
    ...warnings.map((w) => ["Aviso", w]),
  ], [0.27, 0.73]);
  const sun = chart.planets.find((p) => p.id === "sun");
  add("Planetas e dignidades", ["Planeta", "Posição", "Casa", "Pontos", "Estado"], chart.planets.map((p) => {
    const d = p.dignity;
    const states = [["domicile", "Domicílio"], ["exaltation", "Exaltação"], ["triplicity", "Triplicidade"],
      ["term", "Termo"], ["face", "Face"], ["detriment", "Exílio"], ["fall", "Queda"], ["peregrine", "Peregrino"]]
      .filter(([key]) => d[key]).map(([, label]) => label);
    const solar = solarState(p, sun);
    if (solar) states.push(solar === "cazimi" ? "Cazimi" : "Combusto");
    if ([1, 4, 7, 10].includes(p.house)) states.push("Angular");
    if (p.joy) states.push("Júbilo");
    return [name(p.id), `${position(p.longitude)}${p.retrograde ? " R" : ""}`, String(p.house), String(d.score), states.join(", ") || "—"];
  }), [0.16, 0.23, 0.08, 0.1, 0.43]);
  add("Posições e regentes", ["Planeta", "Latitude", "Velocidade", "Regentes (dom. / exalt. / trip. / termo / face / decano)"],
    chart.planets.map((p) => [name(p.id), `${p.latitude.toFixed(4)}°`, `${p.speed.toFixed(4)}°/dia`, rulers(p.rulers)]), [0.15, 0.14, 0.18, 0.53]);
  const { asc, mc } = chart.angles;
  add("Ângulos, nodos e partes", ["Ponto", "Posição", "Regentes (dom. / exalt. / trip. / termo / face / decano)"], [
    ...[["ASC", asc, chart.angles.asc_rulers], ["DSC", norm(asc + 180), null], ["MC", mc, chart.angles.mc_rulers], ["IC", norm(mc + 180), null]]
      .map(([label, lon, r]) => [label, position(lon), rulers(r)]),
    ...[["Nodo Norte", chart.nodes.north], ["Nodo Sul", chart.nodes.south]].map(([label, p]) => [label, `${position(p.longitude)}${p.retrograde ? " R" : ""}`, "—"]),
    ...chart.parts.map((p) => [name(p.id), position(p.longitude), rulers(p.rulers)]),
  ], [0.22, 0.24, 0.54]);
  add("Cúspides das casas", ["Casa", "Cúspide"], chart.cusps.map((lon, i) => [String(i + 1), position(lon)]), [0.27, 0.73]);
  add("Almutens", ["Ponto", "Almuten", "Pontos"], Object.entries({ asc: "Ascendente", mc: "Meio do Céu", fortune: "Fortuna" }).map(([key, label]) => {
    const a = chart.almuten[key];
    return [label, a.planets.map(name).join(", "), String(a.score)];
  }), [0.36, 0.44, 0.2]);
  add("Aspectos", ["Primeiro", "Aspecto", "Segundo", "Orbe", "Movimento"], [...chart.aspects].sort((a, b) => a.orb - b.orb)
    .map((a) => [name(a.first), name(a.type), name(a.second), orb(a.orb), a.applying ? "Aplicativo" : "Separativo"]), [0.2, 0.2, 0.2, 0.15, 0.25]);
  add("Estrelas fixas em conjunção", ["Estrela", "Posição", "Mag.", "Tipo", "Com", "Orbe"], [...chart.star_conjunctions].sort((a, b) => a.orb - b.orb).map((c) => {
    const s = chart.fixed_stars.find((item) => item.name === c.star);
    return [c.star, s ? position(s.longitude) : "—", s ? s.magnitude.toFixed(2) : "—", s ? [s.royal && "Real", s.behenian && "Beheniana"].filter(Boolean).join(", ") || "—" : "—", name(c.point), orb(c.orb)];
  }), [0.16, 0.22, 0.09, 0.2, 0.19, 0.14]);
  add("Estrelas fixas", ["Estrela", "Posição", "Latitude", "Mag.", "Tipo"], chart.fixed_stars.map((s) =>
    [s.name, position(s.longitude), `${s.latitude.toFixed(4)}°`, s.magnitude.toFixed(2), [s.royal && "Real", s.behenian && "Beheniana"].filter(Boolean).join(", ") || "—"]), [0.2, 0.25, 0.19, 0.1, 0.26]);
  return sections;
}

// Conteúdo textual do relatório, preparado a partir do resultado da API.
import { formatLon, glyphFor } from "../glyphs.js";
import { formatBirthLocal, orb } from "../time-format.js";
import { norm } from "./geometry.js";

const name = (id) => ({ asc: "ASC", dsc: "DSC", mc: "MC", ic: "IC" })[id] ?? glyphFor(id)?.name ?? id;
const position = (lon) => { const p = formatLon(lon); return `${p.text} ${p.sign.name}`; };
const rulers = (r) => r ? ["domicile", "exaltation", "triplicity", "term", "face", "decan"]
  .map((key) => name(r[key] ?? "—")).join(" / ") : "—";

export function chartReport({ chart, time, birth, warnings = [] }) {
  const sections = [];
  const add = (title, lines) => sections.push({ title, lines: lines.length ? lines : ["Nenhum registro."] });
  const result = time.result ?? {};
  add("Dados do mapa", [
    `Local: ${birth.place?.name ?? "—"} | Nascimento: ${formatBirthLocal(birth.date, birth.time)}`,
    `Fuso: ${result.label ?? "—"} | Zona: ${time.tz_id ?? birth.place?.tz_id ?? "—"} | Fonte: ${result.source ?? "—"}`,
    `Latitude: ${chart.input.latitude}° | Longitude: ${chart.input.longitude}° | Nodos: ${chart.input.node_type === "mean" ? "médios" : "verdadeiros"} | tzdata: ${time.tzdata_version ?? "—"}`,
    `Casas: ${chart.house_system === "placidus" ? "Placidus" : "Casas Iguais"} | Zodíaco tropical | Mapa ${chart.sect === "diurnal" ? "diurno" : "noturno"}`,
    ...(warnings.length ? warnings.map((w) => `Aviso: ${w}`) : []),
  ]);
  add("Planetas e dignidades", chart.planets.flatMap((p) => {
    const d = p.dignity;
    const states = [["domicile", "domicílio"], ["exaltation", "exaltação"], ["triplicity", "triplicidade"],
      ["term", "termo"], ["face", "face"], ["detriment", "exílio"],
      ["fall", "queda"], ["peregrine", "peregrino"]].filter(([key]) => d[key]).map(([, label]) => label);
    if ([1, 4, 7, 10].includes(p.house)) states.push("angular");
    if (p.joy) states.push("júbilo");
    return [
      `${name(p.id)}: ${position(p.longitude)}${p.retrograde ? " R" : ""} | Casa ${p.house} | Pontos: ${d.score} | ${states.join(", ") || "—"}`,
      `  Regentes (domicílio / exaltação / triplicidade / termo / face / decano): ${rulers(p.rulers)}`,
      `  Latitude: ${p.latitude.toFixed(4)}° | Velocidade: ${p.speed.toFixed(4)}°/dia`,
    ];
  }));
  const { asc, mc } = chart.angles;
  add("Ângulos, nodos e partes", [
    ...[["ASC", asc, chart.angles.asc_rulers], ["DSC", norm(asc + 180), null], ["MC", mc, chart.angles.mc_rulers], ["IC", norm(mc + 180), null]]
      .map(([label, lon, r]) => `${label}: ${position(lon)}${r ? ` | Regentes: ${rulers(r)}` : ""}`),
    ...[["Nodo Norte", chart.nodes.north], ["Nodo Sul", chart.nodes.south]].map(([label, p]) => `${label}: ${position(p.longitude)}${p.retrograde ? " R" : ""}`),
    ...chart.parts.map((p) => `${name(p.id)}: ${position(p.longitude)}${p.rulers ? ` | Regentes: ${rulers(p.rulers)}` : ""}`),
  ]);
  add("Cúspides das casas", chart.cusps.map((lon, i) => `Casa ${i + 1}: ${position(lon)}`));
  add("Almutens", Object.entries({ asc: "Ascendente", mc: "Meio do Céu", fortune: "Fortuna" }).map(([key, label]) => {
    const a = chart.almuten[key];
    return `${label}: ${a.planets.map(name).join(", ")} | Pontos: ${a.score}`;
  }));
  add("Aspectos", [...chart.aspects].sort((a, b) => a.orb - b.orb).map((a) =>
    `${name(a.first)} - ${name(a.type)} - ${name(a.second)} | Orbe: ${orb(a.orb)} | ${a.applying ? "aplicativo" : "separativo"}`));
  add("Estrelas fixas em conjunção", [...chart.star_conjunctions].sort((a, b) => a.orb - b.orb).map((c) => {
    const s = chart.fixed_stars.find((item) => item.name === c.star);
    return `${c.star}${s ? ` (${position(s.longitude)}, magnitude ${s.magnitude.toFixed(2)}${s.royal ? ", real" : ""}${s.behenian ? ", beheniana" : ""})` : ""} - ${name(c.point)} | Orbe: ${orb(c.orb)}`;
  }));
  add("Estrelas fixas", chart.fixed_stars.map((s) =>
    `${s.name}: ${position(s.longitude)} | Latitude: ${s.latitude.toFixed(4)}° | Magnitude: ${s.magnitude.toFixed(2)}${s.royal ? " | real" : ""}${s.behenian ? " | beheniana" : ""}`));
  return sections;
}

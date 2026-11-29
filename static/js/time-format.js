// Formatação e leitura de ângulos e offsets (sem efeitos colaterais: testável
// com node --test).

// Limite do offset manual (docs/api.md): ±18 h.
export const MAX_MANUAL_OFFSET_SEC = 18 * 3600;

// "±HH:MM" (aceita o sinal U+2212) → segundos, leste positivo; null se inválido.
export function parseOffset(text) {
  const m = /^([+-])(\d{2}):(\d{2})$/.exec(text.trim().replace("\u2212", "-"));
  if (!m || Number(m[3]) > 59) return null;
  const sec = (Number(m[2]) * 60 + Number(m[3])) * 60;
  if (sec > MAX_MANUAL_OFFSET_SEC) return null;
  return m[1] === "-" ? -sec : sec;
}

// Segundos → "±HH:MM" (inverso de parseOffset; segundos descartados).
export function formatOffset(sec) {
  const a = Math.abs(sec);
  const hh = String(Math.floor(a / 3600)).padStart(2, "0");
  const mm = String(Math.floor((a % 3600) / 60)).padStart(2, "0");
  return `${sec < 0 ? "-" : "+"}${hh}:${mm}`;
}

// "AAAA-MM-DD" + "HH:MM[:SS]" → "DD/MM/AAAA HH:MM".
export function formatBirthLocal(date, time) {
  const [y, m, d] = date.split("-");
  return `${d}/${m}/${y} ${time.slice(0, 5)}`;
}

// Orbe em graus → "1°33′" (arredondado ao minuto).
export function orb(deg) {
  const total = Math.round(deg * 60);
  return `${Math.floor(total / 60)}°${String(total % 60).padStart(2, "0")}′`;
}

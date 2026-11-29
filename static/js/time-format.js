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

// Orbe em graus → "1°33′" (arredondado ao minuto).
export function orb(deg) {
  const total = Math.round(deg * 60);
  return `${Math.floor(total / 60)}°${String(total % 60).padStart(2, "0")}′`;
}

// Formatação e leitura de ângulos, offsets e datas (sem efeitos colaterais: testável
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

// "AAAA-MM-DD" + "HH:MM[:SS]" → "DD/MM/AA HH:MM".
export function formatBirthLocal(date, time) {
  const [y, m, d] = date.split("-");
  return `${d}/${m}/${y.slice(-2)} ${time.slice(0, 5)}`;
}

// "AAAA-MM-DD" → "DD/MM/AAAA" (dica com o ano completo, que o AA esconde).
export function formatDateFull(date) {
  const [y, m, d] = date.split("-");
  return `${d}/${m}/${y}`;
}

// Faixa aceita pela API (docs/api.md) para a data de nascimento.
const MIN_DATE = "1800-01-02";
const MAX_DATE = "2399-12-31";

// "DD/MM/AAAA" → "AAAA-MM-DD"; null se inválida ou fora da faixa.
export function parseDateBR(text) {
  const m = /^(\d{2})\/(\d{2})\/(\d{4})$/.exec(text.trim());
  if (!m) return null;
  const [d, mo, y] = [Number(m[1]), Number(m[2]), Number(m[3])];
  if (mo < 1 || mo > 12 || d < 1 || d > new Date(Date.UTC(y, mo, 0)).getUTCDate()) return null;
  const iso = `${m[3]}-${m[2]}-${m[1]}`;
  return iso < MIN_DATE || iso > MAX_DATE ? null : iso;
}

// "HH:MM" (24 h) → "HH:MM:00"; null se inválida.
export function parseTime24(text) {
  const m = /^(\d{2}):(\d{2})$/.exec(text.trim());
  if (!m || Number(m[1]) > 23 || Number(m[2]) > 59) return null;
  return `${m[1]}:${m[2]}:00`;
}

// Máscara de digitação: só algarismos, com o separador nas posições dadas.
// maskDigits("15051990", "/", [2, 4], 8) → "15/05/1990".
export function maskDigits(text, sep, cuts, max) {
  const digits = text.replace(/\D/g, "").slice(0, max);
  let out = "";
  for (let i = 0; i < digits.length; i++) out += (cuts.includes(i) ? sep : "") + digits[i];
  return out;
}

// Instante ISO 8601 → "DD/MM/AA HH:MM" no fuso do navegador.
export function formatTimestamp(iso) {
  const t = new Date(iso);
  if (Number.isNaN(t.getTime())) return "—";
  const p = (n) => String(n).padStart(2, "0");
  return `${p(t.getDate())}/${p(t.getMonth() + 1)}/${p(t.getFullYear() % 100)} ${p(t.getHours())}:${p(t.getMinutes())}`;
}

// Orbe em graus → "1°33′" (arredondado ao minuto).
export function orb(deg) {
  const total = Math.round(deg * 60);
  return `${Math.floor(total / 60)}°${String(total % 60).padStart(2, "0")}′`;
}

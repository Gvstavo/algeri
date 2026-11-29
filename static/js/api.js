// Cliente da API (docs/api.md). Em dev, sem servidor, o modo fixtures
// (abrir qualquer página com ?fixtures=1) responde com static/fixtures/.

export class ApiError extends Error {
  constructor(status, body) {
    super(body?.error?.message ?? `Erro ${status}`);
    this.status = status;
    this.code = body?.error?.code ?? "internal";
    this.details = body?.error ?? {};
  }
}

// Só em máquina local: um link com ?fixtures=1 nunca troca os mapas de
// quem usa o site publicado.
const LOCAL = ["localhost", "127.0.0.1", "[::1]"].includes(location.hostname);
const params = new URLSearchParams(location.search);
if (LOCAL && params.has("fixtures")) {
  sessionStorage.setItem("algedi_fixtures", params.get("fixtures") === "0" ? "0" : "1");
}
export const fixtureMode = () => LOCAL && sessionStorage.getItem("algedi_fixtures") === "1";

async function request(method, path, body) {
  const res = await fetch(path, {
    method,
    headers: body ? { "Content-Type": "application/json" } : {},
    body: body ? JSON.stringify(body) : undefined,
    credentials: "same-origin",
  });
  const data = res.status === 204 ? null : await res.json().catch(() => null);
  if (!res.ok) throw new ApiError(res.status, data);
  return data;
}

async function fixture(name) {
  const res = await fetch(`/fixtures/${name}.json`);
  if (!res.ok) throw new ApiError(res.status, null);
  return res.json();
}

// Lacuna de exemplo da fixture: São Paulo, 04/11/2018 00:xx.
const isGapExample = (date, time) => date === "2018-11-04" && time.startsWith("00:");

async function fakeCompute(birth) {
  if (isGapExample(birth.date, birth.time)) {
    const gap = await fixture("time-gap-2018");
    const fold = birth.time_zone?.fold;
    if (fold === null || fold === undefined) throw new ApiError(409, gap);
  }
  return fixture(birth.place.latitude > 66 ? "compute-tromso-1985" : "compute-sao-paulo-1990");
}

export function compute(birth) {
  return fixtureMode() ? fakeCompute(birth) : request("POST", "/api/charts/compute", birth);
}

export async function resolveTime(q) {
  if (fixtureMode()) {
    if (isGapExample(q.date, q.time)) return (await fixture("time-gap-2018")).error.time;
    return (await fixture("compute-sao-paulo-1990")).time;
  }
  return request("GET", `/api/time/resolve?${new URLSearchParams(q)}`);
}

export async function searchCities(q, limit = 10) {
  if (fixtureMode()) return fixture("geo-search-sao-pau");
  return request("GET", `/api/geo/search?${new URLSearchParams({ q, limit })}`);
}

export async function meta() {
  if (fixtureMode()) return { version: "dev", tzdata_version: "", source_url: null };
  return request("GET", "/api/meta");
}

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

// Token CSRF da sessão (vem de /api/auth/me, login e cadastro); só em memória.
let csrf = null;
export const setCsrf = (token) => { csrf = token ?? null; };

async function send(method, path, body) {
  const headers = body ? { "Content-Type": "application/json" } : {};
  if (csrf && method !== "GET") headers["X-CSRF-Token"] = csrf;
  const res = await fetch(path, {
    method,
    headers,
    body: body ? JSON.stringify(body) : undefined,
    credentials: "same-origin",
  });
  return res;
}

async function request(method, path, body) {
  const res = await send(method, path, body);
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

// --- conta e sessão (docs/api.md, Autenticação e Conta) ----------------------

const noFixture = () => { throw new ApiError(401, { error: { message: "Entre na sua conta." } }); };
const q = (o) => new URLSearchParams(Object.entries(o).filter(([, v]) => v !== null && v !== undefined && v !== ""));

export const auth = {
  me: () => (fixtureMode() ? Promise.reject(new ApiError(401, null)) : request("GET", "/api/auth/me")),
  login: (email, password) => request("POST", "/api/auth/login", { email, password }),
  register: (email, password, display_name) => request("POST", "/api/auth/register", { email, password, display_name }),
  logout: () => request("POST", "/api/auth/logout"),
};

export const charts = {
  list: ({ q: text, cursor } = {}) => (fixtureMode() ? noFixture() : request("GET", `/api/charts?${q({ q: text, cursor })}`)),
  get: (id) => request("GET", `/api/charts/${id}`),
  create: (name, birth) => request("POST", "/api/charts", { name, birth }),
  update: (id, name, birth) => request("PUT", `/api/charts/${id}`, { name, birth }),
  remove: (id) => request("DELETE", `/api/charts/${id}`),
  notes: (id, cursor) => request("GET", `/api/charts/${id}/notes?${q({ cursor })}`),
  addNote: (id, title, body_md) => request("POST", `/api/charts/${id}/notes`, { title, body_md }),
};

export const notes = {
  list: ({ general, cursor } = {}) => request("GET", `/api/notes?${q({ general: general ? "true" : null, cursor })}`),
  create: (title, body_md) => request("POST", "/api/notes", { title, body_md, chart_id: null }),
  update: (id, title, body_md) => request("PUT", `/api/notes/${id}`, { title, body_md }),
  remove: (id) => request("DELETE", `/api/notes/${id}`),
};

export const account = {
  settings: () => request("GET", "/api/account/settings"),
  saveSettings: (s) => request("PUT", "/api/account/settings", s),
  password: (current_password, new_password) =>
    request("PUT", "/api/account/password", { current_password, new_password }),
  remove: (password) => request("DELETE", "/api/account", { password }),
  // A exportação é um anexo: devolve o Blob para o navegador salvar.
  async exportData() {
    const res = await send("GET", "/api/account/export");
    if (!res.ok) throw new ApiError(res.status, await res.json().catch(() => null));
    return res.blob();
  },
};

// Sessão do usuário no front-end: quem está logado, as preferências e o
// tema. O cookie é HttpOnly; aqui fica só o que /api/auth/me devolve.
import { h } from "./dom.js";
import { ApiError, account, auth, setCsrf } from "./api.js";
import { SIGNS, PLANET_COLORS } from "./glyphs.js";

export const DEFAULT_SETTINGS = { theme: "night", chart_theme: "sect", node_type: "true", default_parts: [], moieties: null, show_antiscia: false, show_contra_antiscia: false };

// settings: null quando a conta tem sessão mas as preferências não carregaram
// (nada é gravado por cima delas nesse estado).
export const session = { user: null, settings: { ...DEFAULT_SETTINGS } };
export const currentSettings = () => session.settings ?? DEFAULT_SETTINGS;
const listeners = [];
export const onSessionChange = (fn) => listeners.push(fn);
const notify = () => listeners.forEach((fn) => fn(session));
const visualSheet = new CSSStyleSheet();
document.adoptedStyleSheets = [...document.adoptedStyleSheets, visualSheet];

export function applyVisualColors(value) {
  const rules = [];
  const hex = (v) => typeof v === "string" && /^#[0-9a-f]{6}$/i.test(v);
  for (const id of Object.keys(PLANET_COLORS)) {
    if (hex(value?.planets?.[id])) rules.push(`.glyph.body-${id} { color: ${value.planets[id]}; }`);
  }
  for (const sign of SIGNS) {
    const color = value?.mode === "signs" ? value?.signs?.[sign.id] : value?.elements?.[sign.element];
    if (hex(color)) rules.push(`.pos.sign-${sign.id} { color: ${color}; }`);
  }
  visualSheet.replaceSync(rules.join("\n"));
}

export function applyTheme(theme) {
  if (theme !== "night" && theme !== "parchment") return;
  document.documentElement.dataset.theme = theme;
  localStorage.setItem("algedi_theme", theme);
}

// Me de login, cadastro ou /me: guarda o CSRF e carrega as preferências.
export async function signedIn(me) {
  setCsrf(me.csrf_token);
  session.user = { email: me.email, display_name: me.display_name, created_at: me.created_at };
  try {
    session.settings = await account.settings();
    applyTheme(session.settings.theme);
    applyVisualColors(session.settings.visual_colors);
  } catch {
    session.settings = null;
  }
  notify();
}

export function signedOut() {
  setCsrf(null);
  sessionStorage.removeItem("algedi_last"); // último mapa calculado (dados de nascimento)
  session.user = null;
  session.settings = { ...DEFAULT_SETTINGS };
  applyVisualColors(null);
  notify();
}

// Na abertura da SPA: há sessão válida?
export async function loadSession() {
  try {
    await signedIn(await auth.me());
  } catch (e) {
    if (!(e instanceof ApiError) || e.status !== 401) console.warn("sessão:", e.message);
    signedOut();
  }
}

// Páginas que exigem login: sem sessão, mostra o convite e devolve false.
export function requireLogin(outlet, title) {
  if (session.user) return true;
  document.title = `Algedi · ${title}`;
  const next = encodeURIComponent(location.pathname);
  outlet.append(h("h1", {}, title),
    h("p", {}, "Esta página é da sua conta. ", h("a", { href: `/entrar?next=${next}` }, "Entrar"), " ou ",
      h("a", { href: "/cadastro" }, "criar uma conta"), "."));
  return false;
}

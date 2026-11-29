// Casamento de rotas (puro, testável com node --test). Rotas literais têm
// prioridade sobre as com parâmetros (/mapas/novo antes de /mapas/:id),
// qualquer que seja a ordem de registro.

export function compile(path) {
  const names = [];
  const re = new RegExp("^" + path.replace(/:(\w+)/g, (_, n) => (names.push(n), "([A-Za-z0-9]+)")) + "$");
  return { path, re, names, literal: names.length === 0 };
}

export function match(routes, pathname) {
  const ordered = [...routes.filter((r) => r.literal), ...routes.filter((r) => !r.literal)];
  for (const r of ordered) {
    const m = r.re.exec(pathname);
    if (m) return { route: r, params: Object.fromEntries(r.names.map((n, i) => [n, m[i + 1]])) };
  }
  return null;
}

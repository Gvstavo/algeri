// Construtor de DOM seguro: texto sempre via textContent, nunca innerHTML.
// h("td", { class: "num" }, "12°", glyph("aries", "Áries"))

export function h(tag, attrs = {}, ...children) {
  const el = document.createElement(tag);
  for (const [k, v] of Object.entries(attrs)) {
    if (v === false || v === null || v === undefined) continue;
    if (k.startsWith("on")) {
      // Só funções: nunca handler inline em texto.
      if (typeof v !== "function") throw new TypeError(`h(): ${k} precisa ser função`);
      el.addEventListener(k.slice(2), v);
    } else if ((k === "href" || k === "src") && !/^(\/(?!\/)|#|https:\/\/)/.test(String(v))) {
      throw new TypeError(`h(): ${k} só aceita caminho local ou https`);
    } else {
      el.setAttribute(k, v === true ? "" : String(v));
    }
  }
  append(el, children);
  return el;
}

function append(el, children) {
  for (const c of children) {
    if (c === null || c === undefined || c === false) continue;
    if (Array.isArray(c)) append(el, c);
    else el.append(c instanceof Node ? c : document.createTextNode(String(c)));
  }
}

// Trava o botão enquanto fn() roda (evita envio duplo por duplo clique).
export async function withBusy(button, fn) {
  if (button.disabled) return undefined;
  button.disabled = true;
  try {
    return await fn();
  } finally {
    button.disabled = false;
  }
}

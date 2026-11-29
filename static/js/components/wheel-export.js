// Botões de exportação da roda: SVG, PNG e PDF (gerados no navegador).
import { h, withBusy } from "../dom.js";
import { fileBase, wheelPdfBlob, wheelPngBlob, wheelSvgBlob } from "../wheel/export.js";

function download(blob, name) {
  const url = URL.createObjectURL(blob);
  const a = h("a", { href: "#", download: name });
  a.href = url; // blob: só via propriedade (h() aceita caminho local ou https)
  document.body.append(a);
  a.click();
  a.remove();
  setTimeout(() => URL.revokeObjectURL(url), 60000); // folga para "salvar como"
}

// wheel: o <astro-wheel>; title/subtitle: cabeçalho do PDF e nome do arquivo.
export function wheelExport(wheel, { title, subtitle }) {
  const status = h("span", { class: "error", role: "alert" });
  const base = fileBase(title);
  const button = (label, ext, make) => {
    const b = h("button", { type: "button", class: "ghost" }, label);
    b.addEventListener("click", () => withBusy(b, async () => {
      status.textContent = "";
      try {
        download(await make(), `${base}.${ext}`);
      } catch (e) {
        status.textContent = e.message;
      }
    }));
    return b;
  };
  return h("div", { class: "actions no-print", role: "group", "aria-label": "Exportar a roda" },
    h("span", { class: "muted small" }, "Exportar a roda:"),
    button("SVG", "svg", () => wheelSvgBlob(wheel)),
    button("PNG", "png", () => wheelPngBlob(wheel)),
    button("PDF", "pdf", () => wheelPdfBlob(wheel, { title, subtitle })),
    status);
}

// Página inicial (/): calcula um mapa (aberto a visitantes).
import { compute } from "../api.js";
import { navigate } from "../router.js";
import { currentSettings } from "../session.js";
import { birthForm } from "../components/birth-form.js";

export function renderHome(outlet) {
  document.title = "Algedi · calcular mapa";
  outlet.append(birthForm({
    title: "Calcular mapa",
    submitLabel: "Calcular",
    withName: true, nameRequired: false,
    defaults: currentSettings(),
    reflectionOptions: { antiscia: currentSettings().show_antiscia, contra: currentSettings().show_contra_antiscia },
    async onSubmit(birth, name, reflections) {
      const result = await compute(birth);
      sessionStorage.setItem("algedi_last", JSON.stringify({ birth, result, name, reflections }));
      navigate("/mapa");
    },
  }));
}

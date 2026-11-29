// <city-search>: busca de cidades (GET /api/geo/search) no padrão combobox.
// Dispara "city-select" com a cidade escolhida em event.detail.
import { h } from "../dom.js";
import { searchCities } from "../api.js";

let seq = 0;

class CitySearch extends HTMLElement {
  #city = null;
  #timer = 0;
  #request = 0;

  get value() {
    return this.#city;
  }

  // Pré-seleção (edição de mapa salvo): { id, name, latitude, longitude, tz_id }.
  set value(city) {
    this.#city = city;
    if (this.input) this.input.value = city ? city.name : "";
  }

  connectedCallback() {
    if (this.input) return;
    const id = `city-${++seq}`;
    this.input = h("input", {
      id, type: "text", autocomplete: "off", role: "combobox", "aria-expanded": "false",
      "aria-controls": `${id}-list`, "aria-autocomplete": "list", maxlength: 100, required: true,
      placeholder: "Digite ao menos 2 letras",
    });
    this.list = h("ul", { id: `${id}-list`, role: "listbox", class: "city-list", hidden: true });
    this.status = h("p", { class: "muted small", "aria-live": "polite" });
    this.append(h("label", { for: id }, "Cidade de nascimento"), this.input, this.list, this.status);
    if (this.#city) this.input.value = this.#city.name;
    this.input.addEventListener("input", () => this.#schedule());
    this.input.addEventListener("keydown", (e) => this.#keys(e));
  }

  #schedule() {
    if (this.#city) {
      this.#city = null; // texto editado: a cidade escolhida deixa de valer
      this.dispatchEvent(new CustomEvent("city-select", { detail: null, bubbles: true }));
    }
    clearTimeout(this.#timer);
    const q = this.input.value.trim();
    if (q.length < 2) {
      ++this.#request; // descarta busca em andamento
      return this.#show([]);
    }
    this.#timer = setTimeout(() => this.#search(q), 250);
  }

  async #search(q) {
    const mine = ++this.#request;
    try {
      const { cities } = await searchCities(q);
      if (mine === this.#request) this.#show(cities);
    } catch (e) {
      if (mine === this.#request) this.status.textContent = e.message;
    }
  }

  #show(cities) {
    this.list.replaceChildren(...cities.map((c, i) => h("li", {
      role: "option", id: `${this.input.id}-opt-${i}`, "aria-selected": "false", tabindex: "-1",
      onclick: () => this.#pick(c),
    }, h("strong", {}, c.name), " ", h("span", { class: "muted" },
      [c.admin1, c.country].filter(Boolean).join(", ")))));
    this.list.hidden = cities.length === 0;
    this.input.setAttribute("aria-expanded", String(cities.length > 0));
    this.status.textContent = this.input.value.trim().length >= 2 && !cities.length ? "Nenhuma cidade encontrada." : "";
    this.cities = cities;
    this.active = -1;
  }

  #keys(e) {
    if (this.list.hidden) return;
    const n = this.cities.length;
    if (e.key === "ArrowDown" || e.key === "ArrowUp") {
      e.preventDefault();
      this.active = (this.active + (e.key === "ArrowDown" ? 1 : n - 1)) % n;
      [...this.list.children].forEach((li, i) => li.setAttribute("aria-selected", String(i === this.active)));
      this.input.setAttribute("aria-activedescendant", `${this.input.id}-opt-${this.active}`);
    } else if (e.key === "Enter" && this.active >= 0) {
      e.preventDefault();
      this.#pick(this.cities[this.active]);
    } else if (e.key === "Escape") {
      this.#show([]);
    }
  }

  #pick(city) {
    clearTimeout(this.#timer);
    ++this.#request;
    this.#city = city;
    this.input.value = `${city.name}${city.admin1 ? `, ${city.admin1}` : ""} (${city.country_code})`;
    this.#show([]);
    this.input.removeAttribute("aria-activedescendant");
    this.dispatchEvent(new CustomEvent("city-select", { detail: city, bubbles: true }));
  }
}
customElements.define("city-search", CitySearch);

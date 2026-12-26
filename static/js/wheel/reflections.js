// Reflexões zodiacais em torno do eixo solsticial e seu ponto oposto.
import { norm } from "./geometry.js";

export const antiscia = (longitude) => norm(180 - longitude);
export const contraAntiscia = (longitude) => norm(antiscia(longitude) + 180);


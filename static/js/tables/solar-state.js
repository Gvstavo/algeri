// Distância mínima em longitude eclíptica, sem arredondar a posição exibida.
export function solarState(planet, sun) {
  if (planet.id === "sun" || !Number.isFinite(planet.longitude) || !Number.isFinite(sun?.longitude)) return null;
  const difference = Math.abs(planet.longitude - sun.longitude) % 360;
  const distance = Math.min(difference, 360 - difference);
  if (distance <= 17 / 60) return "cazimi";
  if (distance <= 8.5) return "combusto";
  return null;
}

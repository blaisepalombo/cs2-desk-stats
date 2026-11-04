/* Render the proposed 320x240 Home screen with the vendored Meteocons artwork.
 *
 * Usage:
 *   node tools/make_weather_preview.cjs <path-to-resvg-js> <output.png>
 */
const fs = require("fs");
const path = require("path");

const root = path.resolve(__dirname, "..");
const resvgPath = process.argv[2];
const output = process.argv[3] || path.join(root, ".build", "weather-home-preview.png");
if (!resvgPath) throw new Error("Pass the path to @resvg/resvg-js as the first argument");
const { Resvg } = require(resvgPath);

function inlineIcon(name, x, y, size) {
  const file = path.join(root, "assets", "meteocons", "line", `${name}.svg`);
  const source = fs.readFileSync(file, "utf8");
  const prefix = `${name}_${x}_${y}_`.replace(/[^a-z0-9_]/gi, "_");
  const body = source
    .replace(/^<svg[^>]*>/, "")
    .replace(/<\/svg>\s*$/, "")
    .replace(/id="([^"]+)"/g, (_, id) => `id="${prefix}${id}"`)
    .replace(/url\(#([^)]+)\)/g, (_, id) => `url(#${prefix}${id})`)
    .replace(/(href|xlink:href)="#([^"]+)"/g, (_, attr, id) => `${attr}="#${prefix}${id}"`);
  return `<g transform="translate(${x} ${y}) scale(${size / 128})">${body}</g>`;
}

function inlineWeatherIcon(name, x, y, size) {
  if (name !== "partly-cloudy-day") return inlineIcon(name, x, y, size);
  // The source icon's mask loses the sun when rasterized very small. Compose
  // the set's own sun and cloud artwork so the condition remains unmistakable.
  return `${inlineIcon("clear-day", x - size * 0.04, y - size * 0.08, size * 0.64)}
    ${inlineIcon("overcast", x + size * 0.15, y + size * 0.12, size * 0.82)}`;
}

const svg = `
<svg xmlns="http://www.w3.org/2000/svg" width="640" height="480" viewBox="0 0 320 240">
  <rect width="320" height="240" fill="#000"/>
  <g font-family="Barlow Condensed" font-weight="600">
    <text x="16" y="25" font-size="11" fill="#737b82" letter-spacing="1">HOME</text>
    <text x="304" y="25" font-size="11" fill="#737b82" letter-spacing=".5" text-anchor="end">MON · NOV 3</text>
    <rect x="16" y="40" width="288" height="1" fill="#20252a"/>

    <text x="134" y="115" font-size="66" font-weight="700" fill="#f1eee6" text-anchor="end">9</text>
    <text x="148" y="109" font-size="66" font-weight="700" fill="#f1eee6" text-anchor="middle">:</text>
    <text x="162" y="115" font-size="66" font-weight="700" fill="#f1eee6">4</text>
    <text x="197" y="115" font-size="66" font-weight="700" fill="#f1eee6">1</text>
    <text x="229" y="115" font-size="21" font-weight="700" fill="#9eabb6">PM</text>

    <rect x="16" y="130" width="288" height="1" fill="#20252a"/>
    <text x="24" y="177" font-size="13" font-weight="700" fill="#9eabb6" letter-spacing=".5">CLOUDY</text>
    <text x="24" y="197" font-size="10" fill="#737b82" letter-spacing=".4">H 47° · L 35°</text>
    ${inlineIcon("overcast", 132, 153, 56)}
    <text x="296" y="196" font-size="36" font-weight="700" fill="#f1eee6" text-anchor="end">43°</text>
  </g>
</svg>`;

fs.mkdirSync(path.dirname(output), { recursive: true });
const renderer = new Resvg(svg, {
  fitTo: { mode: "width", value: 640 },
  font: {
    fontFiles: [
      path.join(root, "fonts", "BarlowCondensed-SemiBold.ttf"),
      path.join(root, "fonts", "BarlowCondensed-Bold.ttf"),
    ],
    loadSystemFonts: false,
  },
});
fs.writeFileSync(output, renderer.render().asPng());
const icons = [
  ["clear-day", "CLEAR"], ["partly-cloudy-day", "PARTLY CLOUDY"],
  ["overcast", "CLOUDY"], ["rain", "RAIN"],
  ["snow", "SNOW"], ["thunderstorms", "STORM"], ["fog", "FOG"],
];
const cards = icons.map(([name, label], index) => {
  const col = index % 4;
  const row = Math.floor(index / 4);
  const x = 18 + col * 76;
  const y = 18 + row * 104;
  return `${inlineWeatherIcon(name, x + 10, y, 56)}
    <text x="${x + 38}" y="${y + 78}" text-anchor="middle" font-size="10" fill="#9eabb6" letter-spacing=".4">${label}</text>`;
}).join("\n");
const sheetSvg = `
<svg xmlns="http://www.w3.org/2000/svg" width="640" height="480" viewBox="0 0 320 240">
  <rect width="320" height="240" fill="#000"/>
  <text x="16" y="14" font-family="Barlow Condensed" font-size="10" font-weight="600" fill="#737b82" letter-spacing="1">PROPOSED WEATHER ICON SET</text>
  <g font-family="Barlow Condensed" font-weight="700">${cards}</g>
</svg>`;
const sheetOutput = path.join(path.dirname(output), "weather-icon-set-preview.png");
const sheetRenderer = new Resvg(sheetSvg, {
  fitTo: { mode: "width", value: 640 },
  font: {
    fontFiles: [
      path.join(root, "fonts", "BarlowCondensed-SemiBold.ttf"),
      path.join(root, "fonts", "BarlowCondensed-Bold.ttf"),
    ],
    loadSystemFonts: false,
  },
});
fs.writeFileSync(sheetOutput, sheetRenderer.render().asPng());
console.log(output);
console.log(sheetOutput);

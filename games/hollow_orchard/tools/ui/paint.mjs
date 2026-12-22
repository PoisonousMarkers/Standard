// Shared by icons.mjs and paper.mjs: paints SVG drawings into the PNGs of assets/ui/ with
// Chromium (through Playwright), so shapes get a watercolour wash, pooled edges and a loose
// brushed outline. No image services: the same source always gives the same picture.
//
//   node games/hollow_orchard/tools/ui/icons.mjs [name ...]     (nothing = all of them)
//
// Drawings use filters by id: url(#wash) for a painted, wobbly filled shape,
// url(#ink) for a loose brush line, url(#soft) for a blurred shadow or glow.
import { createRequire } from 'node:module';
import { mkdirSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import zlib from 'node:zlib';

const require = createRequire(import.meta.url);
const { chromium } = require('playwright');

export const OUT = join(dirname(fileURLToPath(import.meta.url)), '..', '..', 'assets', 'ui');

// Board 07's season colours, and the paper and ink every page uses.
export const C = {
    paper: '#f6ecd6', paperLight: '#fdf6e6', paperShade: '#e6d3ae', ink: '#3a2a1f', pencil: '#6e6a63',
    blossom: '#f4d6d9', blossomDeep: '#dd8f9c', leaf: '#4f7a3a', leafLight: '#9cc47a', bark: '#6b4a2f',
    gold: '#e2a72e', cream: '#f6e7c8', sky: '#8fb3c9', apple: '#c8452d', orange: '#d98e32', wood: '#a5764a',
    woodDark: '#7a5c3a', snow: '#e6e9ec', slate: '#8a97a0', copper: '#b87333', night: '#3e4a52',
};

const defs = (seed) => `<defs>
  <filter id="wash" x="-10%" y="-10%" width="120%" height="120%" color-interpolation-filters="sRGB">
    <feTurbulence type="fractalNoise" baseFrequency="0.012" numOctaves="3" seed="${seed}" result="big"/>
    <feDisplacementMap in="SourceGraphic" in2="big" scale="14" xChannelSelector="R" yChannelSelector="G" result="shape"/>
    <feTurbulence type="fractalNoise" baseFrequency="0.007 0.011" numOctaves="4" seed="${seed + 7}" result="n"/>
    <feColorMatrix in="n" type="matrix" values="0 0 0 0 0.20  0 0 0 0 0.10  0 0 0 0 0.05  1.1 0 0 0 -0.5" result="dark"/>
    <feComposite in="dark" in2="shape" operator="in" result="darkIn"/>
    <feColorMatrix in="n" type="matrix" values="0 0 0 0 1  0 0 0 0 0.97  0 0 0 0 0.86  0 1.5 0 0 -0.62" result="light"/>
    <feComposite in="light" in2="shape" operator="in" result="lightIn"/>
    <feGaussianBlur in="shape" stdDeviation="9" result="b"/>
    <feComposite in="shape" in2="b" operator="arithmetic" k1="0" k2="1" k3="-1" k4="0" result="rim0"/>
    <feColorMatrix in="rim0" type="matrix" values="0 0 0 0 0.24  0 0 0 0 0.13  0 0 0 0 0.07  0 0 0 0.75 0" result="rim"/>
    <feComposite in="rim" in2="shape" operator="in" result="rimIn"/>
    <feMerge><feMergeNode in="shape"/><feMergeNode in="lightIn"/><feMergeNode in="darkIn"/><feMergeNode in="rimIn"/></feMerge>
  </filter>
  <filter id="ink" x="-10%" y="-10%" width="120%" height="120%" color-interpolation-filters="sRGB">
    <feTurbulence type="fractalNoise" baseFrequency="0.012" numOctaves="3" seed="${seed}" result="big"/>
    <feDisplacementMap in="SourceGraphic" in2="big" scale="14" xChannelSelector="R" yChannelSelector="G" result="shape"/>
    <feTurbulence type="fractalNoise" baseFrequency="0.017" numOctaves="3" seed="${seed + 3}" result="n"/>
    <feColorMatrix in="n" type="matrix" values="0 0 0 0 0  0 0 0 0 0  0 0 0 0 0  0 0 3.4 0 -0.75" result="gaps"/>
    <feComposite in="shape" in2="gaps" operator="in"/>
  </filter>
  <filter id="soft" x="-40%" y="-40%" width="180%" height="180%"><feGaussianBlur stdDeviation="10"/></filter>
</defs>`;

let browser, page;
export async function open() {
    browser = await chromium.launch();
    page = await browser.newPage();
}
export async function close() { await browser.close(); }

// Paints `body` (SVG in a vw x vh view box) to assets/ui/<name>.png at w x h pixels.
export async function paint(name, { w, h, vw = 512, vh = vw * h / w, seed = 1 }, body) {
    const ss = 2; // painted at twice the size, then averaged down
    await page.setViewportSize({ width: w * ss, height: h * ss });
    await page.setContent(`<body style="margin:0;background:transparent"><svg xmlns="http://www.w3.org/2000/svg"
        width="${w * ss}" height="${h * ss}" viewBox="0 0 ${vw} ${vh}" style="display:block">${defs(seed)}${body}</svg>`);
    const shot = (await page.screenshot({ omitBackground: true })).toString('base64');
    const data = await page.evaluate(async ({ shot, w, h }) => {
        const img = new Image();
        img.src = 'data:image/png;base64,' + shot;
        await img.decode();
        const c = document.createElement('canvas');
        c.width = w, c.height = h;
        const g = c.getContext('2d');
        g.imageSmoothingQuality = 'high';
        g.drawImage(img, 0, 0, w, h);
        const d = g.getImageData(0, 0, w, h).data;
        let s = '';
        for (let i = 0; i < d.length; i += 32768) s += String.fromCharCode(...d.subarray(i, i + 32768));
        return btoa(s);
    }, { shot, w, h });
    const px = Buffer.from(data, 'base64');
    bleed(px, w, h);
    mkdirSync(OUT, { recursive: true });
    writeFileSync(join(OUT, name + '.png'), encodePng(px, w, h));
    console.log(name, w + 'x' + h);
}

// Gives clear pixels the colour of their neighbours, so scaled edges don't pick up black.
function bleed(px, w, h) {
    let edge = [];
    const known = new Uint8Array(w * h);
    for (let i = 0; i < w * h; ++i) if (px[i * 4 + 3] > 8) known[i] = 1, edge.push(i);
    if (!edge.length) return;
    while (edge.length) {
        const next = [];
        for (const i of edge) {
            const x = i % w, y = (i / w) | 0;
            for (const [dx, dy] of [[1, 0], [-1, 0], [0, 1], [0, -1]]) {
                const nx = x + dx, ny = y + dy, j = ny * w + nx;
                if (nx < 0 || ny < 0 || nx >= w || ny >= h || known[j]) continue;
                known[j] = 1;
                px[j * 4] = px[i * 4], px[j * 4 + 1] = px[i * 4 + 1], px[j * 4 + 2] = px[i * 4 + 2];
                next.push(j);
            }
        }
        edge = next;
    }
}

function encodePng(px, w, h) {
    const raw = Buffer.alloc((w * 4 + 1) * h);
    for (let y = 0; y < h; ++y) px.copy(raw, y * (w * 4 + 1) + 1, y * w * 4, (y + 1) * w * 4);
    const chunk = (type, data) => {
        const b = Buffer.concat([Buffer.from(type), data]);
        const len = Buffer.alloc(4), crc = Buffer.alloc(4);
        len.writeUInt32BE(data.length);
        crc.writeUInt32BE(zlib.crc32(b) >>> 0);
        return Buffer.concat([len, b, crc]);
    };
    const head = Buffer.alloc(13);
    head.writeUInt32BE(w, 0), head.writeUInt32BE(h, 4), head[8] = 8, head[9] = 6;
    return Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', head),
        chunk('IDAT', zlib.deflateSync(raw, { level: 9 })), chunk('IEND', Buffer.alloc(0))]);
}

// Runs the drawings named on the command line (or all): { name: [size options, svg] }.
export async function run(drawings) {
    const want = process.argv.slice(2);
    await open();
    for (const [name, [size, svg]] of Object.entries(drawings))
        if (!want.length || want.includes(name)) await paint(name, size, svg);
    await close();
}

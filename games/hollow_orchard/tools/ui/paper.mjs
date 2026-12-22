// The paper, wood and leather the Hollow Orchard interface is made of (see paint.mjs).
// Painted at 1.5 pixels per UI unit; the slices in src/OrchardUi.cpp are in these pixels.
import { run, C } from './paint.mjs';

// Paper: a deckled edge, faint fibres and blotches, a warm tan rim and a soft shadow under it.
const paper = (seed, { wobble = 9, rim = 7, stain = 0.9 } = {}) => `<defs>
  <filter id="paper" filterUnits="userSpaceOnUse" x="0" y="0" width="4000" height="4000" color-interpolation-filters="sRGB">
    <feTurbulence type="fractalNoise" baseFrequency="0.035" numOctaves="4" seed="${seed}" result="edge"/>
    <feDisplacementMap in="SourceGraphic" in2="edge" scale="${wobble}" xChannelSelector="R" yChannelSelector="G" result="shape"/>
    <feTurbulence type="fractalNoise" baseFrequency="0.006 0.009" numOctaves="4" seed="${seed + 1}" result="blot"/>
    <feColorMatrix in="blot" type="matrix" values="0 0 0 0 0.72  0 0 0 0 0.52  0 0 0 0 0.28  ${stain} 0 0 0 ${-0.4 * stain}" result="stain"/>
    <feComposite in="stain" in2="shape" operator="in" result="stainIn"/>
    <feTurbulence type="fractalNoise" baseFrequency="0.5 0.12" numOctaves="2" seed="${seed + 2}" result="fib"/>
    <feColorMatrix in="fib" type="matrix" values="0 0 0 0 0.45  0 0 0 0 0.32  0 0 0 0 0.18  0 0.55 0 0 -0.25" result="fibre"/>
    <feComposite in="fibre" in2="shape" operator="in" result="fibreIn"/>
    <feGaussianBlur in="shape" stdDeviation="${rim}" result="b"/>
    <feComposite in="shape" in2="b" operator="arithmetic" k2="1" k3="-1" result="r0"/>
    <feColorMatrix in="r0" type="matrix" values="0 0 0 0 0.55  0 0 0 0 0.36  0 0 0 0 0.17  0 0 0 0.85 0" result="r1"/>
    <feComposite in="r1" in2="shape" operator="in" result="rimIn"/>
    <feGaussianBlur in="shape" stdDeviation="6" result="s0"/>
    <feOffset in="s0" dy="5" result="s1"/>
    <feColorMatrix in="s1" type="matrix" values="0 0 0 0 0.16  0 0 0 0 0.09  0 0 0 0 0.04  0 0 0 0.42 0" result="shadow"/>
    <feMerge><feMergeNode in="shadow"/><feMergeNode in="shape"/><feMergeNode in="stainIn"/><feMergeNode in="fibreIn"/><feMergeNode in="rimIn"/></feMerge>
  </filter>
  <filter id="shade" x="-20%" y="-20%" width="140%" height="150%"><feGaussianBlur stdDeviation="6"/></filter>
</defs>`;

const stitches = (x, y, w, h, r, colour, opacity = 0.55) => `<rect x="${x}" y="${y}" width="${w}" height="${h}" rx="${r}" fill="none"
    stroke="${colour}" stroke-width="3" stroke-dasharray="13 9" stroke-linecap="round" opacity="${opacity}"/>`;

const shadow = (x, y, w, h, r, o = 0.4) => `<rect x="${x}" y="${y + 6}" width="${w}" height="${h}" rx="${r}" fill="#26160b" opacity="${o}" filter="url(#shade)"/>`;

function grain(x, y, w, h, n, colour, opacity) {
    let s = '';
    for (let i = 0; i < n; ++i) {
        const yy = y + (i + 0.6) * h / n, k = (i % 3 - 1) * 4;
        s += `<path d="M${x} ${yy} C${x + w * 0.3} ${yy + k} ${x + w * 0.6} ${yy - k} ${x + w} ${yy + k * 0.5}"/>`;
    }
    return `<g fill="none" stroke="${colour}" stroke-width="2.5" opacity="${opacity}">${s}</g>`;
}

const wood = (base, light) => (w, h) => paper(5) + shadow(14, 12, w - 28, h - 30, 20) +
    `<g filter="url(#wash)"><rect x="14" y="12" width="${w - 28}" height="${h - 30}" rx="20" fill="${base}"/></g>
     <rect x="18" y="16" width="${w - 36}" height="${h - 38}" rx="17" fill="${base}" opacity="0.45"/>
     <rect x="24" y="19" width="${w - 48}" height="7" rx="3.5" fill="${light}" opacity="0.55"/>` +
    grain(26, 22, w - 52, h - 50, 5, '#3f2612', 0.28) +
    `<g filter="url(#ink)"><rect x="0" y="0" width="${w}" height="${h}" fill="none"/>
     <rect x="14" y="12" width="${w - 28}" height="${h - 30}" rx="20" fill="none" stroke="${C.ink}" stroke-width="5"/></g>`;

const page = (x, y, w, h) => `<g filter="url(#paper)"><rect x="${x}" y="${y}" width="${w}" height="${h}" rx="10" fill="${C.paper}"/></g>`;

// The open almanac: a leather cover, the edges of the pages below, two pages and the gutter.
function book(w, h) {
    const m = 26, mid = w / 2;
    let edges = '';
    for (let i = 4; i >= 1; --i)
        edges += `<rect x="${m + 26 - i * 4}" y="${m + 18 + i * 2}" width="${w - 2 * (m + 26) + i * 8}" height="${h - 2 * (m + 18)}" rx="10"
            fill="${i % 2 ? '#e2cda4' : '#cdb284'}"/>`;
    const leaf = (l) => {
        const a = l ? m + 30 : mid, b = l ? mid : w - m - 30, t = m + 16, u = h - m - 22;
        return `<path d="M${a} ${t + 8} Q${(a + b) / 2} ${t - 8} ${b} ${t + 8} L${b} ${u + 6} Q${(a + b) / 2} ${u - 8} ${a} ${u + 6} Z" fill="${C.paper}"/>`;
    };
    return paper(21, { wobble: 5, rim: 16, stain: 0.45 }) + `
    <linearGradient id="gutter"><stop offset="0" stop-color="#5a3a1c" stop-opacity="0"/><stop offset="0.5" stop-color="#4a2d14" stop-opacity="0.5"/>
        <stop offset="1" stop-color="#5a3a1c" stop-opacity="0"/></linearGradient>` +
        shadow(m, m, w - 2 * m, h - 2 * m, 26, 0.55) + shadow(m, m + 8, w - 2 * m, h - 2 * m, 26, 0.35) +
        `<g filter="url(#wash)"><rect x="${m}" y="${m}" width="${w - 2 * m}" height="${h - 2 * m}" rx="26" fill="#8a4a2c"/></g>` +
        stitches(m + 11, m + 9, w - 2 * m - 22, h - 2 * m - 18, 18, '#f0cf98', 0.7) + edges +
        `<g filter="url(#paper)">${leaf(true)}${leaf(false)}</g>
        <rect x="${mid - 60}" y="${m + 22}" width="120" height="${h - 2 * m - 42}" fill="url(#gutter)"/>
        <g filter="url(#wash)"><path d="M${mid - 17} ${m - 8} h34 v190 l-17 -20 l-17 20 Z" fill="${C.apple}"/></g>`;
}

await run({
    // Pinned or laid down: HUD tags, the caption, the prompt.
    paper_tag: [{ w: 300, h: 150, vw: 300 }, paper(3) + page(16, 14, 268, 116) + stitches(28, 26, 244, 92, 12, C.woodDark, 0.45)],
    paper_strip: [{ w: 420, h: 110, vw: 420 }, paper(11, { wobble: 13, rim: 6 }) +
        `<g filter="url(#paper)"><path d="M18 16 L402 12 L392 34 L404 56 L394 90 L20 94 L30 66 L16 44 Z" fill="${C.paper}"/></g>`],
    paper_page: [{ w: 900, h: 720, vw: 900 }, paper(7, { wobble: 11, rim: 26, stain: 0.45 }) + page(22, 18, 856, 672)],
    keycap: [{ w: 72, h: 78, vw: 72 }, paper(2) + `<rect x="8" y="12" width="56" height="58" rx="13" fill="#8a6a44"/>
        <rect x="8" y="12" width="56" height="58" rx="13" fill="none" stroke="${C.ink}" stroke-width="4"/><rect x="8" y="7" width="56" height="55" rx="13" fill="${C.paperLight}"/><rect x="8" y="7" width="56" height="55" rx="13" fill="none" stroke="${C.ink}" stroke-width="4"/>`],
    wood_button: [{ w: 330, h: 108, vw: 330 }, wood('#a8733f', '#e5bd85')(330, 108)],
    belt: [{ w: 480, h: 168, vw: 480 }, paper(4) + shadow(14, 14, 452, 128, 28) +
        `<g filter="url(#wash)"><rect x="14" y="14" width="452" height="128" rx="28" fill="#93572f"/></g>
        <rect x="18" y="18" width="444" height="120" rx="25" fill="#93572f" opacity="0.55"/>` +
        stitches(27, 26, 426, 104, 18, '#f3d7a4', 0.8) +
        `<g filter="url(#ink)"><rect width="480" height="168" fill="none"/><rect x="14" y="14" width="452" height="128" rx="28" fill="none" stroke="${C.ink}" stroke-width="5"/></g>`],
    pocket: [{ w: 132, h: 132, vw: 132 }, `<rect x="8" y="8" width="116" height="116" rx="24" fill="#4a2a14" opacity="0.38"/>`],
    patch: [{ w: 132, h: 132, vw: 132 }, paper(9, { wobble: 6, rim: 6 }) + `<g filter="url(#paper)"><rect x="10" y="8" width="112" height="112" rx="26" fill="${C.paperLight}"/></g>` +
        stitches(19, 17, 94, 94, 18, C.apple, 0.75)],
    tack: [{ w: 60, h: 66, vw: 60 }, paper(6) + shadow(16, 22, 30, 28, 15, 0.45) + `<circle cx="29" cy="26" r="17" fill="${C.apple}" stroke="${C.ink}" stroke-width="3.5"/>
        <ellipse cx="23" cy="20" rx="6" ry="4.5" fill="#f7cbb6" opacity="0.85"/>`],
    book: [{ w: 1440, h: 930, vw: 1440 }, book(1440, 930)],
});

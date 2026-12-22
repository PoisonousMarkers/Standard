// Paints the pictures of Hollow Orchard's interface into assets/ui/: season emblems, tools,
// the sun, moon and hills of the day strip, blossom boughs, and the almanac's pencil
// sketches. See paint.mjs for how to run it and what the filters do.
import { run, C } from './paint.mjs';

// --- Small drawing helpers -----------------------------------------------------------------

function rng(seed) {
    let s = seed >>> 0;
    return () => {
        s = (s + 0x6d2b79f5) >>> 0;
        let t = Math.imul(s ^ (s >>> 15), 1 | s);
        t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
        return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
    };
}
const f = (v) => (Math.round(v * 10) / 10).toString();
// Filters are sized from the drawing's bounds, which leave out stroke widths (and are empty for
// a level line), so strokes bring this unseen box along.
const room = '<rect x="-320" y="-320" width="1000" height="1000" fill="none" stroke="none"/>';
const wash = (inner, more = '') => `<g filter="url(#wash)" ${more}>${inner}</g>`;
const ink = (inner, width = 14, colour = C.ink) =>
    `<g filter="url(#ink)" fill="none" stroke="${colour}" stroke-width="${width}" stroke-linecap="round" stroke-linejoin="round">${room}${inner}</g>`;
const fillPath = (d, fill, more = '') => `<path d="${d}" fill="${fill}" ${more}/>`;
const linePath = (d, more = '') => `<path d="${d}" ${more}/>`;
const dot = (x, y, r, fill, more = '') => `<circle cx="${f(x)}" cy="${f(y)}" r="${f(r)}" fill="${fill}" ${more}/>`;
const oval = (x, y, rx, ry, fill, more = '') => `<ellipse cx="${f(x)}" cy="${f(y)}" rx="${f(rx)}" ry="${f(ry)}" fill="${fill}" ${more}/>`;
const at = (x, y, rot, s, inner) => `<g transform="translate(${f(x)} ${f(y)}) rotate(${f(rot)}) scale(${s})">${inner}</g>`;
// A flat colour with an outline round the whole shape.
const shape = (d, fill, width = 14) => wash(fillPath(d, fill)) + ink(linePath(d), width);
// A thick rounded stroke with an outline (fingers, handles).
const limbs = (list, fill, edge = 26) =>
    ink(list.map(([d, w]) => linePath(d, `stroke-width="${w + edge}"`)).join('')) +
    wash(room + `<g fill="none" stroke="${fill}" stroke-linecap="round" stroke-linejoin="round">${list.map(([d, w]) => linePath(d, `stroke-width="${w}"`)).join('')}</g>`);

const gradients = `<defs>
  <linearGradient id="petal" x1="0" y1="1" x2="0" y2="0"><stop offset="0" stop-color="#f7e3d8"/><stop offset="0.45" stop-color="#fdf3ee"/><stop offset="1" stop-color="#eeb6bf"/></linearGradient>
  <linearGradient id="petalPale" x1="0" y1="1" x2="0" y2="0"><stop offset="0" stop-color="#f3dccb"/><stop offset="0.5" stop-color="#fdf6f0"/><stop offset="1" stop-color="#f6d8da"/></linearGradient>
  <linearGradient id="petalOld" x1="0" y1="1" x2="0" y2="0"><stop offset="0" stop-color="#dcc3a0"/><stop offset="1" stop-color="#e2bfae"/></linearGradient>
  <radialGradient id="appleRed" cx="0.38" cy="0.34" r="0.75"><stop offset="0" stop-color="#e27a4b"/><stop offset="0.45" stop-color="${C.apple}"/><stop offset="1" stop-color="#97301f"/></radialGradient>
  <radialGradient id="appleGreen" cx="0.38" cy="0.34" r="0.75"><stop offset="0" stop-color="#d9e09a"/><stop offset="0.5" stop-color="#a9c46a"/><stop offset="1" stop-color="#7a9a45"/></radialGradient>
</defs>`;

function blossom(x, y, r, rot, { fill = 'url(#petal)', line = C.ink, w = r * 0.075, squash = 1, tilt = 0, centre = true } = {}) {
    const p = `M0 0 C${f(-0.52 * r)} ${f(-0.18 * r)} ${f(-0.72 * r)} ${f(-0.86 * r)} ${f(-0.2 * r)} ${f(-r)} Q0 ${f(-0.99 * r)} ${f(0.05 * r)} ${f(-0.88 * r)} Q${f(0.12 * r)} ${f(-1.02 * r)} ${f(0.3 * r)} ${f(-0.95 * r)} C${f(0.7 * r)} ${f(-0.78 * r)} ${f(0.5 * r)} ${f(-0.18 * r)} 0 0Z`;
    let petals = '', stamens = '';
    for (let i = 0; i < 5; ++i) {
        petals += `<path d="${p}" transform="rotate(${72 * i})" fill="${fill}" stroke="${line}" stroke-width="${f(w)}" stroke-linejoin="round"/>` +
            `<path d="M0 ${f(-0.3 * r)} L0 ${f(-0.62 * r)}" transform="rotate(${72 * i + 5})" stroke="${C.blossomDeep}" stroke-opacity="0.55" stroke-width="${f(w * 0.8)}" stroke-linecap="round"/>`;
    }
    if (centre) {
        for (let i = 0; i < 9; ++i) {
            const a = i * 40 * Math.PI / 180, l = r * (i % 2 ? 0.42 : 0.33);
            stamens += `<path d="M0 0 L${f(Math.cos(a) * l)} ${f(Math.sin(a) * l)}" stroke="#b9863a" stroke-width="${f(w * 0.6)}"/>` + dot(Math.cos(a) * l, Math.sin(a) * l, r * 0.065, C.gold);
        }
        stamens += dot(0, 0, r * 0.15, '#a9b85c');
    }
    return `<g transform="translate(${f(x)} ${f(y)}) rotate(${f(tilt)}) scale(1 ${squash}) rotate(${f(rot)})">${petals}${stamens}</g>`;
}

function bud(x, y, r, rot, line = C.ink) {
    return at(x, y, rot, 1, `<path d="M0 0 L0 ${f(r * 1.6)}" stroke="${C.leaf}" stroke-width="${f(r * 0.22)}" stroke-linecap="round"/>` +
        `<path d="M0 ${f(r * 0.7)} C${f(-r)} ${f(r * 0.4)} ${f(-r * 0.8)} ${f(-r)} 0 ${f(-r)} C${f(r * 0.8)} ${f(-r)} ${f(r)} ${f(r * 0.4)} 0 ${f(r * 0.7)}Z" fill="#e7a3ae" stroke="${line}" stroke-width="${f(r * 0.14)}"/>` +
        `<path d="M${f(-r * 0.6)} ${f(r * 0.1)} L0 ${f(r * 0.8)} L${f(r * 0.6)} ${f(r * 0.1)} L0 ${f(r * 0.45)}Z" fill="${C.leaf}"/>`);
}

const leafD = (l, w = 0.32) => `M0 0 C${f(l * 0.2)} ${f(-l * w)} ${f(l * 0.7)} ${f(-l * w * 1.1)} ${f(l)} ${f(l * 0.04)} C${f(l * 0.7)} ${f(l * w * 0.95)} ${f(l * 0.25)} ${f(l * w * 0.9)} 0 0Z`;
function leaf(x, y, l, rot, { fill = C.leaf, light = C.leafLight, line = C.ink, w = l * 0.045, fat = 0.32 } = {}) {
    return at(x, y, rot, 1, `<path d="${leafD(l, fat)}" fill="${fill}"/>` +
        `<path d="M0 0 C${f(l * 0.2)} ${f(-l * fat)} ${f(l * 0.7)} ${f(-l * fat * 1.1)} ${f(l)} ${f(l * 0.04)} Q${f(l * 0.5)} ${f(-l * 0.04)} 0 0Z" fill="${light}" opacity="0.6"/>` +
        `<path d="${leafD(l, fat)}" fill="none" stroke="${line}" stroke-width="${f(w)}" stroke-linejoin="round"/>` +
        `<path d="M${f(l * 0.05)} 0 Q${f(l * 0.5)} ${f(-l * 0.04)} ${f(l * 0.86)} ${f(l * 0.03)}" fill="none" stroke="${line}" stroke-opacity="0.6" stroke-width="${f(w * 0.7)}"/>`);
}

const appleD = 'M0 -62 C-46 -100 -112 -66 -106 10 C-100 84 -46 122 0 102 C46 122 100 84 106 10 C112 -66 46 -100 0 -62Z';
function apple(x, y, s, rot = 0, { fill = 'url(#appleRed)', line = C.ink, w = 13, stem = true } = {}) {
    return at(x, y, rot, s, `<path d="${appleD}" fill="${fill}" stroke="${line}" stroke-width="${w}" stroke-linejoin="round"/>` +
        `<path d="M-68 -26 C-64 -46 -50 -56 -36 -56" fill="none" stroke="${C.paperLight}" stroke-opacity="0.8" stroke-width="13" stroke-linecap="round"/>` +
        (stem ? `<path d="M0 -58 C0 -86 6 -104 18 -122" fill="none" stroke="${line}" stroke-width="${w * 1.1}" stroke-linecap="round"/>` : ''));
}

// A limb that thins along a cubic curve: p = [x0,y0, x1,y1, x2,y2, x3,y3].
function bez(p, t) {
    const u = 1 - t, a = u * u * u, b = 3 * u * u * t, c = 3 * u * t * t, d = t * t * t;
    return [a * p[0] + b * p[2] + c * p[4] + d * p[6], a * p[1] + b * p[3] + c * p[5] + d * p[7]];
}
function taper(p, w0, w1, rand) {
    const l = [], r = [], n = 18;
    for (let i = 0; i <= n; ++i) {
        const t = i / n, [x, y] = bez(p, t), [x2, y2] = bez(p, Math.min(1, t + 0.01)), [x1, y1] = bez(p, Math.max(0, t - 0.01));
        const dx = x2 - x1, dy = y2 - y1, len = Math.hypot(dx, dy) || 1, w = (w0 + (w1 - w0) * t) * 0.5 * (0.88 + rand() * 0.24);
        l.push([x - dy / len * w, y + dx / len * w]);
        r.unshift([x + dy / len * w, y - dx / len * w]);
    }
    return 'M' + [...l, ...r].map(([x, y]) => f(x) + ' ' + f(y)).join(' L') + 'Z';
}

// --- Seasons -------------------------------------------------------------------------------

const spring = gradients + wash(leaf(300, 300, 190, 38, { w: 13 }) + leaf(205, 320, 180, 148, { w: 13 })) + wash(blossom(254, 236, 205, -8, { w: 14 }));

const summer = gradients +
    ink(linePath('M96 78 C180 92 250 130 292 206', 'stroke-width="20"') + linePath('M286 196 C292 216 292 226 288 246'), 14, C.bark) +
    wash(leaf(150, 92, 190, 96, { w: 13, fat: 0.36 })) + wash(leaf(216, 116, 210, -22, { w: 13, fat: 0.34 })) + wash(leaf(284, 184, 180, 22, { w: 13, fat: 0.36 })) +
    wash(apple(280, 352, 1.1, 6, { fill: 'url(#appleGreen)', w: 13, stem: false }));

const autumn = gradients +
    wash(apple(244, 292, 1.62, -4, { w: 9.5 })) +
    wash(leaf(270, 128, 200, -24, { fill: C.orange, light: '#f0bd62', w: 13, fat: 0.36 }));

const flake = (x, y, r, w) => ink([0, 60, 120].map((a) => `<g transform="translate(${x} ${y}) rotate(${a})">` +
    linePath(`M0 ${-r} L0 ${r}`) + [1, -1].map((s) => linePath(`M${-r * 0.3} ${-s * r * 0.86} L0 ${-s * r * 0.56} L${r * 0.3} ${-s * r * 0.86}`)).join('') + '</g>').join(''), w, '#5f7f95');
const winter = ink(linePath('M52 420 C140 380 200 300 300 262', 'stroke-width="52"') + linePath('M182 330 C178 260 150 210 122 172', 'stroke-width="38"') +
        linePath('M292 264 C350 250 400 262 452 236', 'stroke-width="36"') + linePath('M236 296 C290 330 330 340 372 384', 'stroke-width="32"')) +
    wash(`<g fill="none" stroke="#8d6845" stroke-linecap="round"><path d="M56 420 C140 380 200 300 300 262" stroke-width="30"/><path d="M182 330 C178 260 150 210 122 172" stroke-width="18"/><path d="M292 264 C350 250 400 262 452 236" stroke-width="17"/><path d="M236 296 C290 330 330 340 372 384" stroke-width="14"/></g>`) +
    wash(`<path d="M84 392 C130 372 190 306 226 282 C250 262 290 238 306 252 C296 272 250 280 226 306 C190 340 130 396 84 392Z M318 250 C350 232 410 246 440 230 C436 250 380 256 350 262 C330 264 312 262 318 250Z M118 176 C124 160 142 172 150 196 C162 226 176 256 172 276 C156 262 130 216 118 176Z" fill="#f8fafa" stroke="#9fb1bd" stroke-width="8"/>`) +
    flake(352, 134, 104, 20);

// --- Tools ---------------------------------------------------------------------------------

const glove = '#a3925a', gloveDark = '#7c6c3f';
const fingers = [['M212 300 C198 230 186 180 176 122', 58], ['M254 290 C252 220 250 150 250 84', 60], ['M298 296 C306 230 316 170 326 110', 57], ['M330 316 C350 260 368 220 390 178', 50], ['M206 372 C160 350 126 306 92 268', 62]];
const palm = 'M190 290 C230 262 310 262 350 300 C362 340 356 380 344 414 L196 414 C182 376 180 330 190 290Z';
const hands = ink(linePath(palm, 'stroke-width="28"') + fingers.map(([d, w]) => linePath(d, `stroke-width="${w + 28}"`)).join('')) +
    wash(room + `<g fill="none" stroke="${glove}" stroke-linecap="round">${fingers.map(([d, w]) => linePath(d, `stroke-width="${w}"`)).join('')}</g><path d="${palm}" fill="${glove}"/>` +
        `<path d="M320 300 C346 300 350 350 336 404 L286 410 C316 380 326 340 320 300Z" fill="${gloveDark}" opacity="0.55"/>` +
        `<g fill="none" stroke="#c8b980" stroke-width="13" stroke-linecap="round" opacity="0.85"><path d="M164 134 L172 176"/><path d="M236 92 L237 140"/><path d="M312 120 L306 158"/><path d="M96 262 L122 292"/></g>`) +
    ink(linePath('M234 296 L236 340') + linePath('M276 292 L276 338') + linePath('M314 304 L310 342'), 10, '#5b4c2b') +
    shape('M178 402 C230 420 310 420 362 400 L380 474 C318 494 222 494 162 476Z', '#8a5f3c') +
    ink(linePath('M186 446 C240 460 306 460 356 444', 'stroke-dasharray="20 20"'), 8, C.cream);

const handleL = 'M-14 34 C-54 84 -92 140 -84 232', handleR = 'M14 34 C62 78 104 136 100 226';
const bladeA = 'M-34 30 C-58 -36 -88 -120 -70 -222 C-12 -168 34 -88 38 4 C36 30 0 48 -34 30Z';
const bladeB = 'M34 34 C76 -20 112 -84 102 -158 C98 -172 82 -170 78 -156 C70 -98 28 -52 -24 -14 C-30 20 4 44 34 34Z';
const shears = `<g transform="translate(246 244) rotate(-42) scale(0.86) translate(-256 -256)"><g transform="translate(256 256)">` +
    ink(linePath('M-62 124 L-34 92 L-20 142 L2 92 L18 142 L38 92 L62 124'), 13, C.ink) +
    shape(bladeB, '#77848c') + limbs([[handleL, 48]], C.apple, 28) + limbs([[handleR, 48]], C.apple, 28) +
    wash(`<g fill="none" stroke="#e98a63" stroke-width="13" stroke-linecap="round" opacity="0.9"><path d="M-72 110 C-90 146 -98 176 -96 208"/><path d="M62 96 C84 128 92 160 92 190"/></g>`) +
    shape(bladeA, '#b9c4c9') +
    wash(fillPath('M-62 -196 C-20 -148 14 -84 22 -20 C0 -70 -40 -130 -66 -160Z', '#eef2f0')) +
    shape('M-24 8 A24 24 0 1 0 24 8 A24 24 0 1 0 -24 8Z', C.gold, 11) + '</g></g>';

const canBody = 'M176 214 L372 214 C382 280 392 350 396 424 C330 444 220 444 156 424 C160 350 166 280 176 214Z';
const can = limbs([['M206 206 C214 92 330 88 344 204', 18]], '#8f9ca3', 26) + limbs([['M372 236 C468 220 480 330 392 372', 20]], '#8f9ca3', 26) +
    shape('M170 398 C132 372 112 290 92 212 L128 200 C142 262 156 296 182 318Z', '#8f9ca3') +
    shape(canBody, '#a9b4b9') +
    wash(fillPath('M320 220 L370 220 C380 290 388 350 392 420 C362 430 340 432 314 432 C334 360 332 290 320 220Z', '#7d8a92') +
        fillPath('M196 236 L222 236 C212 300 208 360 208 412 L178 408 C182 346 188 290 196 236Z', '#dfe5e4') + oval(268, 330, 30, 20, '#8d9aa1', 'transform="rotate(-18 268 330)"')) +
    ink(linePath('M172 262 C240 276 312 276 378 260') + linePath('M160 392 C230 410 326 410 394 390'), 10, '#59636b') +
    shape('M44 208 C40 196 48 184 60 176 L112 150 C130 146 138 158 138 170 L130 206 C110 220 66 226 44 208Z', C.copper) +
    wash(fillPath('M58 188 L110 162 L118 172 L62 200Z', C.gold));

// --- What you carry ------------------------------------------------------------------------

const weave = (() => {
    let s = '';
    for (let r = 0; r < 4; ++r)
        for (let i = 0; i < 6; ++i) {
            const y = 292 + r * 42, k = (y - 270) * 0.16, x0 = 84 + k, step = (344 - 2 * k) / 6, x = x0 + step * i + (r % 2 ? step * 0.5 : 0);
            if (x + step * 0.8 < 430 - k) s += linePath(`M${f(x + 6)} ${y} q${f(step * 0.35)} -14 ${f(step * 0.72)} 0`);
        }
    return s;
})();
const basket = gradients + limbs([['M104 262 C112 40 400 40 408 262', 18]], '#b98a55', 28) +
    wash(apple(176, 214, 0.72, -14)) + wash(apple(338, 212, 0.74, 12)) + wash(apple(256, 196, 0.82, 2)) +
    shape('M76 262 L436 262 C426 340 412 400 392 452 C310 474 202 474 120 452 C100 400 86 340 76 262Z', '#c2935c') +
    ink(weave, 15, '#7d5430') + limbs([['M80 262 C190 280 322 280 432 262', 26]], '#d5aa70', 26);

const crate = gradients + wash(apple(140, 186, 0.78, -12)) + wash(apple(372, 186, 0.78, 14)) + wash(apple(256, 166, 0.86, 0)) + wash(apple(200, 214, 0.7, 8, { stem: false })) + wash(apple(318, 214, 0.7, -8, { stem: false })) +
    fillPath('M60 240 H452 V450 H60Z', '#4a3322') +
    [[238, '#c39360'], [316, '#b5834f'], [394, '#c39360']].map(([y, c]) => shape(`M44 ${y} C180 ${y - 6} 330 ${y + 6} 468 ${y} L466 ${y + 62} C330 ${y + 68} 180 ${y + 56} 46 ${y + 62}Z`, c, 13)).join('') +
    shape('M62 226 L112 226 L112 470 L62 470Z', '#a5764a', 13) + shape('M400 226 L450 226 L450 470 L400 470Z', '#a5764a', 13) +
    [[87, 268], [87, 346], [87, 424], [425, 268], [425, 346], [425, 424]].map(([x, y]) => dot(x, y, 9, C.ink)).join('');

const dropD = 'M256 42 C300 140 412 220 412 330 C412 420 342 474 256 474 C170 474 100 420 100 330 C100 220 212 140 256 42Z';
const drop = wash(fillPath(dropD, '#6d9dba') + fillPath('M330 250 C380 320 372 420 280 452 C340 400 350 330 330 250Z', '#4c7c9c')) +
    ink(linePath(dropD), 26) + wash(linePath('M160 336 C160 300 180 272 204 246', `fill="none" stroke="${C.paperLight}" stroke-width="32" stroke-linecap="round"`));
const dropEmpty = fillPath(dropD, C.pencil, 'opacity="0.12" filter="url(#wash)"') + ink(linePath(dropD), 20, '#8d8472');

// --- The day -------------------------------------------------------------------------------

const rays = Array.from({ length: 12 }, (_, i) => {
    const a = (i * 30 + (i % 3) * 3) * Math.PI / 180, r0 = 158, r1 = i % 2 ? 206 : 232;
    return linePath(`M${f(256 + Math.cos(a) * r0)} ${f(256 + Math.sin(a) * r0)} L${f(256 + Math.cos(a) * r1)} ${f(256 + Math.sin(a) * r1)}`);
}).join('');
const circle = (x, y, r) => `M${x - r} ${y} A${r} ${r} 0 1 0 ${x + r} ${y} A${r} ${r} 0 1 0 ${x - r} ${y}Z`;
const sun = ink(rays, 38, C.ink) + ink(rays, 20, C.orange) + wash(fillPath(circle(256, 256, 122), '#eeb440') + oval(226, 222, 62, 54, '#f8d680')) + ink(linePath(circle(256, 256, 122)), 18);
const moonD = 'M300 52 C160 60 70 160 82 282 C94 410 220 478 336 440 C372 428 400 406 420 378 C300 396 222 330 218 226 C216 152 250 90 300 52Z';
const star = 'M396 122 L414 170 L464 178 L426 210 L438 260 L396 232 L354 260 L366 210 L328 178 L378 170Z';
const moon = shape(moonD, '#f4e3b8', 20) + wash(fillPath('M120 270 C130 380 230 450 330 424 C240 410 160 350 150 230Z', '#d9bd84')) + shape(star, '#f2cf78', 15);

const tinyTree = (x, y, r, c) => `<path d="M${x} ${y} L${x} ${y - r * 1.3}" stroke="${C.bark}" stroke-width="${f(r * 0.32)}" stroke-linecap="round"/>` + dot(x, y - r * 1.7, r, c) + dot(x - r * 0.3, y - r * 2, r * 0.5, '#fff6df', 'opacity="0.28"');
const hills = `<defs><linearGradient id="fade"><stop offset="0" stop-color="#000"/><stop offset="0.16" stop-color="#fff"/><stop offset="0.84" stop-color="#fff"/><stop offset="1" stop-color="#000"/></linearGradient><mask id="ends"><rect width="1320" height="360" fill="url(#fade)"/></mask></defs><g mask="url(#ends)">` +
    wash(fillPath('M-60 420 L-60 210 C120 110 300 90 480 180 C640 260 760 130 960 110 C1140 96 1260 160 1400 220 L1400 420Z', '#a9bfa0')) +
    wash(fillPath('M-60 420 L-60 290 C160 280 300 200 470 196 C680 190 800 300 1000 260 C1160 226 1260 230 1400 280 L1400 420Z', '#8bae67')) +
    wash([[250, 246], [314, 226], [380, 212], [446, 204], [512, 206], [578, 216]].map(([x, y]) => tinyTree(x, y + 10, 22, '#5f8a45')).join('')) +
    wash('<path d="M838 226 L838 172 L946 172 L946 226Z" fill="#c9b99a"/><path d="M822 178 L852 130 L934 130 L962 178Z" fill="#7b7f86"/><path d="M912 136 L912 104 L932 104 L932 140Z" fill="#a08f78"/><path d="M882 228 L882 192 L902 192 L902 228Z" fill="#c8452d"/><path d="M852 190 h16 v16 h-16Z M918 190 h16 v16 h-16Z" fill="#f2cf78"/>') +
    ink(linePath('M838 226 L838 178 M946 178 L946 226 M822 178 L852 130 L934 130 L962 178Z M912 130 L912 104 L932 104 L932 130'), 6) +
    wash(fillPath('M-60 420 L-60 340 C200 360 420 270 660 268 C900 262 1060 330 1400 300 L1400 420Z', '#5f8f45')) +
    wash([[700, 280], [776, 284], [1010, 306], [1090, 310], [1170, 312], [180, 336]].map(([x, y]) => tinyTree(x, y + 10, 26, '#42692f')).join('')) + '</g>';

// --- Prompts, Burr -------------------------------------------------------------------------

const mouseD = 'M256 34 C350 34 398 100 398 190 L398 330 C398 424 340 480 256 480 C172 480 114 424 114 330 L114 190 C114 100 162 34 256 34Z';
const mouse = (left) => {
    const b = left ? 'M250 40 C166 40 120 100 120 190 L120 226 L250 226Z' : 'M262 40 C346 40 392 100 392 190 L392 226 L262 226Z';
    return wash(fillPath(mouseD, C.paper)) + wash(fillPath(b, C.apple)) + ink(linePath(mouseD) + linePath('M116 228 L396 228 M256 40 L256 228'), 24) +
        ink(linePath('M256 110 L256 156', 'stroke-width="44"')) + ink(linePath('M256 116 L256 150', `stroke="${C.cream}" stroke-width="18"`));
};


// A shaggy outline: tufts round an ellipse, longer where len says so.
function fur(cx, cy, rx, ry, n, amp, seed, len = () => 1) {
    const r = rng(seed);
    let d = '';
    for (let i = 0; i < n; ++i) {
        const a = i / n * Math.PI * 2 - Math.PI / 2, b = (i + 1) / n * Math.PI * 2 - Math.PI / 2, m = a + (b - a) * 0.72;
        const k = 1 + amp * (0.6 + r() * 0.7) * len(m);
        const p = (t, s) => f(cx + Math.cos(t) * rx * s) + ' ' + f(cy + Math.sin(t) * ry * s);
        if (!i) d = 'M' + p(a, 1);
        d += ` Q${p(a + (b - a) * 0.3, 1 + amp * 0.75)} ${p(m, k)} Q${p(m + (b - m) * 0.3, 1.02)} ${p(b, 1)}`;
    }
    return d + 'Z';
}
const furHead = fur(256, 262, 142, 146, 17, 0.17, 5, (a) => 0.7 + 0.5 * Math.max(0, Math.sin(a)));
const furMuzzle = fur(256, 344, 88, 78, 13, 0.2, 9, (a) => 0.55 + 0.9 * Math.max(0, Math.sin(a)));
const tufts = (list) => list.map((d) => linePath(d)).join('');
const burr = shape('M186 150 C160 96 124 48 78 30 C52 84 54 176 84 258 C108 262 140 240 156 208Z', '#77736d', 14) +
    shape('M330 148 C350 96 384 66 424 70 C446 88 450 118 440 150 C414 164 384 186 366 218Z', '#77736d', 14) +
    wash(fillPath('M150 176 C134 132 114 92 90 74 C78 116 82 176 100 222Z', '#c99f90')) + shape(furHead, '#a39d93', 14) +
    wash(fillPath('M150 196 C178 134 230 124 250 200 C240 256 176 276 146 250Z M362 196 C334 134 282 124 262 200 C272 256 336 276 366 250Z', '#86817a', 'opacity="0.75"')) +
    shape('M346 128 C388 88 440 96 470 130 C492 172 490 226 472 268 C436 246 384 192 346 128Z', '#8d8880', 13) +
    wash(fillPath('M238 128 C250 180 246 250 240 290 L274 290 C266 250 264 180 278 128Z', '#cfc8b9')) +
    shape(furMuzzle, '#ddd5c4', 11) +
    ink(tufts(['M150 178 C168 158 196 154 220 172', 'M292 172 C316 154 344 158 362 178']), 22, '#e2dac9') +
    ink(tufts(['M150 292 l-14 20', 'M172 312 l-12 22', 'M362 292 l14 20', 'M340 312 l12 22', 'M230 98 l-8 -22', 'M262 94 l2 -26', 'M290 100 l12 -20']), 9, '#59544c') +
    dot(196, 224, 23, C.ink) + dot(316, 224, 23, C.ink) + dot(204, 215, 8, C.paperLight) + dot(324, 215, 8, C.paperLight) +
    fillPath('M212 292 C222 274 290 274 300 292 C302 322 274 338 256 338 C238 338 210 322 212 292Z', '#33261f', 'filter="url(#wash)"') +
    linePath('M232 294 C240 286 254 284 264 286', `fill="none" stroke="#9a8d80" stroke-width="9" stroke-linecap="round"`) +
    ink(linePath('M256 338 L256 360 C250 384 216 388 204 366 M256 360 C262 384 296 388 308 366'), 12);

// --- Boughs --------------------------------------------------------------------------------

// Leaves and blossom round the end of a twig. Every flower is washed by itself, so each
// keeps its own pooled edge.
function cluster(x, y, r, n, rand, { leaves = 4, dir = 0, buds = 1, spread = 1.25 } = {}) {
    const soft = '#7b4a42';
    let back = '', front = '';
    for (let i = 0; i < leaves; ++i) {
        const a = dir + (i / Math.max(1, leaves - 1) - 0.5) * 250 + (rand() - 0.5) * 30, l = r * (1.7 + rand() * 0.8), k = r * 0.35;
        const dark = rand() < 0.45;
        back += wash(leaf(x + Math.cos(a * Math.PI / 180) * k, y + Math.sin(a * Math.PI / 180) * k, l, a, { fill: dark ? '#3f6530' : C.leaf, light: dark ? '#6f9a4c' : C.leafLight, line: '#2f3a20', w: 4.5, fat: 0.27 + rand() * 0.07 }));
    }
    for (let i = 0; i < buds; ++i) {
        const a = (dir + (rand() - 0.5) * 130) * Math.PI / 180;
        front += wash(bud(x + Math.cos(a) * r * 2, y + Math.sin(a) * r * 2, r * 0.3, a * 180 / Math.PI + 90, soft));
    }
    for (let i = 0; i < n; ++i) {
        const a = i / n * Math.PI * 2 + rand() * 0.8, k = n === 1 ? 0 : r * spread * (0.75 + rand() * 0.25), s = r * (0.82 + rand() * 0.34);
        front += wash(blossom(x + Math.cos(a) * k, y + Math.sin(a) * k * 0.86, s, rand() * 72, { fill: rand() < 0.5 ? 'url(#petal)' : 'url(#petalPale)', line: soft, w: 3.6, squash: 0.74 + rand() * 0.26, tilt: rand() * 180 }));
    }
    return back + front;
}
function bough(limbsList, clusters, apples, seed) {
    const rand = rng(seed);
    const paths = limbsList.map(([p, a, b]) => [taper(p, a, b, rand), p, a]);
    const wood = ink(paths.map(([d]) => linePath(d)).join(''), 9) + wash(paths.map(([d]) => fillPath(d, '#6f4d33')).join('')) +
        wash(paths.map(([, p, w]) => linePath(`M${p[0]} ${p[1] - w * 0.2} C${p[2]} ${p[3] - w * 0.2} ${p[4]} ${p[5] - w * 0.12} ${p[6]} ${p[7]}`, `fill="none" stroke="#a88159" stroke-width="${f(w * 0.2)}" stroke-linecap="round" opacity="0.8"`)).join(''));
    const fruit = apples.map(([x, y, s, r]) => linePath(`M${x} ${y - 60 * s} L${x + 6} ${y - 170 * s}`, `stroke="${C.bark}" stroke-width="7" stroke-linecap="round"`) + wash(apple(x, y, s, r, { w: 9, line: '#4a1d14' }))).join('');
    return gradients + wood + fruit + clusters.map(([x, y, r, n, o]) => cluster(x, y, r, n, rand, o)).join('');
}
const branchLeft = bough([
    [[-40, 60, 220, 90, 420, 210, 760, 190], 74, 24], [[740, 192, 900, 176, 1010, 236, 1180, 200], 26, 9],
    [[40, 74, 60, 260, 130, 420, 110, 640], 44, 12], [[300, 128, 380, 260, 370, 360, 440, 470], 32, 10],
    [[560, 200, 660, 300, 700, 330, 790, 380], 24, 9], [[500, 190, 600, 90, 680, 60, 780, 40], 22, 9]],
    [[60, 90, 74, 4, { dir: 60, leaves: 6 }], [250, 60, 66, 3, { dir: 20, leaves: 5 }], [110, 330, 72, 4, { dir: 60, leaves: 6 }], [118, 640, 62, 3, { dir: 90, leaves: 6, buds: 2 }],
        [340, 236, 68, 4, { dir: 40, leaves: 5 }], [446, 480, 62, 3, { dir: 70, leaves: 6, buds: 2 }], [560, 160, 64, 4, { dir: -20, leaves: 5 }], [790, 390, 54, 3, { dir: 45, leaves: 5, buds: 2 }],
        [776, 60, 52, 3, { dir: 0, leaves: 5 }], [860, 200, 54, 3, { dir: 30, leaves: 5 }], [1180, 196, 42, 2, { dir: 0, leaves: 4, buds: 3 }], [1030, 214, 44, 2, { dir: 60, leaves: 4 }]],
    [[936, 336, 0.5, -6], [640, 380, 0.56, 8], [250, 560, 0.5, 4]], 11);
const branchRight = bough([
    [[1000, 40, 820, 60, 680, 170, 420, 150], 50, 16], [[430, 150, 320, 140, 230, 190, 130, 176], 17, 7],
    [[900, 56, 890, 220, 820, 340, 850, 520], 30, 9], [[640, 146, 590, 240, 600, 290, 540, 370], 20, 7]],
    [[900, 70, 58, 3, { dir: 140, leaves: 6 }], [700, 120, 50, 3, { dir: 170, leaves: 5 }], [866, 300, 52, 3, { dir: 110, leaves: 5 }], [850, 530, 46, 2, { dir: 90, leaves: 5, buds: 3 }],
        [540, 376, 46, 3, { dir: 110, leaves: 5, buds: 2 }], [410, 146, 48, 3, { dir: 190, leaves: 5 }], [140, 176, 34, 1, { dir: 180, leaves: 4, buds: 3 }]],
    [[730, 330, 0.5, -6]], 23);

// --- Paper ornaments -----------------------------------------------------------------------

const sprig = (() => {
    let s = ink(linePath('M150 112 C330 132 500 92 720 108 C940 92 1110 132 1290 112'), 10, C.bark), l = '';
    for (const [x, y, len, a] of [[600, 104, 92, 212], [570, 104, 86, 140], [480, 106, 80, 208], [440, 110, 74, 146], [350, 114, 66, 206], [310, 116, 60, 150], [220, 116, 50, 200], [156, 112, 62, 178]])
        for (const m of [1, -1]) l += `<g transform="translate(720 0) scale(${m} 1) translate(-720 0)">${leaf(x, y, len, a, { w: 5, line: '#3f4a28', fat: 0.3 })}</g>`;
    return gradients + s + wash(l) + wash(blossom(720, 110, 90, 0, { w: 6, line: '#7b4a42' }));
})();

const pressed = gradients + `<g opacity="0.92">` +
    wash(room + `<g fill="none" stroke="#8b8a5c" stroke-width="8" stroke-linecap="round">${linePath('M206 200 C196 340 236 470 214 610') + linePath('M210 380 C250 340 280 330 306 296') + linePath('M214 470 C170 440 140 420 116 380')}</g>`) +
    wash(leaf(212, 540, 110, -38, { fill: '#8f9a68', light: '#b7bb8a', line: '#6c6f48', w: 5 }) + leaf(216, 566, 108, 214, { fill: '#8f9a68', light: '#b7bb8a', line: '#6c6f48', w: 5 }) + leaf(204, 330, 80, 196, { fill: '#8f9a68', light: '#b7bb8a', line: '#6c6f48', w: 5 })) +
    wash(blossom(206, 136, 118, 10, { fill: 'url(#petalOld)', line: '#94705a', w: 6, squash: 0.92 })) + wash(blossom(316, 270, 60, 30, { fill: 'url(#petalOld)', line: '#94705a', w: 5, squash: 0.8, tilt: 30 })) + wash(bud(112, 366, 30, -30, '#94705a')) + '</g>';

// --- The almanac's sketches: pencil only ---------------------------------------------------

const pencilDefs = `<defs><filter id="pencil" x="-5%" y="-5%" width="110%" height="110%"><feTurbulence type="fractalNoise" baseFrequency="0.02" numOctaves="2" seed="4" result="w"/><feDisplacementMap in="SourceGraphic" in2="w" scale="7" xChannelSelector="R" yChannelSelector="G" result="s"/><feTurbulence type="fractalNoise" baseFrequency="0.35" numOctaves="2" seed="8" result="g"/><feColorMatrix in="g" type="matrix" values="0 0 0 0 0  0 0 0 0 0  0 0 0 0 0  0 0 3 0 -0.7" result="t"/><feComposite in="s" in2="t" operator="in"/></filter></defs>`;
const pencil = (inner, w = 4.5, o = 1) => `<g filter="url(#pencil)" fill="none" stroke="${C.pencil}" stroke-width="${w}" stroke-linecap="round" stroke-linejoin="round" opacity="${o}">${room}${inner}</g>`;
// Drawn twice, slightly off, the way a hand goes over a line.
const twice = (d) => linePath(d) + linePath(d, 'transform="translate(3 -2) rotate(0.5)" stroke-opacity="0.5"');
function hatch(x, y, n, dx, len, slope = -0.8, wob = 6, seed = 2) {
    const r = rng(seed);
    return Array.from({ length: n }, (_, i) => { const j = (r() - 0.5) * wob, l = len * (0.75 + r() * 0.4); return linePath(`M${f(x + i * dx + j)} ${f(y + j)} l${f(l * 0.6)} ${f(l * slope)}`); }).join('');
}
const sketchHand = pencilDefs +
    pencil(twice('M150 14 C132 150 166 260 140 506') + twice('M560 14 C584 160 548 300 580 506') +
        [[200, 30, 190], [250, 20, 90], [496, 24, 120], [530, 200, 180], [190, 330, 150], [470, 420, 80], [250, 440, 64]].map(([x, y, l]) => linePath(`M${x} ${y} q${(x % 3) * 8 - 8} ${l / 2} 4 ${l}`)).join('') + linePath('M214 250 q-16 24 0 48 q16 -24 0 -48')) +
    pencil(twice('M300 470 C292 420 276 392 270 350 C250 330 226 308 214 284 C212 264 232 260 246 272 L292 312 C286 250 282 190 284 142 C288 122 310 124 314 144 L326 262 C326 200 328 140 334 98 C340 80 362 82 364 102 L366 260 C372 200 378 150 388 112 C396 96 416 100 416 120 L406 272 C414 230 424 196 438 168 C450 156 466 164 464 182 C452 250 446 320 426 380 C414 410 412 440 414 474'), 6) +
    pencil(linePath('M296 146 q8 -8 14 2') + linePath('M342 104 q8 -8 16 2') + linePath('M392 122 q10 -8 18 4') + linePath('M446 178 q8 -4 12 4') + linePath('M318 330 q50 -18 86 4') + hatch(330, 440, 7, 11, 40) + hatch(396, 350, 4, 9, 34), 3.5, 0.8) +
    pencil(hatch(156, 470, 9, 12, 60, -0.9, 8, 5) + hatch(510, 480, 6, 11, 70, -0.9, 8, 6), 3, 0.6) +
    pencil(twice('M640 236 L744 208') + twice('M646 280 L770 278') + twice('M640 324 L744 352'), 6);

const marks = (y) => [0, 1, 2, 3, 4].map((i) => linePath(`M${470 + i * 62} ${y} q14 ${i % 2 ? -26 : -12} 30 -4`) + linePath(`M${486 + i * 62} ${y + 12} l${i % 2 ? 0 : 12} 10`)).join('');
const stones = [[20, 430, 92, 56], [116, 424, 104, 62], [226, 432, 80, 54], [424, 428, 96, 58], [526, 432, 110, 54], [642, 424, 84, 62], [732, 432, 90, 54], [60, 372, 96, 54], [162, 368, 92, 52], [430, 372, 82, 52], [518, 370, 98, 56], [622, 374, 88, 48], [716, 370, 98, 56]]
    .map(([x, y, w, h]) => linePath(`M${x + 12} ${y} L${x + w - 14} ${y - 3} Q${x + w} ${y + 8} ${x + w - 4} ${y + h - 14} Q${x + w - 12} ${y + h} ${x + w * 0.5} ${y + h - 2} L${x + 12} ${y + h} Q${x - 2} ${y + h - 12} ${x} ${y + 14} Q${x + 2} ${y + 4} ${x + 12} ${y}Z`)).join('');
const sketchBird = pencilDefs + pencil(stones, 4, 0.85) + pencil(hatch(30, 486, 24, 33, 30, -0.7, 10, 3), 3, 0.5) +
    pencil(twice('M292 506 L298 262 C320 250 372 250 392 262 L398 506') + linePath('M298 264 C326 278 366 278 392 264') + linePath('M326 290 q8 90 -4 200') + linePath('M362 286 q-8 80 4 150')) + pencil(hatch(366, 480, 5, 6, 60, -1.1, 6, 4) + hatch(368, 390, 4, 6, 50, -1.1, 6, 7), 3, 0.7) +
    pencil(twice('M392 166 L432 152 L396 146 C392 116 350 108 330 134 C308 164 262 178 236 214 L176 246 L186 262 L250 250 C290 266 350 256 376 222 C388 204 394 186 392 166Z') + linePath('M262 202 C296 190 326 200 338 214 C312 236 280 240 244 232') + linePath('M276 214 q24 -4 42 4') + linePath('M318 252 L316 266 M344 248 L346 264'), 5.5) +
    dot(372, 142, 5.5, C.pencil) + pencil(hatch(304, 252, 6, 11, 22, -0.8, 4, 8), 3, 0.7) + pencil(marks(76) + marks(164), 6);

const coils = Array.from({ length: 8 }, (_, i) => {
    const y = 128 + i * 42, w = 150 * Math.sqrt(1 - Math.pow((410 - y - 20) / 330, 2)) + 24;
    return linePath(`M${f(240 - w)} ${y} C${f(240 - w * 0.5)} ${y + 24} ${f(240 + w * 0.5)} ${y + 24} ${f(240 + w)} ${y}`);
}).join('');
const sketchSkep = pencilDefs + pencil(twice('M64 432 C50 330 78 96 240 74 C402 96 430 330 416 432') + linePath('M64 432 C140 458 340 458 416 432') + linePath('M228 76 C224 50 256 50 252 76'), 6) + pencil(coils, 4.5, 0.85) +
    pencil(hatch(330, 420, 9, 9, 44, -0.8, 6, 2) + hatch(346, 330, 7, 9, 40, -0.8, 6, 3) + hatch(330, 236, 7, 8, 36, -0.8, 6, 4) + hatch(96, 160, 30, 9.5, 16, -0.7, 8, 6), 3, 0.65) +
    fillPath('M206 440 C204 396 276 396 274 440Z', C.pencil, 'opacity="0.55" filter="url(#pencil)"') + pencil(linePath('M206 440 C204 396 276 396 274 440') + twice('M20 474 L470 470') + linePath('M70 474 L64 508 M410 472 L418 508'), 5) +
    pencil(linePath('M300 424 L812 424'), 5.5);

const icon = (w, seed = 1) => ({ w, h: w, seed });
await run({
    season_spring: [icon(160), spring],
    season_summer: [icon(160), summer],
    season_autumn: [icon(160), autumn],
    season_winter: [icon(160), winter],
    tool_hands: [icon(160, 2), hands],
    tool_shears: [icon(160, 3), shears],
    tool_can: [icon(160, 2), can],
    basket: [icon(128), basket],
    crate: [icon(128), crate],
    drop: [icon(64), drop],
    drop_empty: [icon(64), dropEmpty],
    sun: [icon(96), sun],
    moon: [icon(96), moon],
    day_hills: [{ w: 440, h: 120, vw: 1320 }, hills],
    mouse_left: [icon(80), mouse(true)],
    mouse_right: [icon(80), mouse(false)],
    burr: [icon(128, 4), burr],
    branch_left: [{ w: 900, h: 620, vw: 1350 }, branchLeft],
    branch_right: [{ w: 640, h: 520, vw: 960 }, branchRight],
    sprig: [{ w: 480, h: 72, vw: 1440 }, sprig],
    pressed_flower: [{ w: 200, h: 320, vw: 400 }, pressed],
    sketch_hand: [{ w: 420, h: 260, vw: 840 }, sketchHand],
    sketch_bird: [{ w: 420, h: 260, vw: 840 }, sketchBird],
    sketch_skep: [{ w: 420, h: 260, vw: 840 }, sketchSkep],
});

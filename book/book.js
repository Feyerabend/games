// The book's running head and foot, filled in from one list of chapters,
// plus a few helpers the figures share. Plain script: works from file://.
(function () {
  const CHAPTERS = [
    ['Part I · History', 'before.html', 'Before: 1958–1979'],
    ['Part I · History', 'machines.html', 'The machines come home'],
    ['Part I · History', 'society.html', 'The world outside the screen'],
    ['Part I · History', 'sweden.html', 'A Swedish view'],
    ['Part I · History', 'after.html', 'After: 1990 to now'],
    ['Part II · Technology', 'counters.html', 'Games without a program'],
    ['Part II · Technology', 'shifter.html', 'A processor in the arcade'],
    ['Part II · Technology', 'beam.html', 'Racing the beam'],
    ['Part II · Technology', 'vector.html', 'The vector beam'],
    ['Part II · Technology', 'small.html', 'Working small'],
    ['Part II · Technology', 'lines.html', 'Lines, normals and seeds'],
    ['Part II · Technology', 'dungeons.html', 'Dungeons by rule'],
    ['Part II · Technology', 'road.html', 'The road, row by row'],
    ['Part II · Technology', 'fractals.html', 'Mountains from noise'],
    ['Part II · Technology', 'tiles.html', 'Tiles and the scrolling screen'],
    ['Part II · Technology', 'isometric.html', 'The tilted view and the living city'],
    ['Part III · The games', 'games.html', 'The games'],
    ['Part III · The games', 'timeline.html', 'Timeline'],
    ['Part III · The games', 'sources.html', 'Sources and further reading'],
  ];
  window.BOOK = { CHAPTERS };

  const store = {
    get(k) { try { return localStorage.getItem(k); } catch (e) { return null; } },
    set(k, v) { try { localStorage.setItem(k, v); } catch (e) {} },
  };
  const theme = store.get('book-theme');
  if (theme) document.documentElement.dataset.theme = theme;

  const here = location.pathname.split('/').pop() || 'index.html';
  const i = CHAPTERS.findIndex(c => c[1] === here);
  if (i < 0) return;

  const head = document.createElement('div');
  head.className = 'bar';
  head.innerHTML = `<a href="../index.html">Games, 1979–1989</a><span>·</span><span>${CHAPTERS[i][0]}</span>` +
    `<span class="sp"></span><a href="../index.html#contents">contents</a><button type="button" id="theme" aria-label="Switch light and dark">◐</button>`;
  document.body.prepend(head);
  head.querySelector('#theme').onclick = () => {
    const dark = getComputedStyle(document.documentElement).getPropertyValue('--paper').trim() === '#15161b';
    const t = dark ? 'light' : 'dark';
    document.documentElement.dataset.theme = t;
    store.set('book-theme', t);
    window.dispatchEvent(new Event('themechange'));
  };

  const nav = document.createElement('nav');
  nav.className = 'pn';
  const prev = CHAPTERS[i - 1], next = CHAPTERS[i + 1];
  nav.innerHTML =
    (prev ? `<a href="${prev[1]}"><small>← previous</small>${prev[2]}</a>` : `<a href="../index.html"><small>← back to</small>Contents</a>`) +
    (next ? `<a class="next" href="${next[1]}"><small>next →</small>${next[2]}</a>` : `<a class="next" href="../index.html"><small>back to →</small>Contents</a>`);
  document.body.append(nav);
  document.title = CHAPTERS[i][2] + ' · Games, 1979–1989';
})();

// Figures read their colours from the stylesheet, so they follow the theme.
window.figColors = function () {
  const s = getComputedStyle(document.documentElement);
  const g = n => s.getPropertyValue(n).trim();
  return { bg: g('--fig-bg'), ink: g('--fig-ink'), soft: g('--soft'), faint: g('--faint'), rule: g('--rule'),
    a: g('--fig-a'), b: g('--fig-b'), c: g('--fig-c'), d: g('--fig-d'), e: g('--fig-e') };
};
// A canvas sized for the screen's pixel density; draw in CSS pixels.
window.figCanvas = function (canvas, w, h) {
  const r = Math.min(2, window.devicePixelRatio || 1);
  canvas.width = w * r; canvas.height = h * r;
  const ctx = canvas.getContext('2d');
  ctx.setTransform(r, 0, 0, r, 0, 0);
  return ctx;
};
// A small seeded random generator, so every figure draws the same each time.
window.figRng = function (seed) {
  let s = seed >>> 0 || 1;
  return () => { s ^= s << 13; s >>>= 0; s ^= s >>> 17; s ^= s << 5; s >>>= 0; return s / 4294967296; };
};

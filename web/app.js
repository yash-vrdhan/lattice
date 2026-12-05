// Main thread: UI only. Embedding, chunking and search all run in worker.js.
const $ = (id) => document.getElementById(id);
const worker = new Worker('./worker.js', { type: 'module' });

let ready = false;
let building = false;
let userFiles = []; // [{name, text}] added by the user
let sampleFiles = [];
let lastQuery = '';

const fmt = (ms) => (ms < 10 ? ms.toFixed(2) : ms < 1000 ? ms.toFixed(0) : (ms / 1000).toFixed(1) + 's') + (ms < 1000 ? ' ms' : '');
const fmt3 = (ms) => (ms < 1000 ? ms.toFixed(3) + ' ms' : (ms / 1000).toFixed(3) + ' s');
const mode = () => document.querySelector('input[name=mode]:checked').value;
const setStatus = (t, err) => { $('status').textContent = t; $('status').className = err ? 'err' : ''; };
const setProgress = (v, max = 1) => { const p = $('progress'); p.hidden = v == null; if (v != null) { p.max = max; p.value = v; } };
const el = (tag, cls, text) => { const e = document.createElement(tag); if (cls) e.className = cls; if (text != null) e.textContent = text; return e; };
const enable = (on) => { for (const id of ['q', 'go', 'save', 'load', 'scale']) $(id).disabled = !on; };

worker.onmessage = (e) => {
  const m = e.data;
  switch (m.type) {
    case 'status': setStatus(m.text); break;
    case 'model-progress':
      setStatus(`Downloading embedding model… ${(m.loaded / 1e6).toFixed(1)} / ${(m.total / 1e6).toFixed(1)} MB`);
      setProgress(m.loaded, m.total || 1);
      break;
    case 'ready':
      ready = true;
      setProgress(null);
      buildAll();
      break;
    case 'embed-progress':
      setStatus(`Embedding chunks… ${m.done} / ${m.total}`);
      setProgress(m.done, m.total);
      break;
    case 'built': onBuilt(m); break;
    case 'scale-progress':
      setStatus(`Adding random vectors… ${m.done.toLocaleString()} / ${m.total.toLocaleString()}`);
      setProgress(m.done, m.total);
      break;
    case 'scaled': onScaled(m); break;
    case 'results': renderResults(m); break;
    case 'saved': setStatus(`Saved index (${m.count} chunks) to this browser's IndexedDB.`); break;
    case 'error': building = false; setStatus(m.text, true); setProgress(null); enable(ready); break;
  }
};
worker.onerror = (e) => setStatus('Worker error: ' + (e.message || 'failed to start'), true);

async function loadSample() {
  const names = await (await fetch('./corpus/manifest.json')).json();
  sampleFiles = await Promise.all(names.map(async (name) => ({ name, text: await (await fetch('./corpus/' + name)).text() })));
}

async function buildAll() {
  if (!ready || building) return;
  building = true;
  enable(false);
  if (!sampleFiles.length) await loadSample();
  worker.postMessage({ type: 'build', files: [...sampleFiles, ...userFiles] });
}

function onBuilt(m) {
  building = false;
  $('scale-out').hidden = true;
  setProgress(null);
  enable(true);
  $('stats').hidden = false;
  $('s-chunks').textContent = m.count;
  $('s-embed').textContent = m.loaded ? 'n/a (loaded)' : fmt(m.embedMs);
  $('s-flat').textContent = m.loaded ? 'n/a' : fmt(m.flatMs);
  $('s-hnsw').textContent = m.loaded ? fmt(m.hnswMs) + ' (load)' : fmt(m.hnswMs);
  setStatus(m.loaded ? `Loaded saved index: ${m.count} chunks.` : `Indexed ${m.count} chunks. Ready to search.`);
  if (lastQuery) runSearch();
}

function showScale(parts) {
  const t = $('scale-out');
  t.hidden = false;
  t.replaceChildren();
  for (const [label, val] of parts) { const s = el('span'); s.append(label + ' ', el('b', null, val)); t.append(s); }
}

function onScaled(m) {
  building = false;
  setProgress(null);
  enable(true);
  showScale([
    ['random vectors', m.n.toLocaleString()],
    ['total in index', m.total.toLocaleString()],
    ['Flat build (scale-up)', fmt(m.flatMs)],
    ['HNSW build (scale-up)', fmt(m.hnswMs)],
  ]);
  setStatus(`Scale test ready: ${m.n.toLocaleString()} random vectors added. Search below to see Flat vs HNSW time and recall@5.`);
  if (lastQuery) runSearch();
}

function runSearch() {
  const q = $('q').value.trim();
  if (!q || !ready || building) return;
  lastQuery = q;
  worker.postMessage({ type: 'search', query: q, mode: mode(), k: 5, efSearch: Number($('ef').value) });
}

function hitList(title, hits, ms) {
  const col = el('div', 'col');
  col.append(el('h3', null, `${title} · ${fmt3(ms)} avg`));
  for (const h of hits) {
    const hit = el('div', 'hit');
    const meta = el('div', 'meta');
    if (h.synthetic) {
      meta.append(el('span', null, '(synthetic distractor)'), el('span', 'score', h.score.toFixed(3)));
      hit.append(meta);
      col.append(hit);
      continue;
    }
    meta.append(el('span', null, `${h.source} #${h.index}`), el('span', 'score', h.score.toFixed(3)));
    hit.append(meta, el('p', null, h.text));
    col.append(hit);
  }
  return col;
}

function renderResults(m) {
  const t = $('timing');
  t.hidden = false;
  t.replaceChildren();
  const add = (label, val, cls) => { const s = el('span'); s.append(label + ' ', Object.assign(el('b', cls, val))); t.append(s); };
  add('query embed', fmt(m.embedMs));
  if (m.flat) add('flat search', `${fmt3(m.flatMs)} (mean of ${m.flatReps} runs)`);
  if (m.hnsw) add('HNSW search', `${fmt3(m.hnswMs)} (mean of ${m.hnswReps} runs)`);
  if (m.synthetic) add('random vectors in index', m.synthetic.toLocaleString());
  if (m.recall != null) add('recall@5 (HNSW vs Flat)', Math.round(m.recall * 100) + '%', m.recall >= 0.8 ? 'ok' : 'low');

  const res = $('results');
  res.replaceChildren();
  const cols = el('div', 'cols' + (m.flat && m.hnsw ? ' two' : ''));
  if (m.flat) cols.append(hitList('Flat', m.flat, m.flatMs));
  if (m.hnsw) cols.append(hitList('HNSW', m.hnsw, m.hnswMs));
  res.append(cols);
}

async function addFiles(list) {
  const files = [...list].filter((f) => /\.(md|txt)$/i.test(f.name) || f.type.startsWith('text/'));
  if (!files.length) return;
  const read = (f) => new Promise((res, rej) => { const r = new FileReader(); r.onload = () => res({ name: f.name, text: r.result }); r.onerror = rej; r.readAsText(f); });
  userFiles.push(...(await Promise.all(files.map(read))));
  buildAll();
}

$('files').addEventListener('change', (e) => { addFiles(e.target.files); e.target.value = ''; });
$('reset').addEventListener('click', () => { userFiles = []; buildAll(); });
$('scale').addEventListener('click', () => { building = true; enable(false); worker.postMessage({ type: 'scale', n: Number($('scale-n').value) }); });
$('save').addEventListener('click', () => worker.postMessage({ type: 'save' }));
$('load').addEventListener('click', () => { building = true; enable(false); worker.postMessage({ type: 'load' }); });
$('form').addEventListener('submit', (e) => { e.preventDefault(); runSearch(); });
document.querySelectorAll('input[name=mode]').forEach((r) => r.addEventListener('change', runSearch));
$('ef').addEventListener('input', () => { $('ef-out').textContent = $('ef').value; });
$('ef').addEventListener('change', runSearch);
const drop = $('drop');
for (const ev of ['dragenter', 'dragover']) drop.addEventListener(ev, (e) => { e.preventDefault(); drop.classList.add('over'); });
for (const ev of ['dragleave', 'drop']) drop.addEventListener(ev, (e) => { e.preventDefault(); drop.classList.remove('over'); });
drop.addEventListener('drop', (e) => addFiles(e.dataTransfer.files));
window.addEventListener('dragover', (e) => e.preventDefault());
window.addEventListener('drop', (e) => { e.preventDefault(); addFiles(e.dataTransfer.files); });

setStatus('Starting worker…');
worker.postMessage({ type: 'init' });

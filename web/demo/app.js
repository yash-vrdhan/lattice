// Lattice in-browser Vector DB playground logic

// Distance metrics
function cosineSimilarity(a, b) {
  let dot = 0, normA = 0, normB = 0;
  for (let i = 0; i < a.length; ++i) {
    dot += a[i] * b[i];
    normA += a[i] * a[i];
    normB += b[i] * b[i];
  }
  if (normA === 0 || normB === 0) return 0;
  return dot / (Math.sqrt(normA) * Math.sqrt(normB));
}

function euclideanDistance(a, b) {
  let sum = 0;
  for (let i = 0; i < a.length; ++i) {
    const diff = a[i] - b[i];
    sum += diff * diff;
  }
  return Math.sqrt(sum);
}

function dotProduct(a, b) {
  let sum = 0;
  for (let i = 0; i < a.length; ++i) {
    sum += a[i] * b[i];
  }
  return sum;
}

// In-browser IndexedDB persistence helper
class BrowserIDB {
  constructor(dbName = 'lattice_vector_db') {
    this.dbName = dbName;
  }

  async getDB() {
    return new Promise((resolve, reject) => {
      const req = indexedDB.open(this.dbName, 1);
      req.onupgradeneeded = () => {
        const db = req.result;
        if (!db.objectStoreNames.contains('snapshots')) {
          db.createObjectStore('snapshots');
        }
      };
      req.onsuccess = () => resolve(req.result);
      req.onerror = () => reject(req.error);
    });
  }

  async save(key, data) {
    const db = await this.getDB();
    return new Promise((resolve, reject) => {
      const tx = db.transaction('snapshots', 'readwrite');
      const store = tx.objectStore('snapshots');
      const req = store.put(data.buffer, key);
      req.onsuccess = () => resolve();
      req.onerror = () => reject(req.error);
    });
  }

  async load(key) {
    const db = await this.getDB();
    return new Promise((resolve, reject) => {
      const tx = db.transaction('snapshots', 'readonly');
      const store = tx.objectStore('snapshots');
      const req = store.get(key);
      req.onsuccess = () => {
        if (!req.result) return resolve(null);
        resolve(new Uint8Array(req.result));
      };
      req.onerror = () => reject(req.error);
    });
  }
}

// Binary Serializer matching C++ LATD/LATC
class BinarySerializer {
  static serializeDatabase(collections) {
    const encoder = new TextEncoder();
    let totalSize = 12; // LATD (4) + Version (4) + Count (4)
    const entries = [];

    const metricMap = { cosine: 0, euclidean: 1, dot_product: 2 };

    for (const [name, entry] of collections.entries()) {
      const nameBytes = encoder.encode(name);
      const metricVal = metricMap[entry.metric] ?? 0;
      const docs = Array.from(entry.documents.values());

      // Serialize collection docs
      let colSize = 12;
      const encDocs = docs.map(d => {
        const idBytes = encoder.encode(d.id);
        const emb = new Float32Array(d.embedding);
        const metaEntries = Object.entries(d.metadata || {}).map(([k, v]) => ({
          kBytes: encoder.encode(k),
          vBytes: encoder.encode(v)
        }));
        colSize += 4 + idBytes.length + 4 + emb.length * 4 + 4;
        metaEntries.forEach(m => colSize += 4 + m.kBytes.length + 4 + m.vBytes.length);
        return { idBytes, emb, metaEntries };
      });

      const colBytes = new Uint8Array(colSize);
      const colView = new DataView(colBytes.buffer);
      let colOff = 0;
      // "LATC"
      colBytes[colOff++] = 0x4c; colBytes[colOff++] = 0x41; colBytes[colOff++] = 0x54; colBytes[colOff++] = 0x43;
      colView.setUint32(colOff, 1, true); colOff += 4;
      colView.setUint32(colOff, docs.length, true); colOff += 4;

      for (const enc of encDocs) {
        colView.setUint32(colOff, enc.idBytes.length, true); colOff += 4;
        colBytes.set(enc.idBytes, colOff); colOff += enc.idBytes.length;

        colView.setUint32(colOff, enc.emb.length, true); colOff += 4;
        new Uint8Array(colBytes.buffer, colOff, enc.emb.length * 4).set(new Uint8Array(enc.emb.buffer));
        colOff += enc.emb.length * 4;

        colView.setUint32(colOff, enc.metaEntries.length, true); colOff += 4;
        for (const m of enc.metaEntries) {
          colView.setUint32(colOff, m.kBytes.length, true); colOff += 4;
          colBytes.set(m.kBytes, colOff); colOff += m.kBytes.length;

          colView.setUint32(colOff, m.vBytes.length, true); colOff += 4;
          colBytes.set(m.vBytes, colOff); colOff += m.vBytes.length;
        }
      }

      totalSize += 4 + nameBytes.length + 4 + 4 + colBytes.length;
      entries.push({ nameBytes, metricVal, colBytes });
    }

    const buffer = new Uint8Array(totalSize);
    const view = new DataView(buffer.buffer);
    let offset = 0;

    // "LATD"
    buffer[offset++] = 0x4c; buffer[offset++] = 0x41; buffer[offset++] = 0x54; buffer[offset++] = 0x44;
    view.setUint32(offset, 1, true); offset += 4;
    view.setUint32(offset, entries.length, true); offset += 4;

    for (const entry of entries) {
      view.setUint32(offset, entry.nameBytes.length, true); offset += 4;
      buffer.set(entry.nameBytes, offset); offset += entry.nameBytes.length;

      view.setUint32(offset, entry.metricVal, true); offset += 4;

      view.setUint32(offset, entry.colBytes.length, true); offset += 4;
      buffer.set(entry.colBytes, offset); offset += entry.colBytes.length;
    }

    return buffer;
  }

  static deserializeDatabase(buffer) {
    if (buffer.length < 12) throw new Error('Truncated database binary snapshot');
    const decoder = new TextDecoder();
    const view = new DataView(buffer.buffer, buffer.byteOffset, buffer.byteLength);

    const magic = String.fromCharCode(buffer[0], buffer[1], buffer[2], buffer[3]);
    if (magic !== 'LATD') throw new Error(`Invalid database magic: ${magic}`);

    const count = view.getUint32(8, true);
    let offset = 12;
    const metricInvMap = ['cosine', 'euclidean', 'dot_product'];
    const result = new Map();

    for (let i = 0; i < count; ++i) {
      const nameLen = view.getUint32(offset, true); offset += 4;
      const name = decoder.decode(buffer.subarray(offset, offset + nameLen)); offset += nameLen;

      const metricVal = view.getUint32(offset, true); offset += 4;
      const metric = metricInvMap[metricVal] ?? 'cosine';

      const colLen = view.getUint32(offset, true); offset += 4;
      const colSub = buffer.subarray(offset, offset + colLen); offset += colLen;

      const docs = this.deserializeCollection(colSub);
      result.set(name, { metric, docs });
    }

    return result;
  }

  static deserializeCollection(colBytes) {
    if (colBytes.length < 12) return [];
    const decoder = new TextDecoder();
    const view = new DataView(colBytes.buffer, colBytes.byteOffset, colBytes.byteLength);
    const count = view.getUint32(8, true);
    let offset = 12;
    const docs = [];

    for (let i = 0; i < count; ++i) {
      const idLen = view.getUint32(offset, true); offset += 4;
      const id = decoder.decode(colBytes.subarray(offset, offset + idLen)); offset += idLen;

      const dim = view.getUint32(offset, true); offset += 4;
      const embBuffer = colBytes.buffer.slice(colBytes.byteOffset + offset, colBytes.byteOffset + offset + dim * 4);
      const embedding = Array.from(new Float32Array(embBuffer)); offset += dim * 4;

      const metaCount = view.getUint32(offset, true); offset += 4;
      const metadata = {};
      for (let m = 0; m < metaCount; ++m) {
        const kLen = view.getUint32(offset, true); offset += 4;
        const key = decoder.decode(colBytes.subarray(offset, offset + kLen)); offset += kLen;
        const vLen = view.getUint32(offset, true); offset += 4;
        const val = decoder.decode(colBytes.subarray(offset, offset + vLen)); offset += vLen;
        metadata[key] = val;
      }
      docs.push({ id, embedding, metadata });
    }
    return docs;
  }
}

// State
const collections = new Map();
let activeColName = 'articles';
const idb = new BrowserIDB();

// Presets (4-dimensional embeddings)
const PRESETS = {
  'preset-ai': [0.92, 0.25, 0.12, 0.05],
  'preset-space': [0.15, 0.94, 0.22, 0.10],
  'preset-climate': [0.18, 0.30, 0.91, 0.15],
  'preset-finance': [0.08, 0.15, 0.20, 0.96]
};

// Demo Dataset
const DEMO_DATASET = [
  {
    id: 'ai-transformer-models',
    embedding: [0.94, 0.22, 0.10, 0.04],
    metadata: { title: 'Attention Is All You Need', topic: 'ai', category: 'research', year: '2024' }
  },
  {
    id: 'ai-latent-diffusion',
    embedding: [0.89, 0.28, 0.15, 0.06],
    metadata: { title: 'High-Resolution Image Synthesis', topic: 'ai', category: 'generative', year: '2024' }
  },
  {
    id: 'ai-llm-fine-tuning',
    embedding: [0.91, 0.20, 0.11, 0.05],
    metadata: { title: 'Direct Preference Optimization', topic: 'ai', category: 'alignment', year: '2025' }
  },
  {
    id: 'space-james-webb',
    embedding: [0.14, 0.96, 0.18, 0.08],
    metadata: { title: 'JWST Early Universe Spectroscopy', topic: 'space', category: 'astrophysics', year: '2024' }
  },
  {
    id: 'space-exoplanet-atmospheres',
    embedding: [0.18, 0.91, 0.24, 0.10],
    metadata: { title: 'Biosignature Detection on K2-18b', topic: 'space', category: 'exoplanets', year: '2025' }
  },
  {
    id: 'space-neutron-star-mergers',
    embedding: [0.22, 0.88, 0.20, 0.12],
    metadata: { title: 'Multi-messenger Gravitational Waves', topic: 'space', category: 'relativity', year: '2023' }
  },
  {
    id: 'climate-solid-state-batteries',
    embedding: [0.16, 0.25, 0.93, 0.14],
    metadata: { title: 'Next-Gen Lithium-Metal Anodes', topic: 'climate', category: 'storage', year: '2025' }
  },
  {
    id: 'climate-direct-air-capture',
    embedding: [0.20, 0.32, 0.89, 0.18],
    metadata: { title: 'Scalable Metal-Organic Frameworks', topic: 'climate', category: 'carbon', year: '2024' }
  },
  {
    id: 'climate-perovskite-solar',
    embedding: [0.19, 0.28, 0.92, 0.12],
    metadata: { title: 'Tandem Silicon-Perovskite Cells', topic: 'climate', category: 'solar', year: '2025' }
  },
  {
    id: 'finance-automated-market-makers',
    embedding: [0.06, 0.12, 0.18, 0.97],
    metadata: { title: 'Concentrated Liquidity Protocols', topic: 'finance', category: 'defi', year: '2024' }
  },
  {
    id: 'finance-high-frequency-orderbooks',
    embedding: [0.09, 0.16, 0.15, 0.94],
    metadata: { title: 'Microsecond Price Discovery Dynamics', topic: 'finance', category: 'trading', year: '2024' }
  },
  {
    id: 'finance-zero-knowledge-rollups',
    embedding: [0.35, 0.14, 0.12, 0.89],
    metadata: { title: 'Succinct Proofs for Scalable Ledgers', topic: 'finance', category: 'cryptography', year: '2025' }
  }
];

// Initialize DB state
function init() {
  collections.set('articles', {
    metric: 'cosine',
    documents: new Map()
  });

  setupEventListeners();
  loadFromIndexedDBOnStartup();
  updateUI();
}

function getActiveCollection() {
  return collections.get(activeColName);
}

function showToast(msg) {
  const toast = document.getElementById('toast');
  toast.textContent = msg;
  toast.classList.remove('hidden');
  setTimeout(() => toast.classList.add('hidden'), 3000);
}

function updateUI() {
  // Update collection selector
  const select = document.getElementById('select-collection');
  select.innerHTML = '';
  for (const name of collections.keys()) {
    const opt = document.createElement('option');
    opt.value = name;
    opt.textContent = name;
    if (name === activeColName) opt.selected = true;
    select.appendChild(opt);
  }

  const active = getActiveCollection();
  if (active) {
    document.getElementById('pill-metric').textContent =
      active.metric === 'cosine' ? 'Cosine Similarity' :
      active.metric === 'euclidean' ? 'Euclidean (L2)' : 'Dot Product';

    // Stats
    document.getElementById('val-col-count').textContent = collections.size;
    document.getElementById('val-vec-count').textContent = active.documents.size;

    const firstDoc = active.documents.values().next().value;
    document.getElementById('val-dimension').textContent = firstDoc ? firstDoc.embedding.length : '—';
  }

  renderDocuments();
}

function renderDocuments() {
  const active = getActiveCollection();
  const container = document.getElementById('documents-container');
  const filterText = document.getElementById('input-filter-docs').value.toLowerCase().trim();

  if (!active || active.documents.size === 0) {
    container.innerHTML = `<div class="empty-state">No documents in this collection. Click "Load Demo Dataset" above!</div>`;
    return;
  }

  let html = '';
  let count = 0;
  for (const doc of active.documents.values()) {
    if (filterText) {
      const matchId = doc.id.toLowerCase().includes(filterText);
      const matchMeta = Object.entries(doc.metadata || {}).some(
        ([k, v]) => k.toLowerCase().includes(filterText) || v.toLowerCase().includes(filterText)
      );
      if (!matchId && !matchMeta) continue;
    }

    count++;
    const metaTags = Object.entries(doc.metadata || {})
      .map(([k, v]) => `<span class="tag-pill">${escapeHtml(k)}: ${escapeHtml(v)}</span>`)
      .join('');

    const embPreview = doc.embedding.map(n => n.toFixed(2)).join(', ');

    html += `
      <div class="doc-card" id="doc-${escapeHtml(doc.id)}">
        <div class="doc-top">
          <span class="doc-id">${escapeHtml(doc.id)}</span>
          <button class="btn btn-sm btn-ghost btn-del-doc" data-id="${escapeHtml(doc.id)}" style="color: var(--accent-rose)">Delete</button>
        </div>
        <div style="font-size:0.76rem; color:var(--text-muted); font-family:var(--font-mono)">[${embPreview}]</div>
        ${metaTags ? `<div class="meta-tags">${metaTags}</div>` : ''}
      </div>
    `;
  }

  container.innerHTML = html || `<div class="empty-state">No documents match "${escapeHtml(filterText)}"</div>`;

  // Attach delete handlers
  container.querySelectorAll('.btn-del-doc').forEach(btn => {
    btn.addEventListener('click', () => {
      const id = btn.getAttribute('data-id');
      active.documents.delete(id);
      updateUI();
      showToast(`Deleted document ${id}`);
    });
  });
}

function executeSearch() {
  const active = getActiveCollection();
  if (!active || active.documents.size === 0) {
    showToast('Collection is empty. Insert vectors or load demo data first.');
    return;
  }

  const queryStr = document.getElementById('input-query-vector').value.trim();
  if (!queryStr) {
    showToast('Please specify a query vector.');
    return;
  }

  const queryVec = queryStr.split(',').map(n => parseFloat(n.trim())).filter(n => !isNaN(n));
  if (queryVec.length === 0) {
    showToast('Invalid vector numbers.');
    return;
  }

  const topK = parseInt(document.getElementById('slider-topk').value, 10) || 5;
  const filterKey = document.getElementById('input-filter-key').value.trim();
  const filterVal = document.getElementById('input-filter-val').value.trim();

  const t0 = performance.now();

  const results = [];
  const isSimilarity = active.metric !== 'euclidean';

  for (const doc of active.documents.values()) {
    if (filterKey && doc.metadata?.[filterKey] !== filterVal) {
      continue;
    }

    let score;
    if (active.metric === 'euclidean') {
      score = euclideanDistance(doc.embedding, queryVec);
    } else if (active.metric === 'dot_product') {
      score = dotProduct(doc.embedding, queryVec);
    } else {
      score = cosineSimilarity(doc.embedding, queryVec);
    }

    results.push({ id: doc.id, score, metadata: doc.metadata, embedding: doc.embedding });
  }

  results.sort((a, b) => (isSimilarity ? b.score - a.score : a.score - b.score));
  const topResults = results.slice(0, topK);

  const t1 = performance.now();
  const durationMs = (t1 - t0).toFixed(2);
  document.getElementById('pill-latency').textContent = `⚡ ${durationMs} ms`;

  renderResults(topResults, active.metric);
}

function renderResults(results, metric) {
  const container = document.getElementById('results-list');
  const countLabel = document.getElementById('results-count');
  countLabel.textContent = `${results.length} ranked matches`;

  if (results.length === 0) {
    container.innerHTML = `<div class="empty-state">No matching documents found with current filters.</div>`;
    return;
  }

  const isSimilarity = metric !== 'euclidean';

  let html = '';
  results.forEach((res, idx) => {
    const metaTags = Object.entries(res.metadata || {})
      .map(([k, v]) => `<span class="tag-pill">${escapeHtml(k)}: ${escapeHtml(v)}</span>`)
      .join('');

    const scorePct = isSimilarity
      ? Math.max(0, Math.min(100, (res.score * 100))).toFixed(1)
      : Math.max(0, Math.min(100, (1 / (1 + res.score)) * 100)).toFixed(1);

    const scoreLabel = isSimilarity
      ? `Similarity: ${res.score.toFixed(4)}`
      : `L2 Distance: ${res.score.toFixed(4)}`;

    html += `
      <div class="result-card">
        <div class="result-top">
          <div style="display:flex; align-items:center; gap:8px;">
            <span class="result-rank">#${idx + 1}</span>
            <span class="result-id">${escapeHtml(res.id)}</span>
          </div>
          <span class="result-score">${scoreLabel}</span>
        </div>
        <div class="score-bar-bg">
          <div class="score-bar-fill" style="width: ${scorePct}%"></div>
        </div>
        ${metaTags ? `<div class="meta-tags">${metaTags}</div>` : ''}
      </div>
    `;
  });

  container.innerHTML = html;
}

function setupEventListeners() {
  // Preset selector
  const presetSelect = document.getElementById('query-preset-select');
  presetSelect.addEventListener('change', () => {
    const val = presetSelect.value;
    if (PRESETS[val]) {
      document.getElementById('input-query-vector').value = PRESETS[val].join(', ');
      executeSearch();
    }
  });
  // Default to first preset
  document.getElementById('input-query-vector').value = PRESETS['preset-ai'].join(', ');

  // Search button
  document.getElementById('btn-execute-search').addEventListener('click', executeSearch);

  // TopK Slider
  const slider = document.getElementById('slider-topk');
  slider.addEventListener('input', () => {
    document.getElementById('label-topk').textContent = slider.value;
    executeSearch();
  });

  // Filter input typing triggers live search
  document.getElementById('input-filter-key').addEventListener('input', executeSearch);
  document.getElementById('input-filter-val').addEventListener('input', executeSearch);

  // Collection switcher
  document.getElementById('select-collection').addEventListener('change', (e) => {
    activeColName = e.target.value;
    updateUI();
    executeSearch();
  });

  // Load demo dataset
  document.getElementById('btn-load-sample').addEventListener('click', () => {
    const active = getActiveCollection();
    if (!active) return;
    for (const doc of DEMO_DATASET) {
      active.documents.set(doc.id, {
        id: doc.id,
        embedding: [...doc.embedding],
        metadata: { ...doc.metadata }
      });
    }
    updateUI();
    executeSearch();
    showToast(`Loaded ${DEMO_DATASET.length} demo vectors into "${activeColName}"!`);
  });

  // Ingestion toggle
  const insertCard = document.getElementById('insert-form-container');
  document.getElementById('btn-toggle-insert').addEventListener('click', () => {
    insertCard.classList.toggle('active');
  });
  document.getElementById('btn-cancel-insert').addEventListener('click', () => {
    insertCard.classList.remove('active');
  });

  // Insert doc submit
  document.getElementById('btn-insert-doc').addEventListener('click', () => {
    const id = document.getElementById('input-doc-id').value.trim();
    const embStr = document.getElementById('input-doc-embedding').value.trim();
    const metaStr = document.getElementById('input-doc-meta').value.trim();

    if (!id || !embStr) {
      showToast('Please provide document ID and vector embedding.');
      return;
    }

    const embedding = embStr.split(',').map(n => parseFloat(n.trim())).filter(n => !isNaN(n));
    if (embedding.length === 0) {
      showToast('Invalid embedding numbers.');
      return;
    }

    let metadata = {};
    if (metaStr) {
      try {
        metadata = JSON.parse(metaStr);
      } catch {
        metaStr.split(',').forEach(pair => {
          const [k, v] = pair.split('=').map(s => s.trim());
          if (k) metadata[k] = v || '';
        });
      }
    }

    const active = getActiveCollection();
    active.documents.set(id, { id, embedding, metadata });
    insertCard.classList.remove('active');
    document.getElementById('input-doc-id').value = '';
    document.getElementById('input-doc-embedding').value = '';
    document.getElementById('input-doc-meta').value = '';

    updateUI();
    executeSearch();
    showToast(`Inserted document "${id}"!`);
  });

  // Mini search filter for docs explorer
  document.getElementById('input-filter-docs').addEventListener('input', renderDocuments);

  // New Collection Modal
  const modal = document.getElementById('modal-new-collection');
  document.getElementById('btn-new-collection').addEventListener('click', () => {
    modal.classList.remove('hidden');
  });
  const closeModal = () => modal.classList.add('hidden');
  document.getElementById('btn-close-modal').addEventListener('click', closeModal);
  document.getElementById('btn-close-modal-2').addEventListener('click', closeModal);

  document.getElementById('btn-create-collection-submit').addEventListener('click', () => {
    const name = document.getElementById('input-new-col-name').value.trim();
    const metric = document.getElementById('select-new-col-metric').value;
    if (!name) {
      showToast('Collection name cannot be empty');
      return;
    }
    if (collections.has(name)) {
      showToast(`Collection "${name}" already exists`);
      return;
    }

    collections.set(name, { metric, documents: new Map() });
    activeColName = name;
    closeModal();
    updateUI();
    showToast(`Created collection "${name}" with ${metric} metric!`);
  });

  // Benchmark button (1,000 vectors)
  document.getElementById('btn-run-benchmark').addEventListener('click', () => {
    const active = getActiveCollection();
    if (!active) return;
    const count = 1000;
    const dim = 128;

    showToast(`Generating & indexing ${count} vectors (dim=${dim})...`);

    setTimeout(() => {
      const t0 = performance.now();
      for (let i = 0; i < count; ++i) {
        const id = `bench-${i}`;
        const emb = new Array(dim);
        for (let d = 0; d < dim; ++d) emb[d] = Math.random() * 2 - 1;
        active.documents.set(id, {
          id,
          embedding: emb,
          metadata: { batch: 'benchmark', shard: String(i % 10) }
        });
      }
      const tIndex = performance.now() - t0;

      // Query benchmark
      const q = new Array(dim);
      for (let d = 0; d < dim; ++d) q[d] = Math.random() * 2 - 1;

      const tQ0 = performance.now();
      const queries = 20;
      for (let k = 0; k < queries; ++k) {
        let maxScore = -Infinity;
        for (const doc of active.documents.values()) {
          const s = cosineSimilarity(doc.embedding, q);
          if (s > maxScore) maxScore = s;
        }
      }
      const avgQueryTime = ((performance.now() - tQ0) / queries).toFixed(3);

      updateUI();
      showToast(`Benchmark complete: Indexed 1k in ${tIndex.toFixed(1)}ms. Query latency: ${avgQueryTime}ms!`);
    }, 50);
  });

  // Save to IndexedDB
  document.getElementById('btn-save-idb').addEventListener('click', async () => {
    try {
      const bytes = BinarySerializer.serializeDatabase(collections);
      await idb.save('database_snapshot', bytes);
      showToast(`Database saved to browser IndexedDB (${(bytes.length / 1024).toFixed(1)} KB)!`);
    } catch (err) {
      console.error(err);
      showToast('Error saving to IndexedDB: ' + err.message);
    }
  });

  // Export .latd file
  document.getElementById('btn-export-file').addEventListener('click', () => {
    try {
      const bytes = BinarySerializer.serializeDatabase(collections);
      const blob = new Blob([bytes], { type: 'application/octet-stream' });
      const url = URL.createObjectURL(blob);
      const a = document.createElement('a');
      a.href = url;
      a.download = `lattice_db_${Date.now()}.latd`;
      a.click();
      URL.revokeObjectURL(url);
      showToast('Database exported as .latd snapshot file!');
    } catch (err) {
      console.error(err);
      showToast('Error exporting file: ' + err.message);
    }
  });

  // Import .latd file
  document.getElementById('input-import-file').addEventListener('change', (e) => {
    const file = e.target.files?.[0];
    if (!file) return;
    const reader = new FileReader();
    reader.onload = () => {
      try {
        const buffer = new Uint8Array(reader.result);
        const imported = BinarySerializer.deserializeDatabase(buffer);
        collections.clear();
        for (const [name, entry] of imported.entries()) {
          const docsMap = new Map();
          entry.docs.forEach(d => docsMap.set(d.id, d));
          collections.set(name, {
            metric: entry.metric,
            documents: docsMap
          });
        }
        activeColName = collections.keys().next().value || 'articles';
        updateUI();
        executeSearch();
        showToast(`Imported ${collections.size} collections from "${file.name}"!`);
      } catch (err) {
        console.error(err);
        showToast('Error importing file: ' + err.message);
      }
    };
    reader.readAsArrayBuffer(file);
  });
}

async function loadFromIndexedDBOnStartup() {
  try {
    const bytes = await idb.load('database_snapshot');
    if (bytes) {
      const imported = BinarySerializer.deserializeDatabase(bytes);
      collections.clear();
      for (const [name, entry] of imported.entries()) {
        const docsMap = new Map();
        entry.docs.forEach(d => docsMap.set(d.id, d));
        collections.set(name, {
          metric: entry.metric,
          documents: docsMap
        });
      }
      activeColName = collections.keys().next().value || 'articles';
      updateUI();
      executeSearch();
      showToast('Restored previous database state from IndexedDB!');
    } else {
      // Auto-load demo dataset for instant interactivity
      document.getElementById('btn-load-sample').click();
    }
  } catch (err) {
    console.warn('Could not restore from IndexedDB:', err);
    document.getElementById('btn-load-sample').click();
  }
}

function escapeHtml(str) {
  return String(str)
    .replace(/&/g, '&amp;')
    .replace(/</g, '&lt;')
    .replace(/>/g, '&gt;')
    .replace(/"/g, '&quot;');
}

// Start app
window.addEventListener('DOMContentLoaded', init);

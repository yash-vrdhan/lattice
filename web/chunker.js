// Paragraph/heading-aware chunker. Pure ES module: used by the browser worker
// and by bench/embed_corpus.mjs, so keep it free of DOM / Node APIs.

function splitLong(block, target) {
  const sentences = block.match(/[^.!?\n]+(?:[.!?]+["')\]]*\s*|\n|$)/g) || [block];
  const out = [];
  let cur = '';
  for (const s of sentences) {
    if (cur && cur.length + s.length > target) { out.push(cur.trim()); cur = ''; }
    if (s.length > target * 1.5) {            // no punctuation: hard split
      for (let i = 0; i < s.length; i += target) out.push(s.slice(i, i + target).trim());
    } else cur += s;
  }
  if (cur.trim()) out.push(cur.trim());
  return out;
}

/**
 * Split text into ~target-character chunks on paragraph boundaries. A heading
 * always starts a new chunk (no overlap across sections); within a section each
 * chunk starts with the last `overlap` characters of the previous one.
 * @param {string} text
 * @param {string} source  file name, kept on every chunk
 * @param {{target?:number, overlap?:number}} [opts]
 * @returns {{source:string, index:number, text:string}[]}
 */
export function chunkText(text, source, opts = {}) {
  const target = opts.target ?? 500;
  const overlap = opts.overlap ?? 60;
  const blocks = text.replace(/\r\n?/g, '\n').split(/\n{2,}/).map((b) => b.trim()).filter(Boolean);
  const pieces = [];
  for (const b of blocks) {
    if (b.length <= target) pieces.push(b);
    else pieces.push(...splitLong(b, target));
  }

  const chunks = [];
  let cur = '';        // current chunk text (including carried overlap)
  let fresh = 0;       // characters of new (non-overlap) content in cur
  const flush = (carry) => {
    const t = cur.trim();
    if (fresh > 0 && t) chunks.push({ source, index: chunks.length, text: t });
    if (carry && overlap && t) {
      const tail = t.slice(-overlap);
      const sp = tail.indexOf(' ');
      cur = (sp >= 0 ? tail.slice(sp + 1) : tail) + '\n\n';
    } else cur = '';
    fresh = 0;
  };
  for (const p of pieces) {
    const heading = /^#{1,6}\s/.test(p);
    if (heading) flush(false);
    else if (fresh > 0 && cur.length + p.length > target) flush(true);
    cur += p + '\n\n';
    fresh += p.length;
  }
  flush(false);
  return chunks;
}

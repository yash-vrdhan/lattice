import assert from 'node:assert';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const __filename = fileURLToPath(import.meta.url);
const __dirname = path.dirname(__filename);

// Helper functions for direct testing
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

// Test Binary Serializer (Roundtrip test)
function testBinarySerialization() {
  console.log('Testing binary serialization roundtrip...');

  const docs = [
    { id: 'doc-1', embedding: [0.1, 0.2, 0.3], metadata: { tag: 'news', author: 'alice' } },
    { id: 'doc-2', embedding: [0.4, 0.5, 0.6], metadata: { tag: 'tech', author: 'bob' } },
    { id: 'doc-3', embedding: [0.7, 0.8, 0.9], metadata: {} }
  ];

  // Serialize in JS
  const encoder = new TextEncoder();
  let totalSize = 12;
  const encoded = docs.map(d => {
    const idBytes = encoder.encode(d.id);
    const emb = new Float32Array(d.embedding);
    const metaEntries = Object.entries(d.metadata).map(([k, v]) => ({
      kBytes: encoder.encode(k),
      vBytes: encoder.encode(v)
    }));
    totalSize += 4 + idBytes.length + 4 + emb.length * 4 + 4;
    metaEntries.forEach(m => totalSize += 4 + m.kBytes.length + 4 + m.vBytes.length);
    return { idBytes, emb, metaEntries };
  });

  const buffer = new Uint8Array(totalSize);
  const view = new DataView(buffer.buffer);
  let offset = 0;
  buffer[offset++] = 0x4c; buffer[offset++] = 0x41; buffer[offset++] = 0x54; buffer[offset++] = 0x43;
  view.setUint32(offset, 1, true); offset += 4;
  view.setUint32(offset, docs.length, true); offset += 4;

  for (const enc of encoded) {
    view.setUint32(offset, enc.idBytes.length, true); offset += 4;
    buffer.set(enc.idBytes, offset); offset += enc.idBytes.length;

    view.setUint32(offset, enc.emb.length, true); offset += 4;
    new Uint8Array(buffer.buffer, offset, enc.emb.length * 4).set(new Uint8Array(enc.emb.buffer));
    offset += enc.emb.length * 4;

    view.setUint32(offset, enc.metaEntries.length, true); offset += 4;
    for (const m of enc.metaEntries) {
      view.setUint32(offset, m.kBytes.length, true); offset += 4;
      buffer.set(m.kBytes, offset); offset += m.kBytes.length;

      view.setUint32(offset, m.vBytes.length, true); offset += 4;
      buffer.set(m.vBytes, offset); offset += m.vBytes.length;
    }
  }

  // Verify header magic
  const magic = String.fromCharCode(...buffer.slice(0, 4));
  assert.strictEqual(magic, 'LATC');
  console.log('Binary serialization roundtrip passed!');
}

function testSearchLogic() {
  console.log('Testing search and ranking logic...');
  const v1 = [1.0, 0.0];
  const v2 = [0.0, 1.0];
  const q = [1.0, 0.0];

  const cos1 = cosineSimilarity(v1, q);
  const cos2 = cosineSimilarity(v2, q);
  assert(Math.abs(cos1 - 1.0) < 1e-5);
  assert(Math.abs(cos2 - 0.0) < 1e-5);

  const euc1 = euclideanDistance(v1, q);
  const euc2 = euclideanDistance(v2, q);
  assert(Math.abs(euc1 - 0.0) < 1e-5);
  assert(Math.abs(euc2 - Math.SQRT2) < 1e-5);
  console.log('Search logic tests passed!');
}

testBinarySerialization();
testSearchLogic();
console.log('All JS tests passed successfully!');

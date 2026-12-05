// Switch point between the development shim and the real WASM wrapper.
// TODO(T10): replace this file with the real wrapper, which loads ./dist/lattice.js
// and ./dist/lattice.wasm, and exports { Lattice } with the same contract.
export { Lattice } from './lattice_shim.js';

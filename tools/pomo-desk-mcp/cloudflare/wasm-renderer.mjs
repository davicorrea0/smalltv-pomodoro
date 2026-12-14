import { Buffer } from 'node:buffer';
import { decodeFrames } from '../preview-core.mjs';

const encoder = new TextEncoder();
const decoder = new TextDecoder('utf-8');

const wasiStub = {
  wasi_snapshot_preview1: {
    fd_close: () => 0,
    fd_seek: () => 0,
    fd_write: () => 0,
    proc_exit: () => {},
    environ_sizes_get: () => 0,
    environ_get: () => 0,
    clock_time_get: () => 0
  }
};

export function createWasmRunner(wasmModule) {
  let instance = null;
  let initialized = false;

  function ensureInstance() {
    if (!instance) {
      instance = new WebAssembly.Instance(wasmModule, wasiStub);
    }
    const ex = instance.exports;
    if (!initialized) {
      if (typeof ex._initialize === 'function') ex._initialize();
      initialized = true;
    }
    return ex;
  }

  return async function runWasm(request) {
    const ex = ensureInstance();
    const payload = encoder.encode(JSON.stringify(request));
    const cap = ex.previa_in_cap();
    if (payload.length > cap) {
      return { code: 1, err: 'pedido grande demais', frames: [] };
    }
    const inPtr = ex.previa_in_ptr();
    new Uint8Array(ex.memory.buffer, inPtr, cap).set(payload);

    const code = ex.previa_run(payload.length);
    const errLen = ex.previa_err_len();
    const errPtr = ex.previa_err_ptr();
    const err = errLen > 0 ? decoder.decode(new Uint8Array(ex.memory.buffer, errPtr, errLen)) : '';

    const outLen = ex.previa_out_len();
    const outPtr = ex.previa_out_ptr();
    if (outLen === 0 || outPtr === 0) {
      return { code, err, frames: [] };
    }
    const outCopy = Buffer.from(new Uint8Array(ex.memory.buffer, outPtr, outLen));
    return { code, err, frames: decodeFrames(outCopy) };
  };
}

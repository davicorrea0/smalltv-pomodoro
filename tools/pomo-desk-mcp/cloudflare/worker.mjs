import wasmModule from './dist/previa-miniapp.wasm';
import { REFERENCES } from './dist/references.generated.mjs';
import { createWorkerApp } from './app.mjs';

let cachedApp = null;

function getApp() {
  if (!cachedApp) {
    cachedApp = createWorkerApp({ wasmModule, references: REFERENCES });
  }
  return cachedApp;
}

export { createWorkerApp };

export default {
  fetch(request) {
    return getApp().fetch(request);
  }
};

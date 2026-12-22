const esbuild = require('esbuild');
const fs = require('fs');
const path = require('path');

const raiz = path.join(__dirname, '..');
const dist = path.join(raiz, 'dist');
fs.rmSync(dist, { recursive: true, force: true });
esbuild.buildSync({
  entryPoints: [path.join(raiz, 'src/editor.js')],
  bundle: true,
  minify: true,
  format: 'iife',
  target: 'chrome140',
  outdir: dist,
  loader: { '.woff2': 'file', '.woff': 'file' },
  define: { 'process.env.NODE_ENV': '"production"', __VUE_OPTIONS_API__: 'false', __VUE_PROD_DEVTOOLS__: 'false', __VUE_PROD_HYDRATION_MISMATCH_DETAILS__: 'false' },
  logLevel: 'warning',
});
fs.copyFileSync(path.join(raiz, 'src/index.html'), path.join(dist, 'index.html'));

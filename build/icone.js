// Gera icone.png e icone.ico a partir de icone.svg: node_modules/.bin/electron build/icone.js
const { app, BrowserWindow } = require('electron');
const fs = require('fs');
const path = require('path');

const TAMANHOS = [16, 20, 24, 32, 40, 48, 64, 128, 256];
const svg = fs.readFileSync(path.join(__dirname, 'icone.svg'), 'utf8');

app.whenReady().then(async () => {
  const win = new BrowserWindow({ show: false });
  await win.loadURL('about:blank');
  const png = async (lado) => {
    const url = await win.webContents.executeJavaScript(`(async () => {
      const img = new Image();
      img.src = 'data:image/svg+xml,' + encodeURIComponent(${JSON.stringify(svg)}.replace('<svg ', '<svg width="${lado}" height="${lado}" '));
      await img.decode();
      const c = document.createElement('canvas');
      c.width = c.height = ${lado};
      c.getContext('2d').drawImage(img, 0, 0, ${lado}, ${lado});
      return c.toDataURL('image/png');
    })()`);
    return Buffer.from(url.split(',')[1], 'base64');
  };
  fs.writeFileSync(path.join(__dirname, 'icone.png'), await png(512));

  const imagens = [];
  for (const t of TAMANHOS) imagens.push(await png(t));
  const cabecalho = Buffer.alloc(6 + 16 * imagens.length);
  cabecalho.writeUInt16LE(1, 2);
  cabecalho.writeUInt16LE(imagens.length, 4);
  let posicao = cabecalho.length;
  imagens.forEach((img, i) => {
    const o = 6 + 16 * i;
    cabecalho[o] = cabecalho[o + 1] = TAMANHOS[i] % 256;
    cabecalho.writeUInt16LE(1, o + 4);
    cabecalho.writeUInt16LE(32, o + 6);
    cabecalho.writeUInt32LE(img.length, o + 8);
    cabecalho.writeUInt32LE(posicao, o + 12);
    posicao += img.length;
  });
  fs.writeFileSync(path.join(__dirname, 'icone.ico'), Buffer.concat([cabecalho, ...imagens]));
  app.quit();
});

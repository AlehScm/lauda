const { app, BrowserWindow, Menu, dialog, ipcMain, nativeTheme, session, shell } = require('electron');
const fs = require('fs');
const path = require('path');
const { fileURLToPath, pathToFileURL } = require('url');
const { decodificar, codificar, FORMATO_NOVO } = require('./arquivo');

if (process.env.LAUDA_DADOS) app.setPath('userData', process.env.LAUDA_DADOS);

const EXT_MD = /\.(md|markdown|mdown|mkd|txt)$/i;
const EXT_IMG = /\.(png|jpe?g|gif|webp|svg|avif|bmp)$/i;
const FILTRO_MD = [
  { name: 'Markdown', extensions: ['md', 'markdown', 'mdown', 'mkd', 'txt'] },
  { name: 'Todos os arquivos', extensions: ['*'] },
];
const ALTURA_BARRA = 40;

const docs = new Map();
let prefs = { recentes: [], tema: 'system', sumario: true, janela: { width: 1080, height: 800 } };

const arquivoPrefs = () => path.join(app.getPath('userData'), 'preferencias.json');
function lerPrefs() {
  try {
    prefs = { ...prefs, ...JSON.parse(fs.readFileSync(arquivoPrefs(), 'utf8')) };
  } catch {}
}
function gravarPrefs() {
  try {
    fs.writeFileSync(arquivoPrefs(), JSON.stringify(prefs, null, 2));
  } catch {}
}

const coresBarra = () =>
  nativeTheme.shouldUseDarkColors
    ? { color: '#161d25', symbolColor: '#c9d3dc', height: ALTURA_BARRA }
    : { color: '#e9eef1', symbolColor: '#33424f', height: ALTURA_BARRA };

const mesmoCaminho = (a, b) => a && b && path.resolve(a).toLowerCase() === path.resolve(b).toLowerCase();
const docDe = (evento) => docs.get(BrowserWindow.fromWebContents(evento.sender)?.id);
const caminhosDe = (argv, cwd) =>
  argv.slice(1).filter((a) => !a.startsWith('-') && EXT_MD.test(a)).map((a) => path.resolve(cwd, a));

function erro(win, message, e) {
  const motivos = { ENOENT: 'O arquivo não existe mais nesse lugar.', EACCES: 'O Windows não deu permissão para esse arquivo.', EPERM: 'O arquivo está protegido ou é somente leitura.', EBUSY: 'Outro programa está usando o arquivo.', ENOSPC: 'O disco está cheio.' };
  return dialog.showMessageBox(win, { type: 'error', message, detail: motivos[e.code] || e.message });
}

function lembrarRecente(caminho) {
  prefs.recentes = [caminho, ...prefs.recentes.filter((r) => !mesmoCaminho(r, caminho))].slice(0, 10);
  gravarPrefs();
  montarMenu();
}

function vigiar(doc) {
  doc.vigia?.close();
  doc.vigia = null;
  if (!doc.caminho) return;
  const nome = path.basename(doc.caminho).toLowerCase();
  let espera;
  try {
    doc.vigia = fs.watch(path.dirname(doc.caminho), (_tipo, alterado) => {
      if (alterado && alterado.toLowerCase() !== nome) return;
      clearTimeout(espera);
      espera = setTimeout(() => conferirDisco(doc), 200);
    });
    doc.vigia.on('error', () => doc.vigia?.close());
  } catch {}
}

function conferirDisco(doc) {
  if (doc.win.isDestroyed() || !doc.caminho) return;
  let atual;
  try {
    atual = fs.readFileSync(doc.caminho);
  } catch {
    return;
  }
  if (doc.bytes && atual.equals(doc.bytes)) return;
  if (doc.avisado && atual.equals(doc.avisado)) return;
  doc.avisado = atual;
  doc.win.webContents.send('mudou-no-disco');
}

function pacote(doc, texto) {
  return {
    texto,
    nome: doc.caminho ? path.basename(doc.caminho) : 'Sem título',
    caminho: doc.caminho,
    base: doc.caminho ? pathToFileURL(path.dirname(doc.caminho) + path.sep).href : null,
    sumario: prefs.sumario,
  };
}

function carregar(doc, caminho) {
  const bytes = fs.readFileSync(caminho);
  const { texto, formato } = decodificar(bytes);
  Object.assign(doc, { caminho, bytes, formato, avisado: null, sujo: false });
  doc.win.setTitle(`${path.basename(caminho)} - Lauda`);
  vigiar(doc);
  return pacote(doc, texto);
}

function novaJanela(caminho) {
  const foco = BrowserWindow.getFocusedWindow();
  const pos = foco ? { x: foco.getPosition()[0] + 32, y: foco.getPosition()[1] + 32 } : {};
  const win = new BrowserWindow({
    ...prefs.janela,
    ...pos,
    minWidth: 480,
    minHeight: 360,
    show: false,
    title: 'Lauda',
    ...(app.isPackaged ? {} : { icon: path.join(__dirname, '../build/icone.ico') }),
    backgroundColor: nativeTheme.shouldUseDarkColors ? '#1c242d' : '#ffffff',
    titleBarStyle: 'hidden',
    titleBarOverlay: coresBarra(),
    webPreferences: { preload: path.join(__dirname, 'preload.js'), contextIsolation: true, sandbox: true, nodeIntegration: false },
  });
  const doc = { win, caminho: null, bytes: null, formato: FORMATO_NOVO, sujo: false, inicial: caminho, liberado: false };
  const id = win.id;
  docs.set(id, doc);

  const wc = win.webContents;
  wc.setWindowOpenHandler(() => ({ action: 'deny' }));
  wc.on('will-navigate', (e) => e.preventDefault());
  wc.on('render-process-gone', () => {
    doc.liberado = true;
  });
  wc.on('context-menu', (_e, p) => menuContexto(win, p));
  try {
    wc.session.setSpellCheckerLanguages(['pt-BR', 'en-US']);
  } catch {}

  win.once('ready-to-show', () => win.show());
  win.on('close', (e) => {
    if (!win.isMaximized() && !win.isMinimized()) {
      const { width, height } = win.getBounds();
      prefs.janela = { width, height };
      gravarPrefs();
    }
    if (doc.liberado || !doc.carregado) return;
    e.preventDefault();
    wc.send('quer-fechar');
  });
  win.on('closed', () => {
    doc.vigia?.close();
    docs.delete(id);
  });
  win.loadFile(path.join(__dirname, '../dist/index.html'));
}

function abrir(caminho, origem) {
  for (const d of docs.values()) {
    if (mesmoCaminho(d.caminho || d.inicial, caminho)) {
      if (d.win.isMinimized()) d.win.restore();
      d.win.focus();
      return;
    }
  }
  if (!fs.existsSync(caminho)) {
    prefs.recentes = prefs.recentes.filter((r) => !mesmoCaminho(r, caminho));
    gravarPrefs();
    montarMenu();
    erro(origem, `Não foi possível abrir ${path.basename(caminho)}`, { code: 'ENOENT' });
    return;
  }
  const atual = origem && docs.get(origem.id);
  if (atual && atual.carregado && !atual.caminho && !atual.sujo) {
    try {
      atual.win.webContents.send('carregar', carregar(atual, caminho));
      lembrarRecente(caminho);
    } catch (e) {
      erro(origem, `Não foi possível abrir ${path.basename(caminho)}`, e);
    }
    return;
  }
  novaJanela(caminho);
}

async function escolherEAbrir(win) {
  const { filePaths } = await dialog.showOpenDialog(win, { properties: ['openFile', 'multiSelections'], filters: FILTRO_MD });
  filePaths.forEach((c) => abrir(c, win));
}

ipcMain.on('pronto', (e) => {
  const doc = docDe(e);
  let dados = pacote(doc, '');
  if (doc.inicial) {
    const caminho = doc.inicial;
    doc.inicial = null;
    try {
      dados = carregar(doc, caminho);
      lembrarRecente(caminho);
    } catch (err) {
      erro(doc.win, `Não foi possível abrir ${path.basename(caminho)}`, err);
    }
  }
  doc.carregado = true;
  e.sender.send('carregar', dados);
});

ipcMain.on('sujo', (e, valor) => {
  docDe(e).sujo = !!valor;
});

ipcMain.handle('recarregar', (e) => {
  const doc = docDe(e);
  try {
    return carregar(doc, doc.caminho);
  } catch (err) {
    erro(doc.win, 'Não foi possível recarregar o arquivo', err);
    return null;
  }
});

ipcMain.handle('salvar', async (e, texto, como) => {
  const doc = docDe(e);
  let destino = doc.caminho;
  if (como || !destino) {
    const titulo = (texto.match(/^#\s+(.+)$/m)?.[1] || 'Sem título').replace(/[\\/:*?"<>|`*_[\]]/g, '').trim().slice(0, 80);
    const r = await dialog.showSaveDialog(doc.win, { defaultPath: destino || path.join(app.getPath('documents'), `${titulo || 'Sem título'}.md`), filters: FILTRO_MD });
    if (r.canceled) return null;
    destino = r.filePath;
  } else if (doc.bytes && fs.existsSync(destino) && !fs.readFileSync(destino).equals(doc.bytes)) {
    const { response } = await dialog.showMessageBox(doc.win, {
      type: 'warning',
      message: `${path.basename(destino)} foi alterado por outro programa`,
      detail: 'Salvar agora apaga as alterações feitas fora do Lauda.',
      buttons: ['Salvar por cima', 'Cancelar'],
      defaultId: 1,
      cancelId: 1,
    });
    if (response !== 0) return null;
  }
  try {
    const bytes = codificar(texto, doc.formato);
    fs.writeFileSync(destino, bytes);
    const mudou = !mesmoCaminho(doc.caminho, destino);
    Object.assign(doc, { caminho: destino, bytes, avisado: null });
    if (mudou) {
      doc.win.setTitle(`${path.basename(destino)} - Lauda`);
      vigiar(doc);
      lembrarRecente(destino);
    }
    const { texto: _t, ...dados } = pacote(doc, '');
    return dados;
  } catch (err) {
    await erro(doc.win, 'Não foi possível salvar o arquivo', err);
    return null;
  }
});

ipcMain.handle('confirmar-fechar', async (e) => {
  const doc = docDe(e);
  const { response } = await dialog.showMessageBox(doc.win, {
    type: 'question',
    message: `Salvar as alterações em ${doc.caminho ? path.basename(doc.caminho) : 'Sem título'}?`,
    detail: 'Se você não salvar, as alterações serão perdidas.',
    buttons: ['Salvar', 'Não salvar', 'Cancelar'],
    defaultId: 0,
    cancelId: 2,
  });
  return ['salvar', 'descartar', 'cancelar'][response];
});

ipcMain.on('fechar', (e) => {
  const doc = docDe(e);
  doc.liberado = true;
  doc.win.close();
});

ipcMain.on('abrir-caminho', (e, caminho) => {
  if (EXT_MD.test(caminho)) abrir(caminho, docDe(e).win);
});

ipcMain.on('abrir-link', (e, href) => {
  const doc = docDe(e);
  if (/^(https?|mailto):/i.test(href)) {
    shell.openExternal(href);
    return;
  }
  if (!doc.caminho) return;
  let alvo;
  try {
    const base = pathToFileURL(doc.caminho);
    const url = new URL(href.replace(/\\/g, '/'), base);
    if (url.protocol !== 'file:' || url.host) return;
    url.hash = '';
    url.search = '';
    alvo = fileURLToPath(url);
  } catch {
    return;
  }
  if (!fs.existsSync(alvo) && fs.existsSync(`${alvo}.md`)) alvo += '.md';
  if (EXT_MD.test(alvo)) abrir(alvo, doc.win);
  else if (fs.existsSync(alvo)) shell.showItemInFolder(alvo);
  else erro(doc.win, `Não foi possível abrir ${path.basename(alvo)}`, { code: 'ENOENT' });
});

const paraMd = (doc, arquivo) => encodeURI(path.relative(path.dirname(doc.caminho), arquivo).replace(/\\/g, '/')).replace(/[()#?]/g, (c) => '%' + c.charCodeAt(0).toString(16));

async function exigirCaminho(doc) {
  if (doc.caminho) return true;
  await dialog.showMessageBox(doc.win, { type: 'info', message: 'Salve o documento antes de pôr imagens', detail: 'A imagem fica guardada ao lado do arquivo .md, então ele precisa existir primeiro.' });
  return false;
}

ipcMain.handle('escolher-imagem', async (e) => {
  const doc = docDe(e);
  if (!(await exigirCaminho(doc))) return null;
  const { filePaths } = await dialog.showOpenDialog(doc.win, { defaultPath: path.dirname(doc.caminho), properties: ['openFile'], filters: [{ name: 'Imagens', extensions: ['png', 'jpg', 'jpeg', 'gif', 'webp', 'svg', 'avif', 'bmp'] }] });
  if (!filePaths[0]) return null;
  const src = path.parse(filePaths[0]).root.toLowerCase() === path.parse(doc.caminho).root.toLowerCase() ? paraMd(doc, filePaths[0]) : pathToFileURL(filePaths[0]).href;
  return { src, alt: path.parse(filePaths[0]).name };
});

ipcMain.handle('guardar-imagem', async (e, nome, bytes) => {
  const doc = docDe(e);
  if (!(await exigirCaminho(doc))) return null;
  let base = path.basename(String(nome)).replace(/[<>:"/\\|?*\x00-\x1f]/g, '');
  if (!EXT_IMG.test(base)) return null;
  if (/^image\.png$/i.test(base)) base = `colada-${new Date().toISOString().slice(0, 19).replace(/[T:]/g, '-')}.png`;
  try {
    const pasta = path.join(path.dirname(doc.caminho), 'imagens');
    fs.mkdirSync(pasta, { recursive: true });
    const { name, ext } = path.parse(base);
    let destino = path.join(pasta, base);
    for (let n = 2; fs.existsSync(destino); n++) destino = path.join(pasta, `${name}-${n}${ext}`);
    fs.writeFileSync(destino, Buffer.from(bytes), { flag: 'wx' });
    return { src: paraMd(doc, destino), alt: name };
  } catch (err) {
    await erro(doc.win, 'Não foi possível guardar a imagem', err);
    return null;
  }
});

ipcMain.on('sumario', (_e, aberto) => {
  prefs.sumario = !!aberto;
  gravarPrefs();
});

ipcMain.on('menu', (e, x, y) => {
  Menu.getApplicationMenu().popup({ window: docDe(e).win, x: Math.round(x), y: Math.round(y) });
});

function menuContexto(win, p) {
  const itens = [];
  if (p.misspelledWord) {
    p.dictionarySuggestions.slice(0, 5).forEach((s) => itens.push({ label: s, click: () => win.webContents.replaceMisspelling(s) }));
    itens.push({ label: 'Adicionar ao dicionário', click: () => win.webContents.session.addWordToSpellCheckerDictionary(p.misspelledWord) }, { type: 'separator' });
  }
  if (p.isEditable) itens.push({ role: 'cut', label: 'Recortar', enabled: p.editFlags.canCut });
  itens.push({ role: 'copy', label: 'Copiar', enabled: p.editFlags.canCopy });
  if (p.isEditable) itens.push({ role: 'paste', label: 'Colar' }, { role: 'pasteAndMatchStyle', label: 'Colar sem formatação' });
  itens.push({ type: 'separator' }, { role: 'selectAll', label: 'Selecionar tudo' });
  Menu.buildFromTemplate(itens).popup({ window: win });
}

function montarMenu() {
  const cmd = (nome) => (_i, win) => win?.webContents.send('comando', nome);
  const tema = (valor, label) => ({
    label,
    type: 'radio',
    checked: prefs.tema === valor,
    click: () => {
      prefs.tema = valor;
      nativeTheme.themeSource = valor;
      gravarPrefs();
    },
  });
  const recentes = prefs.recentes.map((c) => ({ label: c.replace(/&/g, '&&'), click: (_i, win) => abrir(c, win) }));
  Menu.setApplicationMenu(
    Menu.buildFromTemplate([
      { label: 'Novo', accelerator: 'Ctrl+N', click: () => novaJanela() },
      { label: 'Abrir…', accelerator: 'Ctrl+O', click: (_i, win) => escolherEAbrir(win) },
      { label: 'Abrir recente', enabled: recentes.length > 0, submenu: recentes.length ? recentes : [{ label: 'Nenhum arquivo' }] },
      { type: 'separator' },
      { label: 'Salvar', accelerator: 'Ctrl+S', click: cmd('salvar') },
      { label: 'Salvar como…', accelerator: 'Ctrl+Shift+S', click: cmd('salvar-como') },
      { type: 'separator' },
      { label: 'Localizar', accelerator: 'Ctrl+F', click: cmd('localizar') },
      { label: 'Ver código Markdown', accelerator: 'Ctrl+/', click: cmd('codigo') },
      { label: 'Mostrar ou ocultar sumário', accelerator: 'Ctrl+\\', click: cmd('sumario') },
      { type: 'separator' },
      { label: 'Tema', submenu: [tema('system', 'Igual ao Windows'), tema('light', 'Claro'), tema('dark', 'Escuro')] },
      {
        label: 'Zoom',
        submenu: [
          { role: 'zoomIn', label: 'Aumentar', accelerator: 'Ctrl+=' },
          { role: 'zoomOut', label: 'Diminuir', accelerator: 'Ctrl+-' },
          { role: 'resetZoom', label: 'Tamanho normal', accelerator: 'Ctrl+0' },
        ],
      },
      { type: 'separator' },
      { label: 'Fechar janela', accelerator: 'Ctrl+W', click: (_i, win) => win?.close() },
    ])
  );
}

if (!app.requestSingleInstanceLock()) {
  app.quit();
} else {
  app.on('second-instance', (_e, argv, cwd) => {
    const caminhos = caminhosDe(argv, cwd);
    if (caminhos.length) caminhos.forEach((c) => abrir(c, BrowserWindow.getFocusedWindow()));
    else novaJanela();
  });
  nativeTheme.on('updated', () => {
    for (const { win } of docs.values()) win.setTitleBarOverlay(coresBarra());
  });
  app.on('window-all-closed', () => app.quit());
  app.whenReady().then(() => {
    app.setAppUserModelId('br.lauda.editor');
    // file://servidor/... faria o Windows enviar a credencial do usuário a um servidor citado no documento.
    session.defaultSession.webRequest.onBeforeRequest({ urls: ['file://*/*'] }, (d, cb) => cb({ cancel: new URL(d.url).host !== '' }));
    lerPrefs();
    nativeTheme.themeSource = prefs.tema;
    montarMenu();
    const caminhos = caminhosDe(process.argv, process.cwd()).filter((c) => fs.existsSync(c));
    if (caminhos.length) caminhos.forEach((c) => novaJanela(c));
    else novaJanela();
  });
}

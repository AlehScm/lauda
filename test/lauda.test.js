const { test, after } = require('node:test');
const assert = require('node:assert/strict');
const fs = require('fs');
const os = require('os');
const path = require('path');
const { _electron } = require('playwright-core');
const { decodificar, codificar } = require('../src/arquivo');

const pasta = fs.mkdtempSync(path.join(os.tmpdir(), 'lauda-'));
const raiz = path.join(__dirname, '..');
const alvo = process.env.LAUDA_EXE;
const abertos = [];

const EXEMPLO = `---
tags: [projeto, teste]
status: ativo
---

# Plano do projeto

Um parágrafo com **negrito**, __negrito alternativo__, *itálico*, _outro_ e \`código\`.
Preço entre R$ 10 e R$ 20, variável snake_case_longa e [[nota do Obsidian|apelido]].

* item com asterisco
* outro item
    * recuo de quatro espaços

1) primeiro
2) segundo

- [ ] tarefa aberta
- [x] tarefa feita

> [!note] Aviso
> Texto do aviso com [[outra_nota]].

Título sublinhado
-----------------

| Coluna A | B |
|:--|--:|
| um | 2 |

~~~js
const a = 1;
~~~

<div align="center">html</div>

![alt da imagem](imagens/foto%20um.png)

Linha com quebra  
dura e [referência][ref].

***

Fim do texto.

[ref]: https://example.com "Exemplo"
`;

async function lancar(arquivo, dados) {
  const app = await _electron.launch({
    ...(alvo ? { executablePath: alvo } : {}),
    args: [...(alvo ? [] : [raiz]), ...(arquivo ? [arquivo] : [])],
    env: { ...process.env, LAUDA_DADOS: dados || fs.mkdtempSync(path.join(pasta, 'dados-')) },
  });
  abertos.push([app, app.process()]);
  const pagina = await app.firstWindow();
  const erros = [];
  pagina.on('pageerror', (e) => erros.push(String(e)));
  pagina.on('console', (m) => m.type() === 'error' && !/ERR_FILE_NOT_FOUND/.test(m.text()) && erros.push(m.text()));
  await pagina.waitForSelector('.ProseMirror');
  await pagina.waitForFunction(() => document.getElementById('nome').textContent);
  await pagina.waitForTimeout(400);
  return { app, pagina, erros };
}
const comando = (app, nome) => app.evaluate(({ BrowserWindow }, n) => BrowserWindow.getAllWindows()[0].webContents.send('comando', n), nome);
const estado = (pagina) => pagina.textContent('#estado');
async function salvar(app, pagina) {
  await comando(app, 'salvar');
  await pagina.waitForFunction(() => document.getElementById('estado').textContent !== 'Não salvo', null, { timeout: 5000 });
}
function criar(nome, conteudo) {
  const c = path.join(pasta, nome);
  fs.writeFileSync(c, conteudo);
  return c;
}
const diferentes = (a, b) => {
  const la = a.split('\n'), lb = b.split('\n');
  return { mesmoTamanho: la.length === lb.length, linhas: lb.filter((l, i) => l !== la[i]) };
};

after(async () => {
  for (const [a, p] of abertos) {
    const saiu = p.exitCode !== null ? null : new Promise((r) => p.once('exit', r));
    await a.evaluate(({ app }) => app.exit(0)).catch(() => {});
    await saiu;
  }
  await new Promise((r) => setTimeout(r, 500));
  fs.rmSync(pasta, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 });
});

test('codificação e quebras de linha voltam iguais', () => {
  for (const b of [Buffer.from('\uFEFFolá\r\nção\r\n'), Buffer.from([0x63, 0xe7, 0xe3, 0x6f, 0x80, 0x0a]), Buffer.from('\uFEFFoi\r\n', 'utf16le'), Buffer.from('a\nb')]) {
    const { texto, formato } = decodificar(b);
    assert.ok(!texto.includes('\r'));
    assert.deepEqual(codificar(texto, formato), b);
  }
});

test('abrir e salvar sem editar não muda um byte; editar muda só o bloco', async () => {
  const original = EXEMPLO.replace(/\n/g, '\r\n');
  const arq = criar('exemplo.md', original);
  const { app, pagina, erros } = await lancar(arq);
  assert.equal(await estado(pagina), '');
  await comando(app, 'salvar');
  await pagina.waitForTimeout(500);
  assert.equal(fs.readFileSync(arq, 'utf8'), original);

  await pagina.locator('.ProseMirror p', { hasText: 'Fim do texto.' }).click();
  await pagina.keyboard.press('End');
  await pagina.keyboard.type(' Mais uma frase.');
  await pagina.waitForFunction(() => document.getElementById('estado').textContent === 'Não salvo');
  await salvar(app, pagina);
  assert.equal(fs.readFileSync(arq, 'utf8'), original.replace('Fim do texto.', 'Fim do texto. Mais uma frase.'));

  const antes = fs.readFileSync(arq, 'utf8');
  await pagina.locator('.ProseMirror p', { hasText: 'Preço entre' }).click();
  await pagina.keyboard.press('Control+End');
  await pagina.locator('.ProseMirror p', { hasText: 'Preço entre' }).click({ position: { x: 5, y: 8 } });
  await pagina.keyboard.press('Home');
  await pagina.keyboard.type('Editado: ');
  await pagina.waitForFunction(() => document.getElementById('estado').textContent === 'Não salvo');
  await salvar(app, pagina);
  const depois = fs.readFileSync(arq, 'utf8');
  const d = diferentes(antes, depois);
  assert.ok(d.mesmoTamanho, depois);
  assert.ok(d.linhas.length <= 2, d.linhas.join('\n'));
  assert.match(depois, /\[\[nota do Obsidian\|apelido\]\]/);
  assert.match(depois, /R\$ 10 e R\$ 20, variável snake_case_longa/);

  await pagina.locator('.ProseMirror blockquote p').click();
  await pagina.keyboard.press('End');
  await pagina.keyboard.type(' ok');
  await pagina.waitForFunction(() => document.getElementById('estado').textContent === 'Não salvo');
  await salvar(app, pagina);
  const aviso = fs.readFileSync(arq, 'utf8');
  assert.match(aviso, /> \[!note\] Aviso/);
  assert.match(aviso, /\[\[outra_nota\]\]/);
  assert.deepEqual(erros, []);
});

test('modo código, propriedades e desfazer', async () => {
  const arq = criar('codigo.md', EXEMPLO);
  const { app, pagina, erros } = await lancar(arq);
  await comando(app, 'codigo');
  await pagina.waitForSelector('#codigo .cm-content');
  assert.equal(await estado(pagina), '');
  await pagina.locator('#codigo .cm-content').click();
  await pagina.keyboard.press('Control+End');
  await pagina.keyboard.type('## Novo título');
  await comando(app, 'codigo');
  await pagina.waitForSelector('.ProseMirror h2:has-text("Novo título")');
  await pagina.waitForSelector('#sumario button:has-text("Novo título")');
  await pagina.click('#propriedades summary');
  await pagina.fill('#propriedades textarea', 'tags: [projeto, teste]\nstatus: pronto');
  await pagina.waitForTimeout(200);
  await salvar(app, pagina);
  const salvo = fs.readFileSync(arq, 'utf8');
  assert.equal(salvo, EXEMPLO.replace('status: ativo', 'status: pronto') + '## Novo título');

  await pagina.locator('.ProseMirror h1').click();
  await pagina.keyboard.type('XYZ');
  await pagina.waitForFunction(() => document.getElementById('estado').textContent === 'Não salvo');
  await pagina.keyboard.press('Control+z');
  await pagina.waitForFunction(() => document.getElementById('estado').textContent === '');
  assert.deepEqual(erros, []);
});

test('alteração externa recarrega se limpo e avisa se há edição', async () => {
  const arq = criar('externo.md', '# Um\n\ntexto\n');
  const { pagina } = await lancar(arq);
  fs.writeFileSync(arq, '# Dois\n\ntexto\n');
  await pagina.waitForSelector('.ProseMirror h1:has-text("Dois")');
  await pagina.locator('.ProseMirror p').first().click();
  await pagina.keyboard.type('meu ');
  await pagina.waitForFunction(() => document.getElementById('estado').textContent === 'Não salvo');
  fs.writeFileSync(arq, '# Três\n\ntexto\n');
  await pagina.waitForSelector('#aviso:not([hidden])');
  assert.equal(await pagina.textContent('.ProseMirror h1'), 'Dois');
  await pagina.click('#aviso-recarregar');
  await pagina.waitForSelector('.ProseMirror h1:has-text("Três")');
});

test('documento novo: salvar como, fechar com pergunta, busca e imagem colada', async () => {
  const { app, pagina, erros } = await lancar();
  await pagina.locator('.ProseMirror').click();
  await pagina.keyboard.type('# Meu texto');
  await pagina.keyboard.press('Enter');
  await pagina.keyboard.type('banana e **banana** e banana');
  const destino = path.join(pasta, 'novo.md');
  await app.evaluate(({ dialog }, d) => {
    dialog.showSaveDialog = async () => ({ canceled: false, filePath: d });
    global.perguntas = 0;
    dialog.showMessageBox = async () => (global.perguntas++, { response: 2 });
  }, destino);
  await pagina.waitForFunction(() => document.getElementById('estado').textContent === 'Não salvo');
  await salvar(app, pagina);
  assert.equal(fs.readFileSync(destino, 'utf8').trim(), '# Meu texto\n\nbanana e **banana** e banana');
  assert.equal(await pagina.textContent('#nome'), 'novo.md');

  await comando(app, 'localizar');
  await pagina.fill('#busca-texto', 'banana e banana');
  assert.equal(await pagina.textContent('#busca-total'), '1 de 1');
  await pagina.fill('#busca-texto', 'BANANA');
  assert.equal(await pagina.textContent('#busca-total'), '1 de 3');
  await pagina.keyboard.press('Enter');
  assert.equal(await pagina.textContent('#busca-total'), '2 de 3');
  await pagina.keyboard.press('Escape');

  await pagina.evaluate(async () => {
    const c = new OffscreenCanvas(8, 8);
    c.getContext('2d').fillRect(0, 0, 8, 8);
    const dt = new DataTransfer();
    dt.items.add(new File([await c.convertToBlob()], 'foto (1).png', { type: 'image/png' }));
    document.querySelector('.ProseMirror').dispatchEvent(new ClipboardEvent('paste', { clipboardData: dt, bubbles: true, cancelable: true }));
  });
  await pagina.waitForFunction(() => [...document.querySelectorAll('.ProseMirror img[src]')].some((i) => i.naturalWidth === 8));
  assert.ok(fs.existsSync(path.join(pasta, 'imagens', 'foto (1).png')));
  await pagina.waitForFunction(() => document.getElementById('estado').textContent === 'Não salvo');

  await app.evaluate(({ BrowserWindow }) => BrowserWindow.getAllWindows()[0].close());
  await pagina.waitForTimeout(500);
  assert.equal(await app.evaluate(() => global.perguntas), 1);
  assert.equal(await app.evaluate(({ BrowserWindow }) => BrowserWindow.getAllWindows().length), 1);
  await app.evaluate(({ dialog, BrowserWindow }) => {
    dialog.showMessageBox = async () => ({ response: 0 });
    BrowserWindow.getAllWindows()[0].close();
  });
  await new Promise((r) => setTimeout(r, 900));
  assert.match(fs.readFileSync(destino, 'utf8'), /!\[foto \(1\)\]\(/);
  assert.deepEqual(erros, []);
});

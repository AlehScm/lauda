const { contextBridge, ipcRenderer, webUtils } = require('electron');

const canais = ['carregar', 'comando', 'mudou-no-disco', 'salvo'];

contextBridge.exposeInMainWorld('lauda', {
  pronto: () => ipcRenderer.send('pronto'),
  menu: (x, y) => ipcRenderer.send('menu', x, y),
  sujo: (valor) => ipcRenderer.send('sujo', valor),
  salvar: (texto, como) => ipcRenderer.invoke('salvar', texto, como),
  recarregar: () => ipcRenderer.invoke('recarregar'),
  abrirCaminho: (arquivo) => ipcRenderer.send('abrir-caminho', webUtils.getPathForFile(arquivo)),
  abrirLink: (href) => ipcRenderer.send('abrir-link', href),
  escolherImagem: () => ipcRenderer.invoke('escolher-imagem'),
  guardarImagem: (nome, bytes) => ipcRenderer.invoke('guardar-imagem', nome, bytes),
  sumario: (aberto) => ipcRenderer.send('sumario', aberto),
  confirmarFechar: () => ipcRenderer.invoke('confirmar-fechar'),
  fechar: () => ipcRenderer.send('fechar'),
  ao: (canal, fn) => {
    if (canais.includes(canal) || canal === 'quer-fechar') ipcRenderer.on(canal, (_e, ...args) => fn(...args));
  },
});

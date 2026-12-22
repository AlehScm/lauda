import { CrepeBuilder } from '@milkdown/crepe/builder';
import { codeMirror } from '@milkdown/crepe/feature/code-mirror';
import { cursor } from '@milkdown/crepe/feature/cursor';
import { linkTooltip } from '@milkdown/crepe/feature/link-tooltip';
import { listItem } from '@milkdown/crepe/feature/list-item';
import { placeholder } from '@milkdown/crepe/feature/placeholder';
import { table } from '@milkdown/crepe/feature/table';
import { topBar } from '@milkdown/crepe/feature/top-bar';
import { editorViewCtx, remarkStringifyOptionsCtx } from '@milkdown/kit/core';
import { uploadConfig } from '@milkdown/kit/plugin/upload';
import { imageSchema } from '@milkdown/kit/preset/commonmark';
import { basicSetup } from 'codemirror';
import { markdown } from '@codemirror/lang-markdown';
import { HighlightStyle, syntaxHighlighting } from '@codemirror/language';
import { languages } from '@codemirror/language-data';
import { openSearchPanel } from '@codemirror/search';
import { EditorState } from '@codemirror/state';
import { EditorView } from '@codemirror/view';
import { tags } from '@lezer/highlight';
import { criarBusca } from './busca';
import { estiloDe, juntarPropriedades, manterObsidian, separarPropriedades } from './markdown';
import './editor.css';

const $ = (id) => document.getElementById(id);
const lauda = window.lauda;
const folha = $('folha');

const ICONE_IMAGEM =
  '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24"><path d="M19 5v14H5V5h14m0-2H5a2 2 0 0 0-2 2v14a2 2 0 0 0 2 2h14a2 2 0 0 0 2-2V5a2 2 0 0 0-2-2zm-4.9 8.9-3 3.9L9 13.1 6 17h12l-3.9-5.1z"/></svg>';

const TEXTOS = {
  'common.confirm': 'Confirmar',
  'placeholder.text': 'Escreva aqui ou abra um arquivo com Ctrl+O',
  'format.bold': 'Negrito (Ctrl+B)',
  'format.italic': 'Itálico (Ctrl+I)',
  'format.strikethrough': 'Riscado',
  'format.inlineCode': 'Código no texto (Ctrl+E)',
  'format.link': 'Link',
  'block.paragraph': 'Texto',
  'block.heading1': 'Título 1',
  'block.heading2': 'Título 2',
  'block.heading3': 'Título 3',
  'block.heading4': 'Título 4',
  'block.heading5': 'Título 5',
  'block.heading6': 'Título 6',
  'block.quote': 'Citação',
  'block.divider': 'Linha divisória',
  'block.bulletList': 'Lista',
  'block.orderedList': 'Lista numerada',
  'block.taskList': 'Lista de tarefas',
  'block.table': 'Tabela',
  'block.codeBlock': 'Bloco de código',
  'link.placeholder': 'Cole o endereço do link',
  'link.copy': 'Copiar link',
  'link.edit': 'Editar link',
  'link.remove': 'Remover link',
  'code.searchLanguage': 'Buscar linguagem',
  'code.noResult': 'Nenhuma linguagem encontrada',
  'code.noLanguage': 'Texto',
  'code.copy': 'Copiar',
  'code.edit': 'Editar',
  'code.hide': 'Ocultar',
  'code.preview': 'Prévia',
  'code.previewLoading': 'Carregando…',
  'table.addRow': 'Adicionar linha',
  'table.addColumn': 'Adicionar coluna',
  'table.deleteRow': 'Excluir linha',
  'table.deleteColumn': 'Excluir coluna',
  'table.alignLeft': 'Alinhar à esquerda',
  'table.alignCenter': 'Centralizar',
  'table.alignRight': 'Alinhar à direita',
};

const realce = syntaxHighlighting(
  HighlightStyle.define([
    { tag: [tags.keyword, tags.modifier, tags.operatorKeyword], color: 'var(--sx-palavra)' },
    { tag: [tags.string, tags.special(tags.string), tags.regexp], color: 'var(--sx-texto)' },
    { tag: [tags.number, tags.bool, tags.atom, tags.null], color: 'var(--sx-numero)' },
    { tag: [tags.comment, tags.meta], color: 'var(--tinta-fraca)', fontStyle: 'italic' },
    { tag: [tags.function(tags.variableName), tags.typeName, tags.className, tags.tagName], color: 'var(--sx-nome)' },
    { tag: tags.propertyName, color: 'var(--sx-nome)' },
    { tag: tags.heading, color: 'var(--lapis)', fontWeight: '700' },
    { tag: tags.strong, fontWeight: '700' },
    { tag: tags.emphasis, fontStyle: 'italic' },
    { tag: [tags.link, tags.url], color: 'var(--lapis)' },
    { tag: tags.monospace, color: 'var(--sx-texto)' },
    { tag: tags.processingInstruction, color: 'var(--tinta-fraca)' },
  ])
);

let crepe = null;
let fonte = null;
let original = { bruto: null, props: null, corpo: '' };
let campoProps = null;
let corpoInicial = '';
let salvoTexto = '';
let sujo = false;
let versao = 0;
let fila = Promise.resolve();

const busca = criarBusca(folha, () => crepe?.editor.action((ctx) => ctx.get(editorViewCtx).focus()));

function textoAtual() {
  if (fonte) return fonte.state.doc.toString();
  if (!crepe) return salvoTexto;
  const agora = crepe.getMarkdown();
  const corpo = agora === corpoInicial ? original.corpo : agora;
  return juntarPropriedades(original, campoProps ? campoProps.value : null, corpo);
}

function atualizarEstado() {
  const agora = textoAtual() !== salvoTexto;
  if (agora !== sujo) {
    sujo = agora;
    lauda.sujo(sujo);
  }
  $('estado').textContent = sujo ? 'Não salvo' : '';
}

let espera;
function mudou() {
  clearTimeout(espera);
  espera = setTimeout(() => {
    atualizarEstado();
    montarSumario();
    busca.atualizar();
  }, 120);
}

function definirBase(href) {
  document.querySelector('base')?.remove();
  if (!href) return;
  const base = document.createElement('base');
  base.href = href;
  document.head.append(base);
}

function identificar({ nome, caminho, base }) {
  $('nome').textContent = nome;
  $('nome').title = caminho || '';
  document.title = `${nome} - Lauda`;
  definirBase(base);
}

function inserirImagem(ctx, img) {
  if (!img) return;
  const view = ctx.get(editorViewCtx);
  view.dispatch(view.state.tr.replaceSelectionWith(imageSchema.type(ctx).create(img)).scrollIntoView());
  view.focus();
}

async function montarEditor(texto) {
  await crepe?.destroy();
  crepe = null;
  folha.replaceChildren();
  original = separarPropriedades(texto);

  const novo = new CrepeBuilder({ root: folha, defaultValue: original.corpo, preserveSource: true, ariaLabel: 'Documento', locale: TEXTOS });
  novo.editor.config((ctx) => {
    ctx.update(remarkStringifyOptionsCtx, (prev) => ({
      ...prev,
      ...estiloDe(original.corpo),
      handlers: { ...prev.handlers, text: (...args) => manterObsidian(prev.handlers.text(...args)) },
    }));
    ctx.update(uploadConfig.key, (prev) => ({
      ...prev,
      uploader: async (arquivos, schema) => {
        const nos = [];
        for (const f of arquivos) {
          if (!f.type.startsWith('image/')) continue;
          const img = await lauda.guardarImagem(f.name, new Uint8Array(await f.arrayBuffer()));
          if (!img) break;
          nos.push(schema.nodes.image.create(img));
        }
        return nos;
      },
    }));
  });
  novo
    .addFeature(cursor)
    .addFeature(listItem)
    .addFeature(linkTooltip)
    .addFeature(placeholder, { mode: 'doc' })
    .addFeature(table)
    .addFeature(codeMirror, { languages, extensions: [realce, EditorView.lineWrapping] })
    .addFeature(topBar, {
      buildTopBar: (b) => {
        b.getGroup('insert').addItem('image', {
          icon: ICONE_IMAGEM,
          label: 'Imagem',
          active: () => false,
          onRun: async (ctx) => inserirImagem(ctx, await lauda.escolherImagem()),
        });
      },
    });
  novo.on((l) => l.updated(mudou));
  await novo.create();
  crepe = novo;
  corpoInicial = novo.getMarkdown();

  campoProps = null;
  if (original.bruto !== null) {
    const bloco = document.createElement('details');
    bloco.id = 'propriedades';
    bloco.innerHTML = '<summary>Propriedades do arquivo</summary><textarea spellcheck="false" aria-label="Propriedades do arquivo"></textarea>';
    campoProps = bloco.querySelector('textarea');
    campoProps.value = original.props;
    campoProps.addEventListener('input', mudou);
    folha.querySelector('.ProseMirror').before(bloco);
  }
}

function montarFonte(texto) {
  fonte = new EditorView({
    parent: $('codigo'),
    state: EditorState.create({
      doc: texto,
      extensions: [
        basicSetup,
        markdown({ codeLanguages: languages }),
        realce,
        EditorView.lineWrapping,
        EditorView.contentAttributes.of({ 'aria-label': 'Código Markdown', spellcheck: 'false' }),
        EditorView.updateListener.of((u) => u.docChanged && mudou()),
        EditorState.phrases.of({ Find: 'Localizar', Replace: 'Substituir por', next: 'próximo', previous: 'anterior', all: 'todos', 'match case': 'maiúsculas', 'by word': 'palavra inteira', regexp: 'regex', replace: 'substituir', 'replace all': 'substituir todos', close: 'fechar' }),
      ],
    }),
  });
}

function mostrarModo(codigo) {
  document.body.classList.toggle('modo-codigo', codigo);
  $('codigo').hidden = !codigo;
  folha.hidden = codigo;
  $('btn-codigo').setAttribute('aria-pressed', codigo);
  $('btn-codigo').textContent = codigo ? 'Formatado' : 'Código';
}

async function alternarCodigo() {
  busca.fechar();
  const texto = textoAtual();
  if (fonte) {
    fonte.destroy();
    fonte = null;
    await montarEditor(texto);
    mostrarModo(false);
    crepe.editor.action((ctx) => ctx.get(editorViewCtx).focus());
  } else {
    montarFonte(texto);
    mostrarModo(true);
    fonte.focus();
  }
  atualizarEstado();
  montarSumario();
}

async function carregar(dados) {
  const minha = ++versao;
  const rolagem = folha.scrollTop;
  const mesmo = $('nome').title === (dados.caminho || '');
  busca.fechar();
  $('aviso').hidden = true;
  identificar(dados);
  if (fonte) {
    fonte.destroy();
    fonte = null;
    mostrarModo(false);
  }
  await montarEditor(dados.texto);
  if (minha !== versao) return;
  salvoTexto = dados.texto;
  mostrarSumario(dados.sumario);
  atualizarEstado();
  montarSumario();
  folha.scrollTop = mesmo ? rolagem : 0;
  if (!dados.texto) crepe.editor.action((ctx) => ctx.get(editorViewCtx).focus());
}

async function salvar(como) {
  const texto = textoAtual();
  const dados = await lauda.salvar(texto, como);
  if (!dados) return false;
  salvoTexto = texto;
  $('aviso').hidden = true;
  identificar(dados);
  atualizarEstado();
  if (!sujo) {
    $('estado').textContent = 'Salvo';
    setTimeout(() => !sujo && ($('estado').textContent = ''), 1800);
  }
  return true;
}

function titulos() {
  return fonte ? [] : [...folha.querySelectorAll('.ProseMirror :is(h1, h2, h3, h4, h5, h6)')].filter((h) => h.textContent.trim());
}

function montarSumario() {
  const lista = titulos();
  const menor = Math.min(...lista.map((h) => +h.tagName[1]));
  $('sumario').replaceChildren(
    ...lista.map((h, i) => {
      const b = document.createElement('button');
      b.textContent = h.textContent;
      b.title = h.textContent;
      b.style.setProperty('--nivel', h.tagName[1] - menor);
      b.addEventListener('click', () => {
        const alvo = titulos()[i];
        if (alvo) folha.scrollBy({ top: alvo.getBoundingClientRect().top - folha.getBoundingClientRect().top - 72 });
      });
      return b;
    })
  );
  if (!lista.length) {
    const p = document.createElement('p');
    p.textContent = 'Os títulos do documento aparecem aqui.';
    $('sumario').append(p);
  }
  marcarSumario();
}

function marcarSumario() {
  const topo = folha.getBoundingClientRect().top + 120;
  const lista = titulos();
  let atual = 0;
  lista.forEach((h, i) => {
    if (h.getBoundingClientRect().top <= topo) atual = i;
  });
  $('sumario').querySelectorAll('button').forEach((b, i) => (i === atual ? b.setAttribute('aria-current', 'location') : b.removeAttribute('aria-current')));
}

function mostrarSumario(aberto) {
  document.body.classList.toggle('sem-sumario', !aberto);
  $('btn-sumario').setAttribute('aria-pressed', aberto);
}

function alternarSumario() {
  const aberto = document.body.classList.contains('sem-sumario');
  mostrarSumario(aberto);
  lauda.sumario(aberto);
}

const enfileirar = (fn) => (fila = fila.then(fn).catch((e) => console.error(e)));

const comandos = {
  salvar: () => enfileirar(() => salvar(false)),
  'salvar-como': () => enfileirar(() => salvar(true)),
  localizar: () => (fonte ? openSearchPanel(fonte) : busca.abrir()),
  codigo: () => enfileirar(alternarCodigo),
  sumario: alternarSumario,
};

async function recarregar() {
  const dados = await lauda.recarregar();
  if (dados) await carregar(dados);
}

lauda.ao('carregar', (dados) => enfileirar(() => carregar(dados)));
lauda.ao('comando', (nome) => comandos[nome]?.());
lauda.ao('mudou-no-disco', () =>
  enfileirar(async () => {
    atualizarEstado();
    if (sujo) $('aviso').hidden = false;
    else await recarregar();
  })
);
lauda.ao('quer-fechar', () =>
  enfileirar(async () => {
    atualizarEstado();
    if (sujo) {
      const escolha = await lauda.confirmarFechar();
      if (escolha === 'cancelar') return;
      if (escolha === 'salvar' && !(await salvar(false))) return;
    }
    lauda.fechar();
  })
);

$('btn-menu').addEventListener('click', (e) => {
  const r = e.currentTarget.getBoundingClientRect();
  const zoom = window.outerWidth / window.innerWidth;
  lauda.menu(r.left * zoom, r.bottom * zoom);
});
$('btn-sumario').addEventListener('click', alternarSumario);
$('btn-codigo').addEventListener('click', comandos.codigo);
$('aviso-recarregar').addEventListener('click', () => enfileirar(recarregar));
$('aviso-manter').addEventListener('click', () => ($('aviso').hidden = true));

let quadro;
folha.addEventListener('scroll', () => {
  cancelAnimationFrame(quadro);
  quadro = requestAnimationFrame(marcarSumario);
});

folha.addEventListener(
  'click',
  (e) => {
    const a = e.target.closest?.('a[href]');
    if (!a) return;
    e.preventDefault();
    if (!e.ctrlKey) return;
    const href = a.getAttribute('href');
    if (href.startsWith('#')) {
      const limpar = (t) => t.toLowerCase().replace(/[^\p{L}\p{N}\s_-]/gu, '').trim().replace(/\s/g, '-');
      const alvo = titulos().find((h) => limpar(h.textContent) === decodeURIComponent(href.slice(1)).toLowerCase());
      if (alvo) folha.scrollBy({ top: alvo.getBoundingClientRect().top - folha.getBoundingClientRect().top - 72 });
    } else lauda.abrirLink(href);
  },
  true
);

const temMd = (dt) => [...(dt?.files || [])].filter((f) => /\.(md|markdown|mdown|mkd|txt)$/i.test(f.name));
window.addEventListener('dragover', (e) => e.dataTransfer?.types.includes('Files') && e.preventDefault());
window.addEventListener(
  'drop',
  (e) => {
    const arquivos = temMd(e.dataTransfer);
    if (arquivos.length) {
      e.preventDefault();
      e.stopPropagation();
      arquivos.forEach((f) => lauda.abrirCaminho(f));
    } else if (e.dataTransfer?.files.length) e.preventDefault();
  },
  true
);

lauda.pronto();

const $ = (id) => document.getElementById(id);

export function criarBusca(raiz, aoFechar) {
  const form = $('busca');
  const campo = $('busca-texto');
  let achados = [];
  let atual = -1;

  function limpar() {
    CSS.highlights.delete('achado');
    CSS.highlights.delete('achado-atual');
  }

  function procurar() {
    limpar();
    achados = [];
    const termo = campo.value.toLocaleLowerCase();
    const area = raiz.querySelector('.ProseMirror');
    if (!termo || !area) return;
    const blocos = new Map();
    const andar = document.createTreeWalker(area, NodeFilter.SHOW_TEXT);
    while (andar.nextNode()) {
      const no = andar.currentNode;
      if (no.parentElement.closest('button, .language-picker, .cm-gutters')) continue;
      const bloco = no.parentElement.closest('p, h1, h2, h3, h4, h5, h6, .cm-line, td, th') || no.parentElement;
      if (!blocos.has(bloco)) blocos.set(bloco, []);
      blocos.get(bloco).push(no);
    }
    for (const nos of blocos.values()) {
      const texto = nos.map((n) => n.data).join('').toLocaleLowerCase();
      const ponto = (pos, fim) => {
        for (const n of nos) {
          if (pos < n.length || (fim && pos === n.length)) return [n, pos];
          pos -= n.length;
        }
        return [nos.at(-1), nos.at(-1).length];
      };
      for (let i = texto.indexOf(termo); i !== -1; i = texto.indexOf(termo, i + termo.length)) {
        const faixa = new Range();
        faixa.setStart(...ponto(i, false));
        faixa.setEnd(...ponto(i + termo.length, true));
        achados.push(faixa);
      }
    }
    if (achados.length) CSS.highlights.set('achado', new Highlight(...achados));
  }

  function mostrar(rolar = true) {
    $('busca-total').textContent = !campo.value ? '' : achados.length ? `${atual + 1} de ${achados.length}` : 'Nada encontrado';
    const faixa = achados[atual];
    if (!faixa) return;
    const h = new Highlight(faixa);
    h.priority = 1;
    CSS.highlights.set('achado-atual', h);
    if (!rolar) return;
    const r = faixa.getBoundingClientRect();
    const area = raiz.getBoundingClientRect();
    if (r.top < area.top + 90 || r.bottom > area.bottom - 60) raiz.scrollBy({ top: r.top - area.top - area.height / 3 });
  }

  function ir(passo) {
    procurar();
    atual = achados.length ? (atual + passo + achados.length) % achados.length : -1;
    mostrar();
  }

  function fechar() {
    if (form.hidden) return;
    form.hidden = true;
    limpar();
    aoFechar();
  }

  campo.addEventListener('input', () => {
    procurar();
    atual = achados.length ? 0 : -1;
    mostrar();
  });
  form.addEventListener('submit', (e) => {
    e.preventDefault();
    ir(1);
  });
  form.addEventListener('keydown', (e) => {
    if (e.key === 'Escape') fechar();
    if (e.key === 'Enter' && e.shiftKey) {
      e.preventDefault();
      ir(-1);
    }
  });
  $('busca-anterior').addEventListener('click', () => ir(-1));
  $('busca-fechar').addEventListener('click', fechar);

  return {
    abrir() {
      const selecao = String(getSelection()).trim();
      form.hidden = false;
      if (selecao && !selecao.includes('\n')) campo.value = selecao;
      campo.focus();
      campo.select();
      procurar();
      atual = achados.length ? 0 : -1;
      mostrar();
    },
    atualizar() {
      if (form.hidden) return;
      procurar();
      atual = Math.min(Math.max(atual, 0), achados.length - 1);
      mostrar(false);
    },
    fechar,
  };
}

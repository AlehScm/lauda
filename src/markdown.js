const FRONTMATTER = /^---[ \t]*\n(?:([\s\S]*?)\n)?---[ \t]*(?:\n|$)/;

export function separarPropriedades(texto) {
  const m = texto.match(FRONTMATTER);
  if (!m || !/^[^\s#:][^:\n]*:/m.test(m[1] || '')) return { bruto: null, props: null, corpo: texto };
  return { bruto: m[0], props: m[1], corpo: texto.slice(m[0].length) };
}

export function juntarPropriedades(original, props, corpo) {
  if (original.bruto === null) return corpo;
  if (props === original.props) return original.bruto + corpo;
  if (!props.trim()) return corpo.replace(/^\n+/, '');
  return `---\n${props.replace(/\n+$/, '')}\n---\n${corpo}`;
}

// O serializador escapa colchetes; [[nota]] e [!aviso] são sintaxe do Obsidian e do GitHub.
export function manterObsidian(texto) {
  return texto
    .replace(/\\\[\\?\[((?:\\.|[^\]\n])+?)\\?\]\\?\]/g, (_m, dentro) => `[[${dentro.replace(/\\([^\w\s])/g, '$1')}]]`)
    .replace(/^\\\[!(\w+)\\?\]/, '[!$1]');
}

export function estiloDe(texto) {
  const conta = (re) => (texto.match(re) || []).length;
  const maior = (pares) => pares.reduce((a, b) => (b[1] > a[1] ? b : a))[0];
  return {
    bullet: maior([['-', conta(/^\s*- /gm)], ['*', conta(/^\s*\* /gm)], ['+', conta(/^\s*\+ /gm)]]),
    rule: maior([['-', conta(/^-{3,}\s*$/gm)], ['*', conta(/^\*{3,}\s*$/gm)], ['_', conta(/^_{3,}\s*$/gm)]]),
    listItemIndent: 'one',
  };
}

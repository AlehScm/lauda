const BOM = '\uFEFF';
const win1252 = new TextDecoder('windows-1252');
const paraByte = new Map(Array.from({ length: 256 }, (_, b) => [win1252.decode(Uint8Array.of(b)), b]));

function decodificar(buffer) {
  let bruto;
  let encoding = 'utf-8';
  if (buffer[0] === 0xff && buffer[1] === 0xfe) {
    encoding = 'utf-16le';
    bruto = new TextDecoder('utf-16le', { ignoreBOM: true }).decode(buffer);
  } else {
    try {
      bruto = new TextDecoder('utf-8', { fatal: true, ignoreBOM: true }).decode(buffer);
    } catch {
      encoding = 'windows-1252';
      bruto = win1252.decode(buffer);
    }
  }
  const bom = bruto.startsWith(BOM);
  if (bom) bruto = bruto.slice(1);
  const crlf = (bruto.match(/\r\n/g) || []).length;
  const lf = (bruto.match(/\n/g) || []).length - crlf;
  return { texto: bruto.replace(/\r\n?/g, '\n'), formato: { encoding, bom, eol: crlf > lf ? '\r\n' : '\n' } };
}

function codificar(texto, { encoding, bom, eol }) {
  const saida = (bom ? BOM : '') + texto.replace(/\n/g, eol);
  if (encoding === 'utf-16le') return Buffer.from(saida, 'utf16le');
  if (encoding === 'windows-1252') {
    const bytes = Array.from(saida, (c) => paraByte.get(c));
    if (bytes.every((b) => b !== undefined)) return Buffer.from(bytes);
  }
  return Buffer.from(saida, 'utf-8');
}

const FORMATO_NOVO = { encoding: 'utf-8', bom: false, eol: '\n' };

module.exports = { decodificar, codificar, FORMATO_NOVO };

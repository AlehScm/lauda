<p align="center"><img src="build/icone.svg" width="112" alt=""></p>

# Lauda

Editor de Markdown para Windows que abre o `.md` já formatado. Você edita direto no texto e salva no mesmo arquivo.

![Lauda no tema claro](docs/claro.png)

## Instalar

Baixe o `Lauda-Instalador` na página de [versões](https://github.com/AlehScm/lauda/releases/latest) e abra. O programa não tem assinatura digital, então o Windows pode mostrar um aviso: clique em **Mais informações** e em **Executar assim mesmo**.

Para abrir `.md` com dois cliques, clique com o botão direito em um arquivo, escolha **Abrir com**, **Escolher outro aplicativo**, **Lauda** e **Sempre**.

## O que faz

- Edita títulos, listas, tarefas, tabelas, links, imagens e blocos de código sem mostrar os símbolos do Markdown.
- Regrava só os blocos que você mudou. Abrir e salvar sem editar não altera o arquivo.
- Mantém `[[links]]`, avisos `> [!note]` e propriedades do Obsidian.
- Mostra o código Markdown quando você quiser (Ctrl+/).
- Avisa quando outro programa altera o arquivo aberto.
- Guarda imagens coladas na pasta `imagens`, ao lado do documento.
- Acompanha o tema claro ou escuro do Windows.

Fórmulas matemáticas não são interpretadas, para que "R$ 10 e R$ 20" continue sendo texto. HTML dentro do documento aparece como código.

## Desenvolver

Precisa do Node.js 22 ou mais novo.

```
npm install
npm start
npm test
npm run dist
```

`npm run dist` gera o instalador em `instalador/`. Se o Electron não for baixado na instalação, rode `node node_modules/electron/install.js`.

Feito com [Electron](https://www.electronjs.org/) e [Milkdown](https://milkdown.dev/).

## Licença

[MIT](LICENSE)

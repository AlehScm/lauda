<p align="center"><img src="nativo/icone.svg" width="112" alt=""></p>

# Lauda

Editor de Markdown para Windows, nativo e leve. Abre o `.md` já formatado, você edita direto no texto e salva no mesmo arquivo.

![Lauda no tema claro](docs/claro.png)

O programa inteiro é um executável de menos de 500 KB, escrito em C++ sobre o que já vem no Windows. Não leva navegador junto.

## Instalar

Baixe o `Lauda-Instalador` na página de [versões](https://github.com/AlehScm/lauda/releases/latest) e abra. O programa não tem assinatura digital, então o Windows pode mostrar um aviso: clique em **Mais informações** e em **Executar assim mesmo**. Funciona no Windows 10 e no 11, de 64 bits.

Para abrir `.md` com dois cliques, clique com o botão direito em um arquivo, escolha **Abrir com**, **Escolher outro aplicativo**, **Lauda** e **Sempre**.

## O que faz

- Mostra títulos, listas, tarefas, tabelas, citações, links, imagens e código já formatados. Os símbolos do Markdown só aparecem no trecho onde está o cursor.
- Trabalha direto no texto do arquivo: o que você não toca não muda, nem codificação, nem quebras de linha.
- Entende `[[links]]` e propriedades do Obsidian.
- Edita tabelas célula por célula. Tab passa para a próxima, e o botão direito insere, exclui e alinha.
- Localiza e substitui (Ctrl+F e Ctrl+H).
- Exporta para PDF (Ctrl+P).
- Recupera o texto não salvo se o computador desligar.
- Avisa quando outro programa altera o arquivo aberto.
- Corrige a ortografia com o corretor do Windows, nos idiomas instalados.
- Procura versões novas no GitHub uma vez por dia e pergunta antes de instalar.

## Limites

- Fórmulas matemáticas não são interpretadas, para que "R$ 10 e R$ 20" continue sendo texto.
- HTML aparece como código.
- Imagens da internet aparecem só com o texto alternativo; as do computador aparecem inteiras. SVG não é desenhado.
- Leitores de tela ainda não leem o documento.

## Compilar

Precisa do Python 3. Na primeira vez, o script baixa o compilador [Zig](https://ziglang.org/) para a pasta `ferramentas`.

```
python compilar.py              # saida/Lauda.exe
python compilar.py testes       # interpretador e arquivos
python nativo/testes/app.py     # abre o app e testa de verdade
python nativo/testes/caos.py 1  # ações ao acaso
python compilar.py instalador   # precisa do NSIS (makensis)
```

## Licença

[MIT](LICENSE)

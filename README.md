![Notepad Images para Windhawk no Windows 11. O atalho Ctrl+V cola uma imagem de uma onda no Bloco de Notas. O texto contorna a imagem e o cursor aponta para a alça de redimensionamento.](assets/notepad-images-wave.png)

**Português** · [English](README.en.md) · [Código do mod](notepad-paste-images.wh.cpp)

Cole uma captura de tela com **Ctrl+V** no Bloco de Notas do Windows 11. Arraste a imagem para o meio de um parágrafo e o texto passa pelos dois lados enquanto você move o mouse.

**Versão 1.4.0** · Windows 11 x64 · [Windhawk](https://windhawk.net/) · Texto simples

## Instalação

1. Instale o [Windhawk](https://windhawk.net/) e abra o aplicativo.
2. Abra [`notepad-paste-images.wh.cpp`](notepad-paste-images.wh.cpp) e copie o arquivo inteiro pelo botão **Copy raw file**.
3. Na tela inicial do Windhawk, clique em **Create a new mod** e substitua o exemplo pelo código copiado.
4. Clique em **Compile Mod** e depois em **Exit Editing Mode**. Confira se **Imagens no Bloco de Notas** está ativado.

Se já tiver uma versão local, edite o mod existente e compile novamente. Se uma aba aberta não mostrar a imagem, salve o trabalho e reabra o Bloco de Notas com o Windhawk em execução.

## Experimente o contorno

1. Coloque o cursor no começo de um parágrafo em uma nota de texto simples.
2. Faça um recorte com **Win+Shift+S** e cole com **Ctrl+V**.
3. Clique com o botão direito na imagem e escolha **Quadrado · posição livre, texto dos dois lados**.
4. Arraste a imagem pelo centro. Use o quadradinho azul no canto inferior direito para redimensionar sem distorcer. Salve com **Ctrl+S**.

O menu também abre pelo ícone no canto superior direito da imagem ou com **Shift+F10** quando ela está selecionada.

| Layout | Como o texto se comporta |
| --- | --- |
| **Acima e abaixo** | Deixa uma faixa para a imagem, alinhada à esquerda, ao centro ou à direita. É o padrão ao colar. |
| **Quadrado** | Ajusta o texto à esquerda e à direita da imagem durante o arraste. Perto da margem, usa o lado que tiver espaço. |
| **Imagem à esquerda ou à direita** | Fixa a imagem em uma lateral. O texto seguinte ocupa a outra e continua abaixo. |
| **Em frente ao texto** | Permite sobrepor a imagem ao texto e posicioná-la livremente. |

| Ação | Comando |
| --- | --- |
| Abrir o PNG original | Clique duas vezes na imagem |
| Cancelar um movimento ou ajuste de tamanho | **Esc** |
| Retirar uma imagem da nota | Selecione a imagem e pressione **Delete** |
| Desfazer | **Ctrl+Z** |
| Colar só o texto da área de transferência | **Ctrl+Shift+V** |

## Onde ficam as imagens?

**Guarde a nota e os PNGs juntos no backup.** O arquivo `.txt` contém uma referência, o tamanho e o layout. Os pixels ficam em arquivos PNG na pasta **Imagens → Notepad Images** do Windows. Se a pasta Imagens estiver sincronizada com o OneDrive, as capturas também poderão ser sincronizadas.

Para abrir a nota em outro PC, copie os PNGs para a pasta correspondente e ative o mod no outro computador. Apagar a referência da nota ou desativar o mod mantém o PNG no disco.

## Limites da prévia

Este é um mod independente para o editor de texto simples. O contorno é desenhado pelo mod entre os blocos de imagem. Em janelas estreitas, reduza a imagem para caber texto dos dois lados. Na impressão, em Markdown, em outros editores ou com o Windhawk desligado, podem aparecer apenas as referências. Preserve os nomes e as linhas reservadas para que a prévia volte a funcionar.

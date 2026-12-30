# Imagens e GIFs no Bloco de Notas do Windows 11

![Notepad Images para Windhawk no Windows 11. O atalho Ctrl+V cola uma imagem de uma onda no Bloco de Notas. O texto contorna a imagem e o cursor aponta para a alça de redimensionamento.](assets/notepad-images-wave.png)

**Português** · [English](README.en.md) · [Código do mod](notepad-paste-images.wh.cpp)

Fez uma captura de tela para explicar um erro? Com este mod para Windhawk, você pode colar o recorte com **Ctrl+V** na própria anotação. Arraste a imagem para o meio do parágrafo, ajuste o tamanho e escolha por onde o texto deve passar. O mesmo vale para **GIFs animados**.

**Versão 1.5.1** · Windows 11 x64 · [Windhawk](https://windhawk.net/) · Texto simples

[Instalar](#instalação) · [Testar um GIF](#gifs-animados) · [Ajustar o texto](#experimente-o-contorno) · [Fazer backup](#onde-ficam-as-imagens)

> **Para levar a nota a outro PC, copie também as imagens.** O `.txt` guarda referências. Os arquivos ficam em **Imagens → Notepad Images**. O outro computador precisa do mod para exibir a prévia.

## Instalação

1. Instale o [Windhawk](https://windhawk.net/) e abra o aplicativo.
2. Abra [`notepad-paste-images.wh.cpp`](notepad-paste-images.wh.cpp) e copie o arquivo inteiro pelo botão **Copy raw file**.
3. Na tela inicial do Windhawk, clique em **Create a new mod** e substitua o exemplo pelo código copiado.
4. Clique em **Compile Mod** e depois em **Exit Editing Mode**. Confira se **Imagens no Bloco de Notas** está ativado.

Se já tiver uma versão local, edite o mod existente e compile novamente. Se uma aba aberta não mostrar a imagem, salve o trabalho e reabra o Bloco de Notas com o Windhawk em execução.

**Primeiro teste.** Abra uma nota de texto simples, faça um recorte com **Win+Shift+S** e cole com **Ctrl+V**. Por padrão, a imagem ocupa uma faixa entre dois blocos de texto.

## GIFs animados

![Um veleiro ao entardecer com ondas e pássaros em movimento.](assets/sunset.gif)

**[Abra o GIF de exemplo](https://raw.githubusercontent.com/victormrreis/notepad-images/main/assets/sunset.gif)**, clique com o botão direito no veleiro e escolha **Copiar imagem**. No Bloco de Notas, pressione **Ctrl+V**. Se aparecer uma pergunta sobre recuperar a animação, escolha **Sim**.

| De onde vem o GIF | Como inserir |
| --- | --- |
| Explorador de Arquivos | Selecione um arquivo `.gif`, pressione **Ctrl+C** e depois **Ctrl+V** na nota. |
| Arquivo salvo no PC | Pressione **Ctrl+Alt+G** no editor e escolha o arquivo. |
| Navegador | Escolha **Copiar imagem** no próprio GIF e cole com **Ctrl+V**. |
| Link direto | Cole o endereço HTTPS do arquivo `.gif` com **Ctrl+V** e confirme o download. |

O menu do botão direito permite **pausar**, **continuar** ou **reproduzir novamente** uma animação que chegou ao fim. A pausa é temporária. A imagem mantém os mesmos controles de tamanho e layout das capturas.

Se o navegador copiar o GIF completo, a animação funciona sem download. Quando ele envia uma imagem estática junto com a origem do GIF, o mod mostra o domínio e pede confirmação. **Sim** baixa a animação, **Não** cola a imagem estática e **Cancelar** deixa a nota como está. Ao reabrir a nota, o mod usa a cópia local.

O mod reconhece endereços HTTPS terminados em `.gif`, inclusive com parâmetros depois da extensão. Ao copiar uma imagem, também reconhece origens com `format=gif` ou `fm=gif`. Links de páginas continuam como texto. Se o navegador enviar só um quadro sem a origem ou o site exigir login ou redirecionar o download, salve o GIF e use **Ctrl+Alt+G**.

Cada GIF pode ter até 32 MiB, 4.096 quadros e 10 milhões de pixels por quadro.

## Experimente o contorno

1. Coloque o cursor no começo de um parágrafo em uma nota de texto simples.
2. Faça um recorte com **Win+Shift+S** e cole com **Ctrl+V**.
3. Clique com o botão direito na imagem e escolha **Quadrado · posição livre, texto dos dois lados**.
4. Arraste a imagem pelo centro. Use a alça azul no canto inferior direito para redimensionar sem distorcer. Salve com **Ctrl+S**.

O menu também abre pelo ícone no canto superior direito da imagem ou com **Shift+F10** quando ela está selecionada.

| Layout | Como o texto se comporta |
| --- | --- |
| **Acima e abaixo** | Deixa uma faixa para a imagem, alinhada à esquerda, ao centro ou à direita. É o padrão ao colar. |
| **Quadrado** | Ajusta o texto à esquerda e à direita da imagem durante o arraste. Perto da margem, usa o lado que tiver espaço. |
| **Imagem à esquerda ou à direita** | Fixa a imagem em uma lateral. O texto seguinte ocupa a outra e continua abaixo. |
| **Em frente ao texto** | Permite sobrepor a imagem ao texto e posicioná-la livremente. |

| Ação | Comando |
| --- | --- |
| Abrir o PNG ou GIF salvo | Clique duas vezes na imagem |
| Cancelar um movimento ou ajuste de tamanho | **Esc** |
| Retirar uma imagem da nota | Selecione a imagem e pressione **Delete** |
| Desfazer | **Ctrl+Z** |
| Colar só o texto da área de transferência | **Ctrl+Shift+V** |

## Onde ficam as imagens?

O mod salva cada PNG ou GIF em **Imagens → Notepad Images**. A nota registra o nome do arquivo, o tamanho e o layout. Se o OneDrive sincroniza a pasta Imagens, ele também pode sincronizar esses arquivos.

Para abrir a nota em outro PC, copie os PNGs e GIFs para a pasta correspondente e ative o mod no outro computador. Apagar a referência da nota ou desativar o mod mantém os arquivos no disco.

## Limites da prévia

Este é um mod independente para o editor de texto simples. O contorno é desenhado pelo mod entre os blocos de imagem. Em janelas estreitas, reduza a imagem para caber texto dos dois lados. Na impressão, em Markdown, em outros editores ou com o Windhawk desligado, podem aparecer apenas as referências. Preserve os nomes e as linhas reservadas para que a prévia volte a funcionar.

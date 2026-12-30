# Images and animated GIFs in Windows 11 Notepad

![Notepad Images for Windhawk on Windows 11. Ctrl+V pastes a wave illustration into Notepad. Text wraps around the picture and the pointer rests on its resize handle.](assets/notepad-images-wave.png)

[Português](README.md) · **English** · [Mod source](notepad-paste-images.wh.cpp)

Writing down the steps to reproduce a bug? Paste a screenshot right next to the step it illustrates. This Windhawk mod lets you move and resize the image, wrap text around it and paste **animated GIFs** with **Ctrl+V**.

**Version 1.5.1** · Windows 11 x64 · [Windhawk](https://windhawk.net/) · Plain text

[Install](#install) · [Try a GIF](#animated-gifs) · [Wrap text](#try-text-wrapping) · [Back up a note](#storage-and-limitations)

> **Taking a note to another PC?** Copy the images from **Pictures → Notepad Images** along with the `.txt` file. The text file stores references. The other PC needs the mod to display the images.

## Install

1. Install and open [Windhawk](https://windhawk.net/).
2. Open [`notepad-paste-images.wh.cpp`](notepad-paste-images.wh.cpp) and click **Copy raw file**.
3. In Windhawk, click **Create a new mod** and replace the entire sample with the copied source.
4. Click **Compile Mod**, then **Exit Editing Mode**. Make sure **Imagens no Bloco de Notas** is enabled.

To update a local copy, edit the existing mod and compile it again. If an open tab does not show the preview, save your work and reopen Notepad while Windhawk is running.

**First test.** Open a plain text note, capture part of the screen with **Win+Shift+S** and paste with **Ctrl+V**. The image initially sits between two blocks of text.

## Animated GIFs

![A sailboat at sunset with rippling water and birds in flight.](assets/sunset.gif)

**[Open the sample GIF](https://raw.githubusercontent.com/victormrreis/notepad-images/main/assets/sunset.gif)**, right-click the sailboat and choose **Copy image**. Press **Ctrl+V** in Notepad. If prompted to retrieve the animation, choose **Yes**.

| Source | How to insert a GIF |
| --- | --- |
| File Explorer | Select one `.gif` file, press **Ctrl+C**, then press **Ctrl+V** in Notepad. |
| Local file | Press **Ctrl+Alt+G** in the editor and choose a file. |
| Browser | Right-click the GIF, choose **Copy image** and paste with **Ctrl+V**. |
| Direct link | Paste the HTTPS URL of a `.gif` file with **Ctrl+V** and confirm the download. |

Right-click the GIF to pause (**Pausar GIF**), resume (**Continuar GIF**) or replay a finished animation (**Reproduzir GIF novamente**). Pausing is temporary. The usual layout and resize controls work on GIFs too.

If the browser copies the complete GIF, the animation works offline. If it copies a still frame with the GIF source, the mod shows the domain and asks for confirmation. **Yes** downloads the animation, **No** pastes the still image and **Cancel** leaves the note unchanged. Reopening a note uses the saved local copy.

The mod recognizes HTTPS paths ending in `.gif`, including URLs with query parameters. When you copy a picture, it also recognizes sources with `format=gif` or `fm=gif`. Page links remain text. If the browser supplies just a frame without the source, or the site redirects or requires login, save the GIF and use **Ctrl+Alt+G**.

Each GIF is limited to 32 MiB, 4,096 frames and 10 million pixels per frame.

## Try text wrapping

Place the caret at the start of a paragraph in a plain text note. Capture an area with **Win+Shift+S** and paste with **Ctrl+V**. Right-click the image and choose **Quadrado**. Drag it to the middle of the paragraph. Resize it with the blue handle in the bottom-right corner and save with **Ctrl+S**.

The mod's menus are in Portuguese. Click the layout icon in the top-right corner or select the picture and press **Shift+F10** to change its layout.

| Menu item | Layout |
| --- | --- |
| **Acima e abaixo** | Keep text above and below. Align left, center or right. This is the default. |
| **Quadrado** | Drag freely with text on both sides. Near a margin, text uses the wider side. |
| **Imagem à esquerda** / **Imagem à direita** | Align the picture to one edge. Text fills the opposite side, then continues below. |
| **Em frente ao texto** | Place the picture in front of the text. |

Double-click a picture to open the saved PNG or GIF. Press **Esc** to cancel a drag or resize, **Delete** to remove a selected picture, or **Ctrl+Z** to undo. **Ctrl+Shift+V** pastes plain text.

## Storage and limitations

**Back up the note and its images together.** The `.txt` file stores references and layout information. The PNG and GIF files live in **Pictures → Notepad Images**. If OneDrive syncs your Pictures folder, it may sync these images too. To move a note to another PC, copy the images into the corresponding folder and enable the mod there.

Removing a reference or disabling the mod leaves the image on disk. Keep the reference and its reserved lines intact. This independent mod draws a preview between image blocks in plain text mode. Narrow windows may leave space on only one side. Printing, Markdown view, other editors and Notepad without the mod may show just the references.

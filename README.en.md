![Notepad Images for Windhawk on Windows 11. Ctrl+V pastes a wave illustration into Notepad. Text wraps around the picture and the pointer rests on its resize handle.](assets/notepad-images-wave.png)

[Português](README.md) · **English** · [Mod source](notepad-paste-images.wh.cpp)

Paste a screenshot into Windows 11 Notepad with **Ctrl+V**. Drag the picture across a paragraph and watch the text wrap around it on both sides.

**Version 1.4.0** · Windows 11 x64 · [Windhawk](https://windhawk.net/) · Plain text

## Install

1. Install and open [Windhawk](https://windhawk.net/).
2. Open [`notepad-paste-images.wh.cpp`](notepad-paste-images.wh.cpp) and click **Copy raw file**.
3. In Windhawk, click **Create a new mod** and replace the entire sample with the copied source.
4. Click **Compile Mod**, then **Exit Editing Mode**. Make sure **Imagens no Bloco de Notas** is enabled.

To update a local copy, edit the existing mod and compile it again. If an open tab does not show the preview, save your work and reopen Notepad while Windhawk is running.

## Try it

Place the caret at the start of a paragraph in a plain text note. Capture an area with **Win+Shift+S** and paste with **Ctrl+V**. Right-click the image and choose **Quadrado**. Drag it to the middle of the paragraph. Resize it with the blue handle in the bottom-right corner and save with **Ctrl+S**.

The mod's menus are in Portuguese. Click the layout icon in the top-right corner or select the picture and press **Shift+F10** to change its layout.

| Menu item | Layout |
| --- | --- |
| **Acima e abaixo** | Keep text above and below. Align left, center or right. This is the default. |
| **Quadrado** | Drag freely with text on both sides. Near a margin, text uses the wider side. |
| **Imagem à esquerda** / **Imagem à direita** | Align the picture to one edge. Text fills the opposite side, then continues below. |
| **Em frente ao texto** | Place the picture in front of the text. |

Double-click a picture to open the original PNG. Press **Esc** to cancel a drag or resize, **Delete** to remove a selected picture, or **Ctrl+Z** to undo. **Ctrl+Shift+V** pastes plain text.

## Storage and limitations

**Back up both the note and the PNGs.** The `.txt` file stores references and layout information. The actual PNGs live in **Pictures → Notepad Images**. If OneDrive syncs your Pictures folder, it may sync these images too. To move a note to another PC, copy the PNGs into the corresponding folder and enable the mod there.

Removing a reference or disabling the mod leaves the PNG on disk. Keep the reference and its reserved lines intact. This independent mod draws a preview between image blocks in plain text mode. Narrow windows may leave space on only one side. Printing, Markdown view, other editors and Notepad without the mod may show just the references.

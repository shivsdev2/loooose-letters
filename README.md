# Loose Letters

A small text editor where the words can fall off the screen.

You type in it like a normal editor. Turn physics on and every word becomes a
physics body, so pressing space drops the last word and it falls down and
bounces around at the bottom of the window. Turn physics off and the text goes
back to normal.

It is written in C++ with [raylib](https://www.raylib.com/) for the window and
drawing, and [Box2D](https://box2d.org/) for the physics. I built and tested it
on Linux.

## Features

- Text editing with line numbers, mouse and keyboard selection, cut / copy /
  paste, and undo / redo.
- Physics mode. Words fall when you type a space. You can pause the physics,
  reset it, turn it off, and change gravity with the arrow keys.
- Open and save files from a file picker, with a folder browser and a recent
  files list. Ctrl+S saves, Ctrl+Shift+S saves to a new path.
- The title shows the open file and a `*` if there are unsaved changes. The app
  asks before closing or opening another file with unsaved changes.
- Syntax highlighting for common code files like `.c`, `.cpp`, `.h`, `.py`,
  `.js`, `.ts`, `.json` and `.sh`. Other files are drawn as plain text.
- Autocomplete list with words from the current file. Tab or Enter takes the
  selected word and Up / Down moves through the list.
- Auto-closing brackets and quotes. Tab indents the selected lines (or adds 4
  spaces), Enter keeps the indent of the current line and adds 4 more spaces
  after `{`.
- Search with Ctrl+F.
- A font menu, font size keys, and a small terminal panel at the bottom (Linux
  only, F4).
- Unit tests for the editor, physics, file io, utils and the terminal panel.

## Build

You need CMake 3.16 or newer, a C++17 compiler, and the dev packages raylib
needs on Linux (X11, OpenGL and so on). The first configure downloads raylib
5.5 and Box2D v3.2.0, so you need internet that one time.

```sh
cmake -S . -B build
cmake --build build
```

Run it:

```sh
./build/LooseLetters
```

You can also give it a file to open:

```sh
./build/LooseLetters notes.txt
```

If the file does not exist yet, the app creates an empty one. The build copies
the fonts next to the binary.

## Controls

| Key | What it does |
| --- | --- |
| Ctrl+S | Save |
| Ctrl+Shift+S | Save as |
| Ctrl+O | Open file |
| Ctrl+F | Search (Enter goes to the next match, Esc closes it) |
| Ctrl+P | Physics on / off |
| Ctrl+Space | Pause / resume physics |
| Ctrl+Alt+arrow keys | Change gravity |
| Ctrl+Alt+Backspace | Reset gravity to normal |
| Space | Drop the last word (when physics is on) |
| Tab | Take the completion, or indent |
| Enter | Take the completion, or start a new line |
| Up / Down | Choose a completion |
| Ctrl+Z | Undo |
| Ctrl+Y or Ctrl+Shift+Z | Redo |
| Ctrl+A / C / X / V | Select all / copy / cut / paste |
| Ctrl+Left / Right | Move by word |
| Shift+arrows, Home, End | Select and move the cursor |
| F2 / F3 | Smaller / bigger text |
| Ctrl+0 | Default text size |
| F4 | Terminal panel (Linux only) |
| Esc | Close a popup, or close the app (asks if unsaved) |

The three dots button in the top right also has a menu for open, physics,
search, font, pause / resume and reset physics.

## Tests

```sh
ctest --test-dir build --output-on-failure
```

The tests are plain C++ with a small test header, no external test library.

## Layout

- `src/` - the app. `main.cpp` runs the window and menus, `editor.cpp` handles
  typing and selections, `rendering.cpp` draws the text and highlighting,
  `physics.cpp` runs the falling words, `file_io.cpp` reads and writes files,
  `shell_terminal.cpp` is the terminal panel, `font_manager.cpp` handles fonts.
- `tests/` - unit tests.
- `fonts/` - the fonts used by the app.

## Credits

- [raylib](https://www.raylib.com/) for the window, input and drawing.
- [Box2D](https://box2d.org/) for the physics.
- Roboto and Liberation Mono for the fonts.

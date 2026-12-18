# utf8img

A lightweight C11 CLI that renders images in the terminal using UTF-8 characters and 24-bit TrueColor (with an ASCII fallback).

[Version française](README.fr.md)

## Preview

| 24-bit TrueColor (`-w 80`) | ASCII mode (`--no-color`) |
| :---: | :---: |
| ![24-bit terminal rendering](docs/screenshot-color.png) | ![ASCII terminal rendering](docs/screenshot-ascii.png) |

## Description

`utf8img` converts and displays images directly inside UTF-8 / TrueColor terminals, with width control (`-w` / `--width`), monochrome ASCII rendering (`--no-color`), and bundled `stb_image.h` decoding.

```bash
./utf8img photo.jpg
./utf8img image.png -w 100
./utf8img drawing.webp --no-color
```

```text
Usage : utf8img IMAGE [options]

Options :
  -w, --width N   maximum width in columns
      --no-color  render as ASCII characters (no colors)
  -h, --help      show this help
```

## Build

```bash
make            # builds ./utf8img
make install    # copies to ~/.local/bin/utf8img
```

Dependencies: a C11 compiler and the math library. `stb_image.h` is included in the repository.

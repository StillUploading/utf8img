# utf8img

Affiche une image dans le terminal avec des caractères UTF-8 et des couleurs 24 bits.

[English version](README.md)

## Aperçu

| Couleurs 24 bits (`-w 80`) | Mode ASCII (`--no-color`) |
| :---: | :---: |
| ![Rendu couleurs 24 bits](docs/screenshot-color.png) | ![Rendu ASCII](docs/screenshot-ascii.png) |

## Description

`utf8img` est un utilitaire en ligne de commande écrit en C11 qui convertit et affiche des images directement dans un terminal compatible UTF-8 / TrueColor, avec contrôle de la largeur (`-w` / `--width`), repli ASCII sans couleur (`--no-color`) et décodage via `stb_image.h`.

```bash
./utf8img photo.jpg
./utf8img image.png -w 100
./utf8img dessin.webp --no-color
```

```text
Usage : utf8img IMAGE [options]

Options :
  -w, --width N   largeur maximale en colonnes
      --no-color  rendu en caractères ASCII (sans couleurs)
  -h, --help      affiche cette aide
```

## Compilation

```bash
make            # produit ./utf8img
make install    # copie dans ~/.local/bin/utf8img
```

Dépendances : un compilateur C et la bibliothèque mathématique. `stb_image.h` est fourni dans le dossier.

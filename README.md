# utf8img

Affiche une image dans le terminal avec des caractères UTF-8 et des couleurs
24 bits.

```bash
./utf8img photo.jpg
./utf8img image.png -w 100
./utf8img dessin.webp --no-color
```

```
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

Dépendances : un compilateur C et la bibliothèque mathématique. `stb_image.h`
est fourni dans le dossier, rien d'autre à installer.

## Formats

- **Natif (stb_image)** : PNG, JPG/JPEG, GIF (première image), BMP, TGA, PSD,
  HDR, PNM/PGM/PPM.
- **WebP** : décodé par `libwebp` si elle est présente sur le système
  (`dlopen`, aucun en-tête requis), sinon par `dwebp`, ImageMagick, `ffmpeg`
  ou Pillow (`python3`). Si aucun n'est disponible, le programme le dit
  clairement au lieu d'afficher n'importe quoi.

Le format est détecté sur le contenu du fichier, pas sur l'extension.

## Fonctionnement

Chaque cellule du terminal affiche deux pixels empilés grâce au bloc
demi-hauteur `▀` :

- pixel du haut → couleur de premier plan (`ESC[38;2;R;G;Bm`) ;
- pixel du bas → couleur de fond (`ESC[48;2;R;G;Bm`).

La résolution verticale est donc doublée et, comme une cellule de terminal fait
environ deux fois plus haute que large, l'image garde ses proportions.

Autres détails :

- taille déduite du terminal (`ioctl TIOCGWINSZ`, repli sur `$COLUMNS` /
  `$LINES`, puis 80×24) ; une ligne est laissée libre pour l'invite ;
- réduction par moyenne de surface calculée en espace linéaire (pas de
  grisaillage des zones sombres), agrandissement en bilinéaire ;
- transparence composée sur du noir ;
- sortie construite en mémoire puis écrite en une fois (pas de scintillement,
  et ça reste rapide sur une grosse photo) ;
- les séquences de couleur ne sont émises que lorsqu'elles changent.

## Exemples

```bash
# 80 colonnes max, hauteur adaptée à l'image
./utf8img ~/Images/photo.jpg

# forcer la largeur
./utf8img logo.png -w 40

# rendu monochrome, utile en SSH ou pour un terminal sans truecolor
./utf8img carte.png --no-color
```

Pour l'appeler depuis n'importe où :

```bash
make install
utf8img photo.jpg
```

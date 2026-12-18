/* header */

#define _POSIX_C_SOURCE 200809L

#include <dlfcn.h>
#include <errno.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_FAILURE_USERMSG
#include "stb_image.h"

#define BLOCK "\xe2\x96\x80" /* block */

typedef struct {
    unsigned char *rgb;
    int w;
    int h;
} Image;

/* utilities */

static void die(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    fputs("utf8img: ", stderr);
    vfprintf(stderr, fmt, ap);
    fputc('\n', stderr);
    va_end(ap);
}

static void usage(FILE *out) {
    fprintf(out,
            "Usage : utf8img IMAGE [options]\n"
            "\n"
            "Affiche IMAGE (jpg, jpeg, png, webp, gif, bmp...) dans le terminal.\n"
            "\n"
            "Options :\n"
            "  -w, --width N   largeur maximale en colonnes\n"
            "      --no-color  rendu en caractères ASCII (sans couleurs)\n"
            "      --braille   rendu N&B haute lisibilité en Braille (2x4, Floyd-Steinberg)\n"
            "      --invert    inverse la polarité du rendu Braille\n"
            "  -h, --help      affiche cette aide\n"
            "\n"
            "Exemple : utf8img photo.jpg -w 120\n");
}

static void terminal_size(int *cols, int *rows) {
    struct winsize ws;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0 && ws.ws_row > 0) {
        *cols = ws.ws_col;
        *rows = ws.ws_row;
        return;
    }
    const char *c = getenv("COLUMNS");
    const char *r = getenv("LINES");
    *cols = (c && atoi(c) > 0) ? atoi(c) : 80;
    *rows = (r && atoi(r) > 0) ? atoi(r) : 24;
}

/* buffer */
typedef struct {
    char *data;
    size_t len;
    size_t cap;
} Buf;

static void buf_reserve(Buf *b, size_t extra) {
    if (b->len + extra <= b->cap) return;
    size_t cap = b->cap ? b->cap : 8192;
    while (cap < b->len + extra) cap *= 2;
    char *data = realloc(b->data, cap);
    if (!data) {
        fputs("utf8img: mémoire insuffisante\n", stderr);
        exit(1);
    }
    b->data = data;
    b->cap = cap;
}

static void buf_puts(Buf *b, const char *s) {
    size_t n = strlen(s);
    buf_reserve(b, n);
    memcpy(b->data + b->len, s, n);
    b->len += n;
}

static void buf_printf(Buf *b, const char *fmt, ...) {
    char tmp[128];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(tmp, sizeof tmp, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if ((size_t)n < sizeof tmp) {
        buf_reserve(b, (size_t)n);
        memcpy(b->data + b->len, tmp, (size_t)n);
        b->len += (size_t)n;
        return;
    }
    buf_reserve(b, (size_t)n + 1);
    va_start(ap, fmt);
    vsnprintf(b->data + b->len, (size_t)n + 1, fmt, ap);
    va_end(ap);
    b->len += (size_t)n;
}

/* webp */

static int is_webp_file(const char *path) {
    unsigned char head[12];
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    size_t n = fread(head, 1, sizeof head, f);
    fclose(f);
    return n == sizeof head && memcmp(head, "RIFF", 4) == 0 &&
           memcmp(head + 8, "WEBP", 4) == 0;
}

static unsigned char *read_file(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return NULL;
    }
    long n = ftell(f);
    if (n < 0) {
        fclose(f);
        return NULL;
    }
    rewind(f);
    unsigned char *data = malloc(n > 0 ? (size_t)n : 1);
    if (!data) {
        fclose(f);
        return NULL;
    }
    if (fread(data, 1, (size_t)n, f) != (size_t)n) {
        free(data);
        fclose(f);
        return NULL;
    }
    fclose(f);
    *size = (size_t)n;
    return data;
}

typedef int (*webp_get_info_fn)(const unsigned char *, size_t, int *, int *);
typedef unsigned char *(*webp_decode_rgba_fn)(const unsigned char *, size_t,
                                              int *, int *);

/* webp */
static unsigned char *webp_via_libwebp(const unsigned char *data, size_t size,
                                       int *w, int *h) {
    static const char *names[] = {"libwebp.so.7", "libwebp.so.6", "libwebp.so",
                                  NULL};
    for (int i = 0; names[i]; i++) {
        void *lib = dlopen(names[i], RTLD_LAZY | RTLD_LOCAL);
        if (!lib) continue;
        webp_get_info_fn get_info =
            (webp_get_info_fn)dlsym(lib, "WebPGetInfo");
        webp_decode_rgba_fn decode =
            (webp_decode_rgba_fn)dlsym(lib, "WebPDecodeRGBA");
        if (get_info && decode) {
            int iw = 0, ih = 0;
            if (get_info(data, size, &iw, &ih) && iw > 0 && ih > 0) {
                unsigned char *rgba = decode(data, size, &iw, &ih);
                if (rgba) {
                    *w = iw;
                    *h = ih;
                    return rgba;
                }
            }
        }
        dlclose(lib);
    }
    return NULL;
}

static void shell_quote(char *out, size_t cap, const char *s) {
    size_t o = 0;
    if (o + 1 < cap) out[o++] = '\'';
    for (; *s && o + 6 < cap; s++) {
        if (*s == '\'') {
            memcpy(out + o, "'\\''", 4);
            o += 4;
        } else {
            out[o++] = *s;
        }
    }
    if (o + 1 < cap) out[o++] = '\'';
    out[o] = '\0';
}

/* fallback */
static unsigned char *webp_via_converter(const char *path, int *w, int *h,
                                         char *err, size_t errlen) {
    char tmpdir[] = "/tmp/utf8img-XXXXXX";
    if (!mkdtemp(tmpdir)) {
        snprintf(err, errlen, "dossier temporaire : %s", strerror(errno));
        return NULL;
    }
    char out[512];
    snprintf(out, sizeof out, "%s/out.png", tmpdir);

    char qin[4096], qout[4096];
    shell_quote(qin, sizeof qin, path);
    shell_quote(qout, sizeof qout, out);

    static const char *cmds[] = {
        "dwebp %s -o %s >/dev/null 2>&1",
        "magick %s %s >/dev/null 2>&1",
        "convert %s %s >/dev/null 2>&1",
        "ffmpeg -y -loglevel error -i %s %s >/dev/null 2>&1",
        "python3 -c \"import sys;from PIL import Image;"
        "Image.open(sys.argv[1]).convert('RGBA').save(sys.argv[2])\" %s %s "
        ">/dev/null 2>&1",
        NULL};

    unsigned char *pixels = NULL;
    for (int i = 0; cmds[i] && !pixels; i++) {
        char cmd[8192];
        snprintf(cmd, sizeof cmd, cmds[i], qin, qout);
        if (system(cmd) != 0) continue;
        struct stat st;
        if (stat(out, &st) != 0 || st.st_size <= 0) continue;
        int iw = 0, ih = 0, n = 0;
        unsigned char *loaded = stbi_load(out, &iw, &ih, &n, 4);
        if (loaded) {
            *w = iw;
            *h = ih;
            pixels = loaded;
        }
    }

    unlink(out);
    rmdir(tmpdir);
    if (!pixels && err && errlen)
        snprintf(err, errlen,
                 "WebP illisible : installe libwebp, dwebp, ImageMagick, "
                 "ffmpeg ou python3-Pillow");
    return pixels;
}

/* loading */

static Image load_image(const char *path, char *err, size_t errlen) {
    Image img = {0};
    err[0] = '\0';

    int w = 0, h = 0, n = 0;
    unsigned char *rgba = stbi_load(path, &w, &h, &n, 4);

    if (!rgba) {
        if (!is_webp_file(path)) {
            const char *reason = stbi_failure_reason();
            snprintf(err, errlen, "%s", reason ? reason : "format non reconnu");
            return img;
        }
        size_t size = 0;
        unsigned char *raw = read_file(path, &size);
        if (raw) rgba = webp_via_libwebp(raw, size, &w, &h);
        free(raw);
        if (!rgba) rgba = webp_via_converter(path, &w, &h, err, errlen);
        if (!rgba) {
            if (!err[0])
                snprintf(err, errlen, "décodage WebP impossible");
            return img;
        }
    }

    img.rgb = malloc((size_t)w * (size_t)h * 3);
    if (!img.rgb) {
        free(rgba);
        snprintf(err, errlen, "mémoire insuffisante (%dx%d)", w, h);
        return img;
    }

    /* note */
    size_t count = (size_t)w * (size_t)h;
    for (size_t i = 0; i < count; i++) {
        unsigned a = rgba[i * 4 + 3];
        img.rgb[i * 3 + 0] = (unsigned char)((rgba[i * 4 + 0] * a + 127) / 255);
        img.rgb[i * 3 + 1] = (unsigned char)((rgba[i * 4 + 1] * a + 127) / 255);
        img.rgb[i * 3 + 2] = (unsigned char)((rgba[i * 4 + 2] * a + 127) / 255);
    }
    free(rgba);
    img.w = w;
    img.h = h;
    return img;
}

/* note */

static unsigned char clamp_byte(double v) {
    if (v <= 0.0) return 0;
    if (v >= 255.0) return 255;
    return (unsigned char)(v + 0.5);
}

/* note */
static void resample(const Image *img, int tw, int th, unsigned char *out) {
    static float lin[256];
    static int ready = 0;
    if (!ready) {
        for (int i = 0; i < 256; i++) lin[i] = powf(i / 255.0f, 2.2f);
        ready = 1;
    }

    int upscale = (tw >= img->w && th >= img->h);

    for (int ty = 0; ty < th; ty++) {
        for (int tx = 0; tx < tw; tx++) {
            double r, g, b;
            if (!upscale) {
                int x0 = (int)((double)tx * img->w / tw);
                int x1 = (int)ceil((double)(tx + 1) * img->w / tw);
                int y0 = (int)((double)ty * img->h / th);
                int y1 = (int)ceil((double)(ty + 1) * img->h / th);
                if (x1 <= x0) x1 = x0 + 1;
                if (y1 <= y0) y1 = y0 + 1;
                if (x1 > img->w) x1 = img->w;
                if (y1 > img->h) y1 = img->h;

                double sr = 0, sg = 0, sb = 0;
                int count = 0;
                for (int y = y0; y < y1; y++) {
                    const unsigned char *row =
                        img->rgb + (size_t)y * img->w * 3;
                    for (int x = x0; x < x1; x++) {
                        const unsigned char *p = row + (size_t)x * 3;
                        sr += lin[p[0]];
                        sg += lin[p[1]];
                        sb += lin[p[2]];
                        count++;
                    }
                }
                if (count < 1) count = 1;
                r = pow(sr / count, 1.0 / 2.2) * 255.0;
                g = pow(sg / count, 1.0 / 2.2) * 255.0;
                b = pow(sb / count, 1.0 / 2.2) * 255.0;
            } else {
                double fx = (tx + 0.5) * img->w / tw - 0.5;
                double fy = (ty + 0.5) * img->h / th - 0.5;
                int x0 = (int)floor(fx), y0 = (int)floor(fy);
                double dx = fx - x0, dy = fy - y0;
                int x1 = x0 + 1, y1 = y0 + 1;
                if (x0 < 0) x0 = 0;
                if (y0 < 0) y0 = 0;
                if (x1 >= img->w) x1 = img->w - 1;
                if (y1 >= img->h) y1 = img->h - 1;
                if (x0 >= img->w) x0 = img->w - 1;
                if (y0 >= img->h) y0 = img->h - 1;

                const unsigned char *p00 = img->rgb + ((size_t)y0 * img->w + x0) * 3;
                const unsigned char *p10 = img->rgb + ((size_t)y0 * img->w + x1) * 3;
                const unsigned char *p01 = img->rgb + ((size_t)y1 * img->w + x0) * 3;
                const unsigned char *p11 = img->rgb + ((size_t)y1 * img->w + x1) * 3;
                for (int c = 0; c < 3; c++) {
                    double top = p00[c] * (1 - dx) + p10[c] * dx;
                    double bot = p01[c] * (1 - dx) + p11[c] * dx;
                    double v = top * (1 - dy) + bot * dy;
                    if (c == 0) r = v;
                    else if (c == 1) g = v;
                    else b = v;
                }
            }
            unsigned char *o = out + ((size_t)ty * tw + tx) * 3;
            o[0] = clamp_byte(r);
            o[1] = clamp_byte(g);
            o[2] = clamp_byte(b);
        }
    }
}

/* rendering */

static void render_color(const unsigned char *px, int cols, int rows, Buf *out) {
    int last_fg = -1, last_bg = -1;
    for (int y = 0; y < rows; y++) {
        for (int x = 0; x < cols; x++) {
            const unsigned char *top = px + ((size_t)(y * 2) * cols + x) * 3;
            const unsigned char *bot = px + ((size_t)(y * 2 + 1) * cols + x) * 3;
            int fg = (top[0] << 16) | (top[1] << 8) | top[2];
            int bg = (bot[0] << 16) | (bot[1] << 8) | bot[2];
            if (fg != last_fg) {
                buf_printf(out, "\x1b[38;2;%d;%d;%dm", top[0], top[1], top[2]);
                last_fg = fg;
            }
            if (bg != last_bg) {
                buf_printf(out, "\x1b[48;2;%d;%d;%dm", bot[0], bot[1], bot[2]);
                last_bg = bg;
            }
            buf_puts(out, BLOCK);
        }
        buf_puts(out, "\x1b[0m\n");
        last_fg = last_bg = -1;
    }
}

static void render_braille(const Image *img, int cols, int rows, int invert, Buf *out) {
    /* braille */
    static const unsigned char dot_mask[4][2] = {
        {0x01, 0x08},
        {0x02, 0x10},
        {0x04, 0x20},
        {0x40, 0x80}
    };
    int pw = cols * 2;
    int ph = rows * 4;
    unsigned char *px = malloc((size_t)pw * ph * 3);
    if (!px) return;
    resample(img, pw, ph, px);

    /* note */
    double *lum = malloc((size_t)pw * ph * sizeof(double));
    if (!lum) { free(px); return; }
    for (int i = 0; i < pw * ph; i++) {
        const unsigned char *p = px + (size_t)i * 3;
        double y = 0.2126 * p[0] + 0.7152 * p[1] + 0.0722 * p[2];
        lum[i] = invert ? (255.0 - y) : y;
    }
    free(px);

    for (int y = 0; y < ph; y++) {
        for (int x = 0; x < pw; x++) {
            double old_v = lum[y * pw + x];
            double new_v = old_v < 128.0 ? 0.0 : 255.0;
            double err = old_v - new_v;
            lum[y * pw + x] = new_v;
            if (x + 1 < pw) lum[y * pw + (x + 1)] += err * (7.0 / 16.0);
            if (y + 1 < ph) {
                if (x > 0) lum[(y + 1) * pw + (x - 1)] += err * (3.0 / 16.0);
                lum[(y + 1) * pw + x] += err * (5.0 / 16.0);
                if (x + 1 < pw) lum[(y + 1) * pw + (x + 1)] += err * (1.0 / 16.0);
            }
        }
    }

    for (int cy = 0; cy < rows; cy++) {
        for (int cx = 0; cx < cols; cx++) {
            unsigned int mask = 0;
            for (int dy = 0; dy < 4; dy++) {
                int py = cy * 4 + dy;
                if (py >= ph) continue;
                for (int dx = 0; dx < 2; dx++) {
                    int px_i = cx * 2 + dx;
                    if (px_i >= pw) continue;
                    /* note */
                    if (lum[py * pw + px_i] < 128.0) {
                        mask |= dot_mask[dy][dx];
                    }
                }
            }
            unsigned int cp = 0x2800u + mask;
            char utf8[4];
            utf8[0] = (char)(0xE0u | (cp >> 12));
            utf8[1] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
            utf8[2] = (char)(0x80u | (cp & 0x3Fu));
            utf8[3] = '\0';
            buf_puts(out, utf8);
        }
        buf_puts(out, "\n");
    }
    free(lum);
}

static void render_mono(const unsigned char *px, int cols, int rows, Buf *out) {
    static const char ramp[] = " .:-=+*#%@";
    for (int y = 0; y < rows; y++) {
        for (int x = 0; x < cols; x++) {
            const unsigned char *p = px + ((size_t)y * cols + x) * 3;
            double lum = 0.2126 * p[0] + 0.7152 * p[1] + 0.0722 * p[2];
            int idx = (int)(lum / 255.0 * 9.0 + 0.5);
            if (idx < 0) idx = 0;
            if (idx > 9) idx = 9;
            char ch[2] = {ramp[idx], '\0'};
            buf_puts(out, ch);
        }
        buf_puts(out, "\n");
    }
}

/* main */

int main(int argc, char **argv) {
    const char *path = NULL;
    int width = 0;
    int color = 1;
    int braille = 0;
    int invert = 0;

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-w") || !strcmp(argv[i], "--width")) {
            if (i + 1 >= argc) {
                die("option %s : valeur manquante", argv[i]);
                return 2;
            }
            width = atoi(argv[++i]);
            if (width <= 0) {
                die("largeur invalide : %s", argv[i]);
                return 2;
            }
        } else if (!strcmp(argv[i], "--no-color")) {
            color = 0;
        } else if (!strcmp(argv[i], "--braille")) {
            braille = 1;
        } else if (!strcmp(argv[i], "--invert")) {
            invert = 1;
        } else if (!strcmp(argv[i], "-h") || !strcmp(argv[i], "--help")) {
            usage(stdout);
            return 0;
        } else if (argv[i][0] == '-' && argv[i][1] != '\0') {
            die("option inconnue : %s", argv[i]);
            usage(stderr);
            return 2;
        } else if (!path) {
            path = argv[i];
        } else {
            die("trop d'arguments (une seule image)");
            return 2;
        }
    }

    if (!path) {
        usage(stderr);
        return 2;
    }

    char err[512];
    Image img = load_image(path, err, sizeof err);
    if (!img.rgb) {
        die("%s : %s", path, err);
        return 1;
    }

    int term_cols = 80, term_rows = 24;
    terminal_size(&term_cols, &term_rows);

    int max_rows = term_rows > 1 ? term_rows - 1 : 1;
    int cols = term_cols;
    if (width > 0 && width < cols) cols = width;
    if (cols < 1) cols = 1;

    double aspect = (double)img.h / (double)img.w;
    int rows = (int)(cols * aspect / 2.0 + 0.5);
    if (rows < 1) rows = 1;
    if (rows > max_rows) {
        rows = max_rows;
        cols = (int)(rows * 2.0 / aspect + 0.5);
        if (cols < 1) cols = 1;
        if (cols > term_cols) cols = term_cols;
    }

    Buf out = {0};
    if (braille) {
        render_braille(&img, cols, rows, invert, &out);
        fwrite(out.data, 1, out.len, stdout);
        free(out.data);
        free(img.rgb);
        return 0;
    }

    int pixel_h = color ? rows * 2 : rows;
    unsigned char *px = malloc((size_t)cols * (size_t)pixel_h * 3);
    if (!px) {
        die("mémoire insuffisante");
        free(img.rgb);
        return 1;
    }

    resample(&img, cols, pixel_h, px);

    if (color)
        render_color(px, cols, rows, &out);
    else
        render_mono(px, cols, rows, &out);

    if (out.len > 0) fwrite(out.data, 1, out.len, stdout);
    fflush(stdout);

    free(out.data);
    free(px);
    free(img.rgb);
    return 0;
}

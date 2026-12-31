#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>

#include "quds_gfx_windows.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif

#define QGFX_KEY_Q_SIZE  64
#define QGFX_TEXT_Q_SIZE 64
#define QGFX_FONT_SLOTS  64

typedef struct QGfxFontSlot {
    bool   used;
    int    px;
    bool   bold;
    bool   mono;
    HFONT  hfont;
} QGfxFontSlot;

typedef struct QGfxWindows {
    int width;
    int height;
    uint32_t *pixels;
    bool running;

    int clip_x0, clip_y0, clip_x1, clip_y1;
    bool clip_active;

    int  mouse_x, mouse_y;
    bool mouse_down, mouse_clicked, mouse_dbl_clicked;
    int64_t last_click_ms;
    int     last_click_x, last_click_y;
    bool mouse_rdown, mouse_rclicked;
    int  wheel_delta;
    bool had_input_event;

    int64_t key_q[QGFX_KEY_Q_SIZE];
    int     key_head, key_tail;

    char    text_q[QGFX_TEXT_Q_SIZE][8];
    int     text_head, text_tail;

    bool    mod_ctrl, mod_shift;
    bool    keys_down[1024];

    char    font_name[128];
    char    mono_font_name[128];
    wchar_t ui_face[64];
    wchar_t mono_face[64];

    HWND       hwnd;
    HDC        hdc;
    HDC        mem_dc;
    HBITMAP    dib_bmp;
    HBITMAP    old_bmp;
    BITMAPINFO bmi;
    LARGE_INTEGER qpc_freq;

    QGfxFontSlot fonts[QGFX_FONT_SLOTS];
} QGfxWindows;

static QGfxWindows g_gfx;

/* =========================================================================
 * UTF-8 Decoder + Arabic Contextual Shaper + BiDi Visual Engine
 * ========================================================================= */
typedef struct ArForm {
    uint16_t cp, iso, fin, ini, med;
} ArForm;

static const ArForm g_ar_forms[] = {
    { 0x0621, 0xFE80, 0xFE80, 0x0000, 0x0000 },
    { 0x0622, 0xFE81, 0xFE82, 0x0000, 0x0000 },
    { 0x0623, 0xFE83, 0xFE84, 0x0000, 0x0000 },
    { 0x0624, 0xFE85, 0xFE86, 0x0000, 0x0000 },
    { 0x0625, 0xFE87, 0xFE88, 0x0000, 0x0000 },
    { 0x0626, 0xFE89, 0xFE8A, 0xFE8B, 0xFE8C },
    { 0x0627, 0xFE8D, 0xFE8E, 0x0000, 0x0000 },
    { 0x0628, 0xFE8F, 0xFE90, 0xFE91, 0xFE92 },
    { 0x0629, 0xFE93, 0xFE94, 0x0000, 0x0000 },
    { 0x062A, 0xFE95, 0xFE96, 0xFE97, 0xFE98 },
    { 0x062B, 0xFE99, 0xFE9A, 0xFE9B, 0xFE9C },
    { 0x062C, 0xFE9D, 0xFE9E, 0xFE9F, 0xFEA0 },
    { 0x062D, 0xFEA1, 0xFEA2, 0xFEA3, 0xFEA4 },
    { 0x062E, 0xFEA5, 0xFEA6, 0xFEA7, 0xFEA8 },
    { 0x062F, 0xFEA9, 0xFEAA, 0x0000, 0x0000 },
    { 0x0630, 0xFEAB, 0xFEAC, 0x0000, 0x0000 },
    { 0x0631, 0xFEAD, 0xFEAE, 0x0000, 0x0000 },
    { 0x0632, 0xFEAF, 0xFEB0, 0x0000, 0x0000 },
    { 0x0633, 0xFEB1, 0xFEB2, 0xFEB3, 0xFEB4 },
    { 0x0634, 0xFEB5, 0xFEB6, 0xFEB7, 0xFEB8 },
    { 0x0635, 0xFEB9, 0xFEBA, 0xFEBB, 0xFEBC },
    { 0x0636, 0xFEBD, 0xFEBE, 0xFEBF, 0xFEC0 },
    { 0x0637, 0xFEC1, 0xFEC2, 0xFEC3, 0xFEC4 },
    { 0x0638, 0xFEC5, 0xFEC6, 0xFEC7, 0xFEC8 },
    { 0x0639, 0xFEC9, 0xFECA, 0xFECB, 0xFECC },
    { 0x063A, 0xFECD, 0xFECE, 0xFECF, 0xFED0 },
    { 0x0640, 0x0640, 0x0640, 0x0640, 0x0640 },
    { 0x0641, 0xFED1, 0xFED2, 0xFED3, 0xFED4 },
    { 0x0642, 0xFED5, 0xFED6, 0xFED7, 0xFED8 },
    { 0x0643, 0xFED9, 0xFEDA, 0xFEDB, 0xFEDC },
    { 0x0644, 0xFEDD, 0xFEDE, 0xFEDF, 0xFEE0 },
    { 0x0645, 0xFEE1, 0xFEE2, 0xFEE3, 0xFEE4 },
    { 0x0646, 0xFEE5, 0xFEE6, 0xFEE7, 0xFEE8 },
    { 0x0647, 0xFEE9, 0xFEEA, 0xFEEB, 0xFEEC },
    { 0x0648, 0xFEED, 0xFEEE, 0x0000, 0x0000 },
    { 0x0649, 0xFEEF, 0xFEF0, 0x0000, 0x0000 },
    { 0x064A, 0xFEF1, 0xFEF2, 0xFEF3, 0xFEF4 },
};

static const ArForm *find_ar_form(uint32_t cp) {
    for (size_t i = 0; i < sizeof(g_ar_forms) / sizeof(g_ar_forms[0]); i++) {
        if (g_ar_forms[i].cp == cp) return &g_ar_forms[i];
    }
    return NULL;
}

static bool is_ar_diacritic(uint32_t cp) {
    return (cp >= 0x064B && cp <= 0x065F) || cp == 0x0670;
}
static bool is_rtl_cp(uint32_t cp) {
    return (cp >= 0x0600 && cp <= 0x06FF) || (cp >= 0xFE70 && cp <= 0xFEFF);
}
static bool is_ltr_strong(uint32_t cp) {
    return (cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z') || (cp >= '0' && cp <= '9');
}
static bool is_ltr_inner_punct(uint32_t cp) {
    return cp == '.' || cp == '-' || cp == '_' || cp == '/' || cp == '\\' ||
           cp == ':' || cp == '%' || cp == '+' || cp == '#';
}
static uint32_t mirror_bracket(uint32_t cp) {
    if (cp == '(') return ')';
    if (cp == ')') return '(';
    if (cp == '[') return ']';
    if (cp == ']') return '[';
    if (cp == '{') return '}';
    if (cp == '}') return '{';
    return cp;
}

static int decode_utf8(const char *s, size_t len, uint32_t *out, int max_out) {
    int n = 0; size_t i = 0;
    while (i < len && n < max_out) {
        unsigned char c = (unsigned char)s[i];
        uint32_t cp = 0;
        if (c < 0x80) { cp = c; i += 1; }
        else if ((c & 0xE0) == 0xC0 && i + 1 < len) {
            cp = ((uint32_t)(c & 0x1F) << 6) | (uint32_t)(s[i + 1] & 0x3F); i += 2;
        } else if ((c & 0xF0) == 0xE0 && i + 2 < len) {
            cp = ((uint32_t)(c & 0x0F) << 12) | ((uint32_t)(s[i + 1] & 0x3F) << 6) | (uint32_t)(s[i + 2] & 0x3F); i += 3;
        } else if ((c & 0xF8) == 0xF0 && i + 3 < len) {
            cp = ((uint32_t)(c & 0x07) << 18) | ((uint32_t)(s[i + 1] & 0x3F) << 12) |
                 ((uint32_t)(s[i + 2] & 0x3F) << 6) | (uint32_t)(s[i + 3] & 0x3F); i += 4;
        } else { cp = '?'; i += 1; }
        out[n++] = cp;
    }
    return n;
}

static int shape_and_bidi_utf16(const char *utf8, size_t len, WCHAR *out_w, int max_w) {
    uint32_t raw[1024], shaped[1024], vis[1024];
    int rn = decode_utf8(utf8, len, raw, 1024);
    if (rn <= 0) return 0;

    bool has_rtl = false;
    for (int i = 0; i < rn; i++) {
        if (is_rtl_cp(raw[i])) { has_rtl = true; break; }
    }
    int vn = 0;
    if (!has_rtl) {
        vn = rn < 1024 ? rn : 1024;
        memcpy(vis, raw, (size_t)vn * sizeof(uint32_t));
    } else {
        int sn = 0;
        for (int i = 0; i < rn && sn < 1024; i++) {
            uint32_t cp = raw[i];
            const ArForm *f = find_ar_form(cp);
            if (!f) { shaped[sn++] = cp; continue; }
            int pi = i - 1;
            while (pi >= 0 && is_ar_diacritic(raw[pi])) pi--;
            const ArForm *pf = (pi >= 0) ? find_ar_form(raw[pi]) : NULL;
            bool conn_prev = (pf && pf->ini != 0);

            int ni = i + 1;
            while (ni < rn && is_ar_diacritic(raw[ni])) ni++;
            if (cp == 0x0644 && ni < rn) {
                uint32_t nc = raw[ni], lig = 0;
                if (nc == 0x0622) lig = conn_prev ? 0xFEF6 : 0xFEF5;
                else if (nc == 0x0623) lig = conn_prev ? 0xFEF8 : 0xFEF7;
                else if (nc == 0x0625) lig = conn_prev ? 0xFEFA : 0xFEF9;
                else if (nc == 0x0627) lig = conn_prev ? 0xFEFC : 0xFEFB;
                if (lig != 0) { shaped[sn++] = lig; i = ni; continue; }
            }
            const ArForm *nf = (ni < rn) ? find_ar_form(raw[ni]) : NULL;
            bool conn_next = (nf != NULL && f->ini != 0);
            if (conn_prev && conn_next && f->med) shaped[sn++] = f->med;
            else if (conn_prev && f->fin) shaped[sn++] = f->fin;
            else if (conn_next && f->ini) shaped[sn++] = f->ini;
            else shaped[sn++] = f->iso;
        }
        int first_dir = 0;
        for (int i = 0; i < sn; i++) {
            if (is_rtl_cp(shaped[i])) { first_dir = 1; break; }
            if (is_ltr_strong(shaped[i])) { first_dir = -1; break; }
        }
        if (first_dir == 1) {
            int i = sn - 1;
            while (i >= 0 && vn < 1024) {
                if (is_ltr_strong(shaped[i])) {
                    int end = i;
                    while (i > 0 && (is_ltr_strong(shaped[i - 1]) ||
                           (is_ltr_inner_punct(shaped[i - 1]) && i >= 2 && is_ltr_strong(shaped[i - 2])))) i--;
                    for (int k = i; k <= end && vn < 1024; k++) vis[vn++] = shaped[k];
                    i--;
                } else { vis[vn++] = mirror_bracket(shaped[i]); i--; }
            }
        } else {
            int i = 0;
            while (i < sn && vn < 1024) {
                if (is_rtl_cp(shaped[i])) {
                    int start = i;
                    while (i + 1 < sn && (is_rtl_cp(shaped[i + 1]) ||
                           (shaped[i + 1] == ' ' && i + 2 < sn && is_rtl_cp(shaped[i + 2])))) i++;
                    for (int k = i; k >= start && vn < 1024; k--) vis[vn++] = shaped[k];
                    i++;
                } else { vis[vn++] = shaped[i++]; }
            }
        }
    }

    int wn = 0;
    for (int i = 0; i < vn && wn < max_w - 1; i++) {
        uint32_t cp = vis[i];
        if (cp <= 0xFFFFu) {
            out_w[wn++] = (WCHAR)cp;
        } else if (wn + 2 < max_w) {
            cp -= 0x10000u;
            out_w[wn++] = (WCHAR)(0xD800u + (cp >> 10));
            out_w[wn++] = (WCHAR)(0xDC00u + (cp & 0x3FFu));
        }
    }
    out_w[wn] = 0;
    return wn;
}

static void push_key(int64_t k) {
    int next = (g_gfx.key_tail + 1) % QGFX_KEY_Q_SIZE;
    if (next != g_gfx.key_head) {
        g_gfx.key_q[g_gfx.key_tail] = k;
        g_gfx.key_tail = next;
    }
    g_gfx.had_input_event = true;
}

static void push_text_utf8(const char *s, size_t n) {
    if (n == 0 || n >= 8) return;
    int next = (g_gfx.text_tail + 1) % QGFX_TEXT_Q_SIZE;
    if (next != g_gfx.text_head) {
        memcpy(g_gfx.text_q[g_gfx.text_tail], s, n);
        g_gfx.text_q[g_gfx.text_tail][n] = '\0';
        g_gfx.text_tail = next;
    }
    g_gfx.had_input_event = true;
}

/* =========================================================================
 * Anti-Aliased SDF Vector & Compositing Engine
 * ========================================================================= */
static inline uint32_t blend_pixel(uint32_t dst, uint32_t src, uint32_t a) {
    if (a == 0) return dst;
    if (a >= 255) return src & 0x00FFFFFFu;
    uint32_t ia = 255u - a;
    uint32_t r = (((src >> 16) & 0xFFu) * a + ((dst >> 16) & 0xFFu) * ia + 127u) / 255u;
    uint32_t g = (((src >>  8) & 0xFFu) * a + ((dst >>  8) & 0xFFu) * ia + 127u) / 255u;
    uint32_t b = (( src        & 0xFFu) * a + ( dst        & 0xFFu) * ia + 127u) / 255u;
    return (r << 16) | (g << 8) | b;
}

static inline uint32_t lerp_rgb(uint32_t c0, uint32_t c1, float t) {
    if (t <= 0.0f) return c0;
    if (t >= 1.0f) return c1;
    uint32_t r0 = (c0 >> 16) & 0xFFu, g0 = (c0 >> 8) & 0xFFu, b0 = c0 & 0xFFu;
    uint32_t r1 = (c1 >> 16) & 0xFFu, g1 = (c1 >> 8) & 0xFFu, b1 = c1 & 0xFFu;
    uint32_t r = (uint32_t)(r0 + (r1 - (float)r0) * t + 0.5f);
    uint32_t g = (uint32_t)(g0 + (g1 - (float)g0) * t + 0.5f);
    uint32_t b = (uint32_t)(b0 + (b1 - (float)b0) * t + 0.5f);
    return (r << 16) | (g << 8) | b;
}

static inline float sdf_rrect(float px, float py, float hx, float hy, float r) {
    float qx = fabsf(px) - (hx - r);
    float qy = fabsf(py) - (hy - r);
    float ox = qx > 0.0f ? qx : 0.0f;
    float oy = qy > 0.0f ? qy : 0.0f;
    float inside = qx > qy ? qx : qy;
    if (inside > 0.0f) inside = 0.0f;
    return sqrtf(ox * ox + oy * oy) + inside - r;
}

void qgfx_clear(int64_t rgb) {
    if (!g_gfx.pixels) return;
    uint32_t c = (uint32_t)rgb & 0x00FFFFFFu;
    int total = g_gfx.width * g_gfx.height;
    for (int i = 0; i < total; i++) g_gfx.pixels[i] = c;
}

void qgfx_px(int64_t x, int64_t y, int64_t rgb) {
    if (x < g_gfx.clip_x0 || x >= g_gfx.clip_x1 || y < g_gfx.clip_y0 || y >= g_gfx.clip_y1) return;
    g_gfx.pixels[(int)y * g_gfx.width + (int)x] = (uint32_t)rgb & 0x00FFFFFFu;
}

void qgfx_rect(int64_t x, int64_t y, int64_t w, int64_t h, int64_t rgb) {
    qgfx_rect_a(x, y, w, h, rgb, 255);
}

void qgfx_rect_a(int64_t x, int64_t y, int64_t w, int64_t h, int64_t rgb, int64_t alpha) {
    if (!g_gfx.pixels || w <= 0 || h <= 0 || alpha <= 0) return;
    int x0 = (int)x, y0 = (int)y, x1 = (int)(x + w), y1 = (int)(y + h);
    if (x0 < g_gfx.clip_x0) x0 = g_gfx.clip_x0;
    if (y0 < g_gfx.clip_y0) y0 = g_gfx.clip_y0;
    if (x1 > g_gfx.clip_x1) x1 = g_gfx.clip_x1;
    if (y1 > g_gfx.clip_y1) y1 = g_gfx.clip_y1;
    if (x0 >= x1 || y0 >= y1) return;
    uint32_t c = (uint32_t)rgb & 0x00FFFFFFu;
    uint32_t a = alpha > 255 ? 255u : (uint32_t)alpha;
    if (a == 255u) {
        for (int py = y0; py < y1; py++) {
            uint32_t *row = g_gfx.pixels + py * g_gfx.width;
            for (int px = x0; px < x1; px++) row[px] = c;
        }
    } else {
        for (int py = y0; py < y1; py++) {
            uint32_t *row = g_gfx.pixels + py * g_gfx.width;
            for (int px = x0; px < x1; px++) row[px] = blend_pixel(row[px], c, a);
        }
    }
}

void qgfx_rect_outline(int64_t x, int64_t y, int64_t w, int64_t h, int64_t rgb) {
    if (w <= 0 || h <= 0) return;
    qgfx_rect(x, y, w, 1, rgb);
    qgfx_rect(x, y + h - 1, w, 1, rgb);
    qgfx_rect(x, y, 1, h, rgb);
    qgfx_rect(x + w - 1, y, 1, h, rgb);
}

void qgfx_grad_v(int64_t x, int64_t y, int64_t w, int64_t h, int64_t top_rgb, int64_t bot_rgb) {
    if (!g_gfx.pixels || w <= 0 || h <= 0) return;
    int x0 = (int)x, y0 = (int)y, x1 = (int)(x + w), y1 = (int)(y + h);
    if (x0 < g_gfx.clip_x0) x0 = g_gfx.clip_x0;
    if (y0 < g_gfx.clip_y0) y0 = g_gfx.clip_y0;
    if (x1 > g_gfx.clip_x1) x1 = g_gfx.clip_x1;
    if (y1 > g_gfx.clip_y1) y1 = g_gfx.clip_y1;
    float denom = (h > 1) ? (float)(h - 1) : 1.0f;
    for (int py = y0; py < y1; py++) {
        uint32_t c = lerp_rgb((uint32_t)top_rgb, (uint32_t)bot_rgb, (float)(py - (int)y) / denom);
        uint32_t *row = g_gfx.pixels + py * g_gfx.width;
        for (int px = x0; px < x1; px++) row[px] = c;
    }
}

void qgfx_grad_h(int64_t x, int64_t y, int64_t w, int64_t h, int64_t left_rgb, int64_t right_rgb) {
    if (!g_gfx.pixels || w <= 0 || h <= 0) return;
    int x0 = (int)x, y0 = (int)y, x1 = (int)(x + w), y1 = (int)(y + h);
    if (x0 < g_gfx.clip_x0) x0 = g_gfx.clip_x0;
    if (y0 < g_gfx.clip_y0) y0 = g_gfx.clip_y0;
    if (x1 > g_gfx.clip_x1) x1 = g_gfx.clip_x1;
    if (y1 > g_gfx.clip_y1) y1 = g_gfx.clip_y1;
    float denom = (w > 1) ? (float)(w - 1) : 1.0f;
    for (int py = y0; py < y1; py++) {
        uint32_t *row = g_gfx.pixels + py * g_gfx.width;
        for (int px = x0; px < x1; px++) {
            row[px] = lerp_rgb((uint32_t)left_rgb, (uint32_t)right_rgb, (float)(px - (int)x) / denom);
        }
    }
}

void qgfx_rrect_a(int64_t x, int64_t y, int64_t w, int64_t h, int64_t r, int64_t rgb, int64_t alpha) {
    if (!g_gfx.pixels || w <= 0 || h <= 0 || alpha <= 0) return;
    if (r <= 0) { qgfx_rect_a(x, y, w, h, rgb, alpha); return; }
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;

    int x0 = (int)x, y0 = (int)y, x1 = (int)(x + w), y1 = (int)(y + h);
    int cx0 = x0 < g_gfx.clip_x0 ? g_gfx.clip_x0 : x0;
    int cy0 = y0 < g_gfx.clip_y0 ? g_gfx.clip_y0 : y0;
    int cx1 = x1 > g_gfx.clip_x1 ? g_gfx.clip_x1 : x1;
    int cy1 = y1 > g_gfx.clip_y1 ? g_gfx.clip_y1 : y1;
    if (cx0 >= cx1 || cy0 >= cy1) return;

    float mid_x = (float)x + (float)w * 0.5f, mid_y = (float)y + (float)h * 0.5f;
    float hx = (float)w * 0.5f, hy = (float)h * 0.5f, rf = (float)r;
    uint32_t c = (uint32_t)rgb & 0x00FFFFFFu;
    int max_a = alpha > 255 ? 255 : (int)alpha;
    int ir = (int)r + 1;

    for (int py = cy0; py < cy1; py++) {
        uint32_t *row = g_gfx.pixels + py * g_gfx.width;
        if (py >= y0 + ir && py < y1 - ir) {
            if (max_a == 255) { for (int px = cx0; px < cx1; px++) row[px] = c; }
            else { for (int px = cx0; px < cx1; px++) row[px] = blend_pixel(row[px], c, (uint32_t)max_a); }
            continue;
        }
        float fy = (float)py + 0.5f - mid_y;
        for (int px = cx0; px < cx1; px++) {
            if (px >= x0 + ir && px < x1 - ir) {
                row[px] = (max_a == 255) ? c : blend_pixel(row[px], c, (uint32_t)max_a);
                continue;
            }
            float fx = (float)px + 0.5f - mid_x;
            float d = sdf_rrect(fx, fy, hx, hy, rf);
            if (d <= -0.5f) row[px] = (max_a == 255) ? c : blend_pixel(row[px], c, (uint32_t)max_a);
            else if (d < 0.5f) {
                int a = (int)((0.5f - d) * (float)max_a + 0.5f);
                if (a > 0) row[px] = blend_pixel(row[px], c, (uint32_t)a);
            }
        }
    }
}

void qgfx_rrect(int64_t x, int64_t y, int64_t w, int64_t h, int64_t r, int64_t rgb) {
    qgfx_rrect_a(x, y, w, h, r, rgb, 255);
}

void qgfx_rrect_grad_v(int64_t x, int64_t y, int64_t w, int64_t h, int64_t r, int64_t top_rgb, int64_t bot_rgb) {
    if (!g_gfx.pixels || w <= 0 || h <= 0) return;
    if (r <= 0) { qgfx_grad_v(x, y, w, h, top_rgb, bot_rgb); return; }
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;

    int x0 = (int)x, y0 = (int)y, x1 = (int)(x + w), y1 = (int)(y + h);
    int cx0 = x0 < g_gfx.clip_x0 ? g_gfx.clip_x0 : x0;
    int cy0 = y0 < g_gfx.clip_y0 ? g_gfx.clip_y0 : y0;
    int cx1 = x1 > g_gfx.clip_x1 ? g_gfx.clip_x1 : x1;
    int cy1 = y1 > g_gfx.clip_y1 ? g_gfx.clip_y1 : y1;
    if (cx0 >= cx1 || cy0 >= cy1) return;

    float mid_x = (float)x + (float)w * 0.5f, mid_y = (float)y + (float)h * 0.5f;
    float hx = (float)w * 0.5f, hy = (float)h * 0.5f, rf = (float)r;
    float denom = (h > 1) ? (float)(h - 1) : 1.0f;
    int ir = (int)r + 1;

    for (int py = cy0; py < cy1; py++) {
        uint32_t c = lerp_rgb((uint32_t)top_rgb, (uint32_t)bot_rgb, (float)(py - y0) / denom);
        uint32_t *row = g_gfx.pixels + py * g_gfx.width;
        if (py >= y0 + ir && py < y1 - ir) {
            for (int px = cx0; px < cx1; px++) row[px] = c;
            continue;
        }
        float fy = (float)py + 0.5f - mid_y;
        for (int px = cx0; px < cx1; px++) {
            if (px >= x0 + ir && px < x1 - ir) { row[px] = c; continue; }
            float fx = (float)px + 0.5f - mid_x;
            float d = sdf_rrect(fx, fy, hx, hy, rf);
            if (d <= -0.5f) row[px] = c;
            else if (d < 0.5f) {
                int a = (int)((0.5f - d) * 255.0f + 0.5f);
                if (a > 0) row[px] = blend_pixel(row[px], c, (uint32_t)a);
            }
        }
    }
}

void qgfx_rrect_outline(int64_t x, int64_t y, int64_t w, int64_t h, int64_t r, int64_t rgb) {
    if (!g_gfx.pixels || w <= 1 || h <= 1) return;
    if (r <= 0) { qgfx_rect_outline(x, y, w, h, rgb); return; }
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;

    int x0 = (int)x, y0 = (int)y, x1 = (int)(x + w), y1 = (int)(y + h);
    int cx0 = x0 < g_gfx.clip_x0 ? g_gfx.clip_x0 : x0;
    int cy0 = y0 < g_gfx.clip_y0 ? g_gfx.clip_y0 : y0;
    int cx1 = x1 > g_gfx.clip_x1 ? g_gfx.clip_x1 : x1;
    int cy1 = y1 > g_gfx.clip_y1 ? g_gfx.clip_y1 : y1;
    if (cx0 >= cx1 || cy0 >= cy1) return;

    float mid_x = (float)x + (float)w * 0.5f, mid_y = (float)y + (float)h * 0.5f;
    float hx = (float)w * 0.5f, hy = (float)h * 0.5f, rf = (float)r;
    uint32_t c = (uint32_t)rgb & 0x00FFFFFFu;
    int ir = (int)r + 2;

    for (int py = cy0; py < cy1; py++) {
        uint32_t *row = g_gfx.pixels + py * g_gfx.width;
        if (py >= y0 + ir && py < y1 - ir) {
            if (x0 >= cx0 && x0 < cx1) row[x0] = c;
            if (x1 - 1 >= cx0 && x1 - 1 < cx1) row[x1 - 1] = c;
            continue;
        }
        float fy = (float)py + 0.5f - mid_y;
        for (int px = cx0; px < cx1; px++) {
            if (px >= x0 + ir && px < x1 - ir) {
                if (py == y0 || py == y1 - 1) row[px] = c;
                continue;
            }
            float fx = (float)px + 0.5f - mid_x;
            float d = sdf_rrect(fx, fy, hx, hy, rf);
            float band = 1.0f - fabsf(d + 0.5f);
            if (band > 0.0f) {
                int a = (int)(band * 255.0f + 0.5f);
                if (a > 255) a = 255;
                row[px] = blend_pixel(row[px], c, (uint32_t)a);
            }
        }
    }
}

void qgfx_shadow_rrect(int64_t x, int64_t y, int64_t w, int64_t h, int64_t r, int64_t spread, int64_t alpha) {
    if (!g_gfx.pixels || w <= 0 || h <= 0 || spread <= 0 || alpha <= 0) return;
    int sp = (int)spread, sy_off = 2;
    int x0 = (int)x - sp, y0 = (int)y - sp + sy_off;
    int x1 = (int)(x + w) + sp, y1 = (int)(y + h) + sp + sy_off;
    int cx0 = x0 < g_gfx.clip_x0 ? g_gfx.clip_x0 : x0;
    int cy0 = y0 < g_gfx.clip_y0 ? g_gfx.clip_y0 : y0;
    int cx1 = x1 > g_gfx.clip_x1 ? g_gfx.clip_x1 : x1;
    int cy1 = y1 > g_gfx.clip_y1 ? g_gfx.clip_y1 : y1;
    if (cx0 >= cx1 || cy0 >= cy1) return;

    float mid_x = (float)x + (float)w * 0.5f, mid_y = (float)(y + sy_off) + (float)h * 0.5f;
    float hx = (float)w * 0.5f, hy = (float)h * 0.5f, rf = (float)r;
    float spf = (float)sp, max_a = (float)(alpha > 255 ? 255 : alpha);

    for (int py = cy0; py < cy1; py++) {
        uint32_t *row = g_gfx.pixels + py * g_gfx.width;
        float fy = (float)py + 0.5f - mid_y;
        for (int px = cx0; px < cx1; px++) {
            float fx = (float)px + 0.5f - mid_x;
            float d = sdf_rrect(fx, fy, hx, hy, rf);
            if (d >= spf) continue;
            if (d <= 0.0f) row[px] = blend_pixel(row[px], 0x000000u, (uint32_t)max_a);
            else {
                float t = 1.0f - (d / spf);
                int a = (int)(t * t * max_a + 0.5f);
                if (a > 0) row[px] = blend_pixel(row[px], 0x000000u, (uint32_t)a);
            }
        }
    }
}

void qgfx_line_a(int64_t x0, int64_t y0, int64_t x1, int64_t y1, int64_t rgb, int64_t thickness, int64_t alpha) {
    if (!g_gfx.pixels || alpha <= 0) return;
    if (thickness < 1) thickness = 1;
    float fx0 = (float)x0 + 0.5f, fy0 = (float)y0 + 0.5f;
    float fx1 = (float)x1 + 0.5f, fy1 = (float)y1 + 0.5f;
    float rad = (float)thickness * 0.5f;
    int pad = (int)rad + 2;
    int bx0 = (int)(x0 < x1 ? x0 : x1) - pad, by0 = (int)(y0 < y1 ? y0 : y1) - pad;
    int bx1 = (int)(x0 > x1 ? x0 : x1) + pad + 1, by1 = (int)(y0 > y1 ? y0 : y1) + pad + 1;
    if (bx0 < g_gfx.clip_x0) bx0 = g_gfx.clip_x0;
    if (by0 < g_gfx.clip_y0) by0 = g_gfx.clip_y0;
    if (bx1 > g_gfx.clip_x1) bx1 = g_gfx.clip_x1;
    if (by1 > g_gfx.clip_y1) by1 = g_gfx.clip_y1;
    if (bx0 >= bx1 || by0 >= by1) return;

    float dx = fx1 - fx0, dy = fy1 - fy0, len2 = dx * dx + dy * dy;
    uint32_t c = (uint32_t)rgb & 0x00FFFFFFu;
    float max_a = (float)(alpha > 255 ? 255 : alpha);

    for (int py = by0; py < by1; py++) {
        uint32_t *row = g_gfx.pixels + py * g_gfx.width;
        float qy = (float)py + 0.5f - fy0;
        for (int px = bx0; px < bx1; px++) {
            float qx = (float)px + 0.5f - fx0;
            float t = (len2 > 1e-6f) ? ((qx * dx + qy * dy) / len2) : 0.0f;
            if (t < 0.0f) t = 0.0f; else if (t > 1.0f) t = 1.0f;
            float ex = qx - dx * t, ey = qy - dy * t;
            float dist = sqrtf(ex * ex + ey * ey) - rad;
            if (dist <= -0.5f) row[px] = blend_pixel(row[px], c, (uint32_t)max_a);
            else if (dist < 0.5f) {
                int a = (int)((0.5f - dist) * max_a + 0.5f);
                if (a > 0) row[px] = blend_pixel(row[px], c, (uint32_t)a);
            }
        }
    }
}

void qgfx_line(int64_t x0, int64_t y0, int64_t x1, int64_t y1, int64_t rgb, int64_t thickness) {
    qgfx_line_a(x0, y0, x1, y1, rgb, thickness, 255);
}

void qgfx_circle_a(int64_t cx, int64_t cy, int64_t r, int64_t rgb, int64_t alpha) {
    if (!g_gfx.pixels || r <= 0 || alpha <= 0) return;
    int ir = (int)r + 1;
    int bx0 = (int)cx - ir, by0 = (int)cy - ir, bx1 = (int)cx + ir + 1, by1 = (int)cy + ir + 1;
    if (bx0 < g_gfx.clip_x0) bx0 = g_gfx.clip_x0;
    if (by0 < g_gfx.clip_y0) by0 = g_gfx.clip_y0;
    if (bx1 > g_gfx.clip_x1) bx1 = g_gfx.clip_x1;
    if (by1 > g_gfx.clip_y1) by1 = g_gfx.clip_y1;
    float rf = (float)r, max_a = (float)(alpha > 255 ? 255 : alpha);
    uint32_t c = (uint32_t)rgb & 0x00FFFFFFu;
    for (int py = by0; py < by1; py++) {
        uint32_t *row = g_gfx.pixels + py * g_gfx.width;
        float dy = (float)py + 0.5f - ((float)cy + 0.5f);
        for (int px = bx0; px < bx1; px++) {
            float dx = (float)px + 0.5f - ((float)cx + 0.5f);
            float d = sqrtf(dx * dx + dy * dy) - rf;
            if (d <= -0.5f) row[px] = blend_pixel(row[px], c, (uint32_t)max_a);
            else if (d < 0.5f) {
                int a = (int)((0.5f - d) * max_a + 0.5f);
                if (a > 0) row[px] = blend_pixel(row[px], c, (uint32_t)a);
            }
        }
    }
}

void qgfx_circle(int64_t cx, int64_t cy, int64_t r, int64_t rgb) {
    qgfx_circle_a(cx, cy, r, rgb, 255);
}

void qgfx_ring_a(int64_t cx, int64_t cy, int64_t r, int64_t thickness, int64_t rgb, int64_t alpha) {
    if (!g_gfx.pixels || r <= 0 || alpha <= 0) return;
    if (thickness < 1) thickness = 1;
    float half_t = (float)thickness * 0.5f, rf = (float)r;
    int ir = (int)r + (int)thickness + 2;
    int bx0 = (int)cx - ir, by0 = (int)cy - ir, bx1 = (int)cx + ir + 1, by1 = (int)cy + ir + 1;
    if (bx0 < g_gfx.clip_x0) bx0 = g_gfx.clip_x0;
    if (by0 < g_gfx.clip_y0) by0 = g_gfx.clip_y0;
    if (bx1 > g_gfx.clip_x1) bx1 = g_gfx.clip_x1;
    if (by1 > g_gfx.clip_y1) by1 = g_gfx.clip_y1;
    uint32_t c = (uint32_t)rgb & 0x00FFFFFFu;
    float max_a = (float)(alpha > 255 ? 255 : alpha);
    for (int py = by0; py < by1; py++) {
        uint32_t *row = g_gfx.pixels + py * g_gfx.width;
        float dy = (float)py + 0.5f - ((float)cy + 0.5f);
        for (int px = bx0; px < bx1; px++) {
            float dx = (float)px + 0.5f - ((float)cx + 0.5f);
            float d = fabsf(sqrtf(dx * dx + dy * dy) - rf) - half_t;
            if (d <= -0.5f) row[px] = blend_pixel(row[px], c, (uint32_t)max_a);
            else if (d < 0.5f) {
                int a = (int)((0.5f - d) * max_a + 0.5f);
                if (a > 0) row[px] = blend_pixel(row[px], c, (uint32_t)a);
            }
        }
    }
}

void qgfx_area_column(int64_t x, int64_t y_top, int64_t y_bot, int64_t rgb, int64_t top_alpha, int64_t bot_alpha) {
    if (!g_gfx.pixels || x < g_gfx.clip_x0 || x >= g_gfx.clip_x1) return;
    if (y_bot <= y_top) return;
    int y0 = (int)y_top < g_gfx.clip_y0 ? g_gfx.clip_y0 : (int)y_top;
    int y1 = (int)y_bot > g_gfx.clip_y1 ? g_gfx.clip_y1 : (int)y_bot;
    float span = (float)(y_bot - y_top);
    uint32_t c = (uint32_t)rgb & 0x00FFFFFFu;
    for (int py = y0; py < y1; py++) {
        float t = (float)(py - (int)y_top) / span;
        int a = (int)((float)top_alpha + ((float)bot_alpha - (float)top_alpha) * t + 0.5f);
        if (a > 0) {
            if (a > 255) a = 255;
            uint32_t *dst = &g_gfx.pixels[py * g_gfx.width + (int)x];
            *dst = blend_pixel(*dst, c, (uint32_t)a);
        }
    }
}

void qgfx_clip_set(int64_t x, int64_t y, int64_t w, int64_t h) {
    int x0 = (int)x, y0 = (int)y, x1 = (int)(x + w), y1 = (int)(y + h);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > g_gfx.width) x1 = g_gfx.width;
    if (y1 > g_gfx.height) y1 = g_gfx.height;
    g_gfx.clip_x0 = x0; g_gfx.clip_y0 = y0;
    g_gfx.clip_x1 = x1; g_gfx.clip_y1 = y1;
    g_gfx.clip_active = true;
}

void qgfx_clip_reset(void) {
    g_gfx.clip_x0 = 0; g_gfx.clip_y0 = 0;
    g_gfx.clip_x1 = g_gfx.width; g_gfx.clip_y1 = g_gfx.height;
    g_gfx.clip_active = false;
}

/* =========================================================================
 * Host Windows GDI TrueType Typography (Exact Pixel Sizes + Font Discovery)
 * ========================================================================= */
static int CALLBACK enum_font_cb(const LOGFONTW *lf, const TEXTMETRICW *tm, DWORD type, LPARAM lparam) {
    (void)lf; (void)tm; (void)type;
    *(bool *)lparam = true;
    return 0;
}

static bool win_font_exists(HDC dc, const wchar_t *name) {
    LOGFONTW lf;
    memset(&lf, 0, sizeof(lf));
    lf.lfCharSet = DEFAULT_CHARSET;
    wcsncpy(lf.lfFaceName, name, LF_FACESIZE - 1);
    bool found = false;
    EnumFontFamiliesExW(dc, &lf, enum_font_cb, (LPARAM)&found, 0);
    return found;
}

static void win_init_fonts(void) {
    HDC dc = g_gfx.mem_dc ? g_gfx.mem_dc : GetDC(NULL);
    const wchar_t *ui_cands[] = {
        L"Segoe UI Variable Text", L"Segoe UI", L"DejaVu Sans", L"Tahoma", L"Arial"
    };
    const char *ui_names[] = {
        "Segoe UI Variable (Win32)", "Segoe UI (Win32)", "DejaVu Sans (Win32)", "Tahoma (Win32)", "Arial (Win32)"
    };
    wcscpy(g_gfx.ui_face, L"Segoe UI");
    snprintf(g_gfx.font_name, sizeof(g_gfx.font_name), "Segoe UI (Win32)");
    for (size_t i = 0; i < sizeof(ui_cands)/sizeof(ui_cands[0]); i++) {
        if (win_font_exists(dc, ui_cands[i])) {
            wcscpy(g_gfx.ui_face, ui_cands[i]);
            snprintf(g_gfx.font_name, sizeof(g_gfx.font_name), "%s", ui_names[i]);
            break;
        }
    }

    const wchar_t *mono_cands[] = {
        L"Cascadia Code", L"Consolas", L"DejaVu Sans Mono", L"Liberation Mono", L"Courier New"
    };
    const char *mono_names[] = {
        "Cascadia Code (Win32)", "Consolas (Win32)", "DejaVu Sans Mono (Win32)", "Liberation Mono (Win32)", "Courier New (Win32)"
    };
    wcscpy(g_gfx.mono_face, L"Consolas");
    snprintf(g_gfx.mono_font_name, sizeof(g_gfx.mono_font_name), "Consolas (Win32)");
    for (size_t i = 0; i < sizeof(mono_cands)/sizeof(mono_cands[0]); i++) {
        if (win_font_exists(dc, mono_cands[i])) {
            wcscpy(g_gfx.mono_face, mono_cands[i]);
            snprintf(g_gfx.mono_font_name, sizeof(g_gfx.mono_font_name), "%s", mono_names[i]);
            break;
        }
    }
    if (!g_gfx.mem_dc && dc) ReleaseDC(NULL, dc);
}

static HFONT win_get_font(int64_t px_size, bool bold, bool mono) {
    int px = (int)px_size;
    if (px < 9) px = 9;
    if (px > 64) px = 64;
    for (int i = 0; i < QGFX_FONT_SLOTS; i++) {
        if (g_gfx.fonts[i].used && g_gfx.fonts[i].px == px &&
            g_gfx.fonts[i].bold == bold && g_gfx.fonts[i].mono == mono) {
            return g_gfx.fonts[i].hfont;
        }
    }
    for (int i = 0; i < QGFX_FONT_SLOTS; i++) {
        if (!g_gfx.fonts[i].used) {
            HFONT hf = CreateFontW(-px, 0, 0, 0, bold ? FW_SEMIBOLD : FW_NORMAL,
                                   FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                   OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                                   mono ? (FIXED_PITCH | FF_MODERN) : (VARIABLE_PITCH | FF_SWISS),
                                   mono ? g_gfx.mono_face : g_gfx.ui_face);
            g_gfx.fonts[i].used = true;
            g_gfx.fonts[i].px = px;
            g_gfx.fonts[i].bold = bold;
            g_gfx.fonts[i].mono = mono;
            g_gfx.fonts[i].hfont = hf;
            return hf;
        }
    }
    return g_gfx.fonts[0].hfont;
}

static void win_draw_text_impl(int64_t x, int64_t y, QudsString text, int64_t rgb, int64_t px_size, bool bold, bool mono) {
    if (!g_gfx.mem_dc) return;
    const char *s = quds_str_data(&text);
    size_t len = (size_t)quds_str_len(text);
    if (!s || len == 0) return;

    WCHAR wbuf[1024];
    int wn = shape_and_bidi_utf16(s, len, wbuf, 1024);
    if (wn <= 0) return;

    HFONT hf = win_get_font(px_size, bold, mono);
    HGDIOBJ old = SelectObject(g_gfx.mem_dc, hf);
    SetBkMode(g_gfx.mem_dc, TRANSPARENT);
    COLORREF cr = RGB((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF);
    SetTextColor(g_gfx.mem_dc, cr);

    RECT clip_rc = { g_gfx.clip_x0, g_gfx.clip_y0, g_gfx.clip_x1, g_gfx.clip_y1 };
    ExtTextOutW(g_gfx.mem_dc, (int)x, (int)y, ETO_CLIPPED | ETO_IGNORELANGUAGE, &clip_rc, wbuf, (UINT)wn, NULL);
    GdiFlush();
    SelectObject(g_gfx.mem_dc, old);
}

static int64_t win_measure_text_impl(QudsString text, int64_t px_size, bool mono) {
    if (!g_gfx.mem_dc) return 0;
    const char *s = quds_str_data(&text);
    size_t len = (size_t)quds_str_len(text);
    if (!s || len == 0) return 0;
    WCHAR wbuf[1024];
    int wn = shape_and_bidi_utf16(s, len, wbuf, 1024);
    if (wn <= 0) return 0;
    HFONT hf = win_get_font(px_size, false, mono);
    HGDIOBJ old = SelectObject(g_gfx.mem_dc, hf);
    SIZE sz = {0, 0};
    GetTextExtentPoint32W(g_gfx.mem_dc, wbuf, wn, &sz);
    SelectObject(g_gfx.mem_dc, old);
    return (int64_t)sz.cx;
}

void qgfx_text_px(int64_t x, int64_t y, QudsString text, int64_t rgb, int64_t px_size) {
    win_draw_text_impl(x, y, text, rgb, px_size, false, false);
}
void qgfx_text_bold_px(int64_t x, int64_t y, QudsString text, int64_t rgb, int64_t px_size) {
    win_draw_text_impl(x, y, text, rgb, px_size, true, false);
}
int64_t qgfx_text_width_px(QudsString text, int64_t px_size) {
    return win_measure_text_impl(text, px_size, false);
}
void qgfx_code_text_px(int64_t x, int64_t y, QudsString text, int64_t rgb, int64_t px_size) {
    win_draw_text_impl(x, y, text, rgb, px_size, false, true);
}
void qgfx_code_text_bold_px(int64_t x, int64_t y, QudsString text, int64_t rgb, int64_t px_size) {
    win_draw_text_impl(x, y, text, rgb, px_size, true, true);
}
int64_t qgfx_code_text_width_px(QudsString text, int64_t px_size) {
    return win_measure_text_impl(text, px_size, true);
}

/* =========================================================================
 * Win32 DIB Section, Window Proc, DWM Dark Mode & Clipboard
 * ========================================================================= */
static void win_resize_dib(int new_w, int new_h) {
    if (new_w < 320) new_w = 320;
    if (new_h < 240) new_h = 240;
    if (new_w == g_gfx.width && new_h == g_gfx.height && g_gfx.dib_bmp) return;
    if (g_gfx.mem_dc && g_gfx.old_bmp) {
        SelectObject(g_gfx.mem_dc, g_gfx.old_bmp);
        g_gfx.old_bmp = NULL;
    }
    if (g_gfx.dib_bmp) { DeleteObject(g_gfx.dib_bmp); g_gfx.dib_bmp = NULL; }
    g_gfx.width = new_w;
    g_gfx.height = new_h;
    memset(&g_gfx.bmi, 0, sizeof(g_gfx.bmi));
    g_gfx.bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    g_gfx.bmi.bmiHeader.biWidth = new_w;
    g_gfx.bmi.bmiHeader.biHeight = -new_h;
    g_gfx.bmi.bmiHeader.biPlanes = 1;
    g_gfx.bmi.bmiHeader.biBitCount = 32;
    g_gfx.bmi.bmiHeader.biCompression = BI_RGB;
    void *bits = NULL;
    g_gfx.dib_bmp = CreateDIBSection(g_gfx.mem_dc, &g_gfx.bmi, DIB_RGB_COLORS, &bits, NULL, 0);
    g_gfx.pixels = (uint32_t *)bits;
    if (g_gfx.dib_bmp) g_gfx.old_bmp = (HBITMAP)SelectObject(g_gfx.mem_dc, g_gfx.dib_bmp);
    qgfx_clip_reset();
}

static int map_vk_to_down_idx(WPARAM vk) {
    if (vk >= 'A' && vk <= 'Z') return (int)(vk - 'A' + 'a');
    if (vk >= '0' && vk <= '9') return (int)vk;
    if (vk == VK_SPACE) return ' ';
    if (vk == VK_UP) return 256;
    if (vk == VK_DOWN) return 257;
    if (vk == VK_LEFT) return 258;
    if (vk == VK_RIGHT) return 259;
    return -1;
}

static LRESULT CALLBACK qgfx_wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CLOSE:
        case WM_DESTROY:
            g_gfx.running = false;
            return 0;
        case WM_SIZE:
            if (LOWORD(lp) > 0 && HIWORD(lp) > 0) {
                win_resize_dib(LOWORD(lp), HIWORD(lp));
                g_gfx.had_input_event = true;
            }
            return 0;
        case WM_MOUSEMOVE:
            g_gfx.mouse_x = GET_X_LPARAM(lp);
            g_gfx.mouse_y = GET_Y_LPARAM(lp);
            return 0;
        case WM_LBUTTONDOWN: {
            g_gfx.mouse_x = GET_X_LPARAM(lp);
            g_gfx.mouse_y = GET_Y_LPARAM(lp);
            g_gfx.mouse_down = true;
            g_gfx.mouse_clicked = true;
            int64_t t = (int64_t)GetTickCount64();
            if (t - g_gfx.last_click_ms < 360 &&
                abs(g_gfx.mouse_x - g_gfx.last_click_x) < 8 &&
                abs(g_gfx.mouse_y - g_gfx.last_click_y) < 8) {
                g_gfx.mouse_dbl_clicked = true;
            }
            g_gfx.last_click_ms = t;
            g_gfx.last_click_x = g_gfx.mouse_x;
            g_gfx.last_click_y = g_gfx.mouse_y;
            g_gfx.had_input_event = true;
            return 0;
        }
        case WM_LBUTTONUP:
            g_gfx.mouse_down = false;
            return 0;
        case WM_RBUTTONDOWN:
            g_gfx.mouse_rdown = true;
            g_gfx.mouse_rclicked = true;
            g_gfx.had_input_event = true;
            return 0;
        case WM_RBUTTONUP:
            g_gfx.mouse_rdown = false;
            return 0;
        case WM_MOUSEWHEEL:
            g_gfx.wheel_delta += (GET_WHEEL_DELTA_WPARAM(wp) / 120) * 3;
            g_gfx.had_input_event = true;
            return 0;
        case WM_KEYUP: {
            int idx = map_vk_to_down_idx(wp);
            if (idx >= 0 && idx < 1024) g_gfx.keys_down[idx] = false;
            return 0;
        }
        case WM_KEYDOWN: {
            g_gfx.mod_ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
            g_gfx.mod_shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
            int idx = map_vk_to_down_idx(wp);
            if (idx >= 0 && idx < 1024) g_gfx.keys_down[idx] = true;
            if (g_gfx.mod_ctrl) {
                if (wp == 'A') push_key(2097);
                else if (wp == 'C') push_key(2099);
                else if (wp == 'F') push_key(2102);
                else if (wp == 'G') push_key(2103);
                else if (wp == 'N') push_key(2110);
                else if (wp == 'O') push_key(2111);
                else if (wp == 'S') push_key(2115);
                else if (wp == 'T') push_key(2116);
                else if (wp == 'V') push_key(2118);
                else if (wp == 'W') push_key(2119);
                else if (wp == 'X') push_key(2120);
                else if (wp == 'Y') push_key(2121);
                else if (wp == 'Z') push_key(2122);
                else if (wp == VK_OEM_PLUS || wp == VK_ADD) push_key(2130);
                else if (wp == VK_OEM_MINUS || wp == VK_SUBTRACT) push_key(2131);
            } else {
                if (wp == VK_BACK) push_key(8);
                else if (wp == VK_TAB) push_key(9);
                else if (wp == VK_RETURN) push_key(13);
                else if (wp == VK_ESCAPE) push_key(27);
                else if (wp == VK_UP) push_key(1001);
                else if (wp == VK_DOWN) push_key(1002);
                else if (wp == VK_PRIOR) push_key(1003);
                else if (wp == VK_NEXT) push_key(1004);
                else if (wp == VK_LEFT) push_key(1005);
                else if (wp == VK_RIGHT) push_key(1006);
                else if (wp == VK_HOME) push_key(1007);
                else if (wp == VK_END) push_key(1008);
                else if (wp == VK_F2) push_key(1010);
                else if (wp == VK_F5) push_key(1011);
                else if (wp == VK_DELETE) push_key(1012);
            }
            return 0;
        }
        case WM_CHAR: {
            if (!g_gfx.mod_ctrl && wp >= 32) {
                WCHAR wc = (WCHAR)wp;
                char u8[8] = {0};
                int n = WideCharToMultiByte(CP_UTF8, 0, &wc, 1, u8, (int)sizeof(u8) - 1, NULL, NULL);
                if (n > 0) {
                    push_text_utf8(u8, (size_t)n);
                    if (n == 1) push_key((unsigned char)u8[0]);
                }
            }
            return 0;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(hwnd, &ps);
            if (g_gfx.mem_dc && g_gfx.dib_bmp) {
                BitBlt(dc, 0, 0, g_gfx.width, g_gfx.height, g_gfx.mem_dc, 0, 0, SRCCOPY);
            }
            EndPaint(hwnd, &ps);
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

bool qgfx_init(QudsString title, int64_t width, int64_t height) {
    memset(&g_gfx, 0, sizeof(g_gfx));
    QueryPerformanceFrequency(&g_gfx.qpc_freq);
    SetProcessDPIAware();

    int w = (int)(width > 0 ? width : 1120);
    int h = (int)(height > 0 ? height : 720);

    HINSTANCE hinst = GetModuleHandleW(NULL);
    WNDCLASSEXW wc;
    memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = qgfx_wndproc;
    wc.hInstance = hinst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = L"QudsGfxWindowsClass";
    RegisterClassExW(&wc);

    RECT rc = {0, 0, w, h};
    DWORD style = WS_OVERLAPPEDWINDOW;
    AdjustWindowRect(&rc, style, FALSE);

    WCHAR wtitle[256] = L"Quds App";
    const char *ts = quds_str_data(&title);
    int tlen = (int)quds_str_len(title);
    if (ts && tlen > 0) {
        int wn = MultiByteToWideChar(CP_UTF8, 0, ts, tlen, wtitle, 255);
        wtitle[wn] = 0;
    }

    g_gfx.hwnd = CreateWindowExW(0, L"QudsGfxWindowsClass", wtitle, style,
                                 CW_USEDEFAULT, CW_USEDEFAULT,
                                 rc.right - rc.left, rc.bottom - rc.top,
                                 NULL, NULL, hinst, NULL);
    if (!g_gfx.hwnd) return false;

    BOOL dark = TRUE;
    DwmSetWindowAttribute(g_gfx.hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));

    g_gfx.hdc = GetDC(g_gfx.hwnd);
    g_gfx.mem_dc = CreateCompatibleDC(g_gfx.hdc);
    win_resize_dib(w, h);
    win_init_fonts();

    ShowWindow(g_gfx.hwnd, SW_SHOW);
    UpdateWindow(g_gfx.hwnd);
    g_gfx.running = true;
    return true;
}

void qgfx_set_title(QudsString title) {
    if (!g_gfx.hwnd) return;
    WCHAR wtitle[256] = {0};
    const char *ts = quds_str_data(&title);
    int tlen = (int)quds_str_len(title);
    if (ts && tlen > 0) {
        int wn = MultiByteToWideChar(CP_UTF8, 0, ts, tlen, wtitle, 255);
        wtitle[wn] = 0;
    }
    SetWindowTextW(g_gfx.hwnd, wtitle);
}

void qgfx_set_window_dark(bool dark) {
    if (!g_gfx.hwnd) return;
    BOOL d = dark ? TRUE : FALSE;
    DwmSetWindowAttribute(g_gfx.hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &d, sizeof(d));
}

void qgfx_shutdown(void) {
    for (int i = 0; i < QGFX_FONT_SLOTS; i++) {
        if (g_gfx.fonts[i].used && g_gfx.fonts[i].hfont) DeleteObject(g_gfx.fonts[i].hfont);
    }
    if (g_gfx.mem_dc && g_gfx.old_bmp) SelectObject(g_gfx.mem_dc, g_gfx.old_bmp);
    if (g_gfx.dib_bmp) DeleteObject(g_gfx.dib_bmp);
    if (g_gfx.mem_dc) DeleteDC(g_gfx.mem_dc);
    if (g_gfx.hwnd && g_gfx.hdc) ReleaseDC(g_gfx.hwnd, g_gfx.hdc);
    if (g_gfx.hwnd) DestroyWindow(g_gfx.hwnd);
    memset(&g_gfx, 0, sizeof(g_gfx));
}

bool qgfx_is_running(void) { return g_gfx.running; }

void qgfx_poll_events(void) {
    g_gfx.mouse_clicked = false;
    g_gfx.mouse_dbl_clicked = false;
    g_gfx.mouse_rclicked = false;
    g_gfx.wheel_delta = 0;
    g_gfx.had_input_event = false;
    MSG msg;
    while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) g_gfx.running = false;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
}

void qgfx_present(void) {
    if (!g_gfx.hdc || !g_gfx.mem_dc) return;
    GdiFlush();
    BitBlt(g_gfx.hdc, 0, 0, g_gfx.width, g_gfx.height, g_gfx.mem_dc, 0, 0, SRCCOPY);
}

void qgfx_sleep_ms(int64_t ms) {
    if (ms > 0) Sleep((DWORD)ms);
}

bool qgfx_save_bmp(QudsString path) {
    if (!g_gfx.pixels || g_gfx.width <= 0 || g_gfx.height <= 0) return false;
    GdiFlush();
    const char *p = quds_str_data(&path);
    FILE *fp = fopen(p, "wb");
    if (!fp) return false;
    uint32_t w = (uint32_t)g_gfx.width, h = (uint32_t)g_gfx.height;
    uint32_t row_bytes = w * 3;
    uint32_t pad = (4 - (row_bytes % 4)) % 4;
    uint32_t img_size = (row_bytes + pad) * h;
    uint32_t file_size = 54 + img_size;
    uint8_t hdr[54] = {0};
    hdr[0] = 'B'; hdr[1] = 'M';
    hdr[2] = (uint8_t)(file_size); hdr[3] = (uint8_t)(file_size >> 8);
    hdr[4] = (uint8_t)(file_size >> 16); hdr[5] = (uint8_t)(file_size >> 24);
    hdr[10] = 54; hdr[14] = 40;
    hdr[18] = (uint8_t)w; hdr[19] = (uint8_t)(w >> 8); hdr[20] = (uint8_t)(w >> 16); hdr[21] = (uint8_t)(w >> 24);
    hdr[22] = (uint8_t)h; hdr[23] = (uint8_t)(h >> 8); hdr[24] = (uint8_t)(h >> 16); hdr[25] = (uint8_t)(h >> 24);
    hdr[26] = 1; hdr[28] = 24;
    hdr[34] = (uint8_t)img_size; hdr[35] = (uint8_t)(img_size >> 8);
    hdr[36] = (uint8_t)(img_size >> 16); hdr[37] = (uint8_t)(img_size >> 24);
    fwrite(hdr, 1, 54, fp);
    uint8_t *line = (uint8_t *)malloc(row_bytes + pad);
    if (!line) { fclose(fp); return false; }
    for (int y = (int)h - 1; y >= 0; y--) {
        const uint32_t *src = g_gfx.pixels + (size_t)y * w;
        for (uint32_t x = 0; x < w; x++) {
            uint32_t c = src[x];
            line[x * 3 + 0] = (uint8_t)(c & 0xFFu);
            line[x * 3 + 1] = (uint8_t)((c >> 8) & 0xFFu);
            line[x * 3 + 2] = (uint8_t)((c >> 16) & 0xFFu);
        }
        for (uint32_t k = 0; k < pad; k++) line[row_bytes + k] = 0;
        fwrite(line, 1, row_bytes + pad, fp);
    }
    free(line);
    fclose(fp);
    return true;
}

QudsString qgfx_clipboard_get(void) {
    if (!OpenClipboard(g_gfx.hwnd)) return quds_str_lit("", 0);
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    QudsString res = quds_str_lit("", 0);
    if (h) {
        const WCHAR *ws = (const WCHAR *)GlobalLock(h);
        if (ws) {
            int n = WideCharToMultiByte(CP_UTF8, 0, ws, -1, NULL, 0, NULL, NULL);
            if (n > 1) {
                char *buf = (char *)malloc((size_t)n);
                if (buf) {
                    WideCharToMultiByte(CP_UTF8, 0, ws, -1, buf, n, NULL, NULL);
                    res = quds_str_from_utf8(buf, (int64_t)(n - 1));
                    free(buf);
                }
            }
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
    return res;
}

bool qgfx_clipboard_set(QudsString text) {
    if (!OpenClipboard(g_gfx.hwnd)) return false;
    EmptyClipboard();
    const char *s = quds_str_data(&text);
    int len = (int)quds_str_len(text);
    int wn = MultiByteToWideChar(CP_UTF8, 0, s, len, NULL, 0);
    HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, (size_t)(wn + 1) * sizeof(WCHAR));
    if (hg) {
        WCHAR *dst = (WCHAR *)GlobalLock(hg);
        if (dst) {
            if (wn > 0) MultiByteToWideChar(CP_UTF8, 0, s, len, dst, wn);
            dst[wn] = 0;
            GlobalUnlock(hg);
        }
        SetClipboardData(CF_UNICODETEXT, hg);
    }
    CloseClipboard();
    return hg != NULL;
}

int64_t qgfx_time_us(void) {
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    if (g_gfx.qpc_freq.QuadPart <= 0) return 0;
    return (int64_t)((now.QuadPart * 1000000LL) / g_gfx.qpc_freq.QuadPart);
}

int64_t  qgfx_width(void)  { return g_gfx.width; }
int64_t  qgfx_height(void) { return g_gfx.height; }
int64_t  qgfx_mouse_x(void) { return g_gfx.mouse_x; }
int64_t  qgfx_mouse_y(void) { return g_gfx.mouse_y; }
bool     qgfx_mouse_down(void) { return g_gfx.mouse_down; }
bool     qgfx_mouse_clicked(void) { return g_gfx.mouse_clicked; }
bool     qgfx_mouse_double_clicked(void) { return g_gfx.mouse_dbl_clicked; }
bool     qgfx_mouse_right_clicked(void) { return g_gfx.mouse_rclicked; }
int64_t  qgfx_wheel_delta(void) { return g_gfx.wheel_delta; }
bool     qgfx_key_ctrl(void) { return g_gfx.mod_ctrl; }
bool     qgfx_key_shift(void) { return g_gfx.mod_shift; }
bool     qgfx_has_input_event(void) { return g_gfx.had_input_event; }
uint32_t *qgfx_framebuffer(void) { return g_gfx.pixels; }

bool qgfx_key_down(int64_t code) {
    if (code >= 'A' && code <= 'Z') code = code - 'A' + 'a';
    if (code == 1001) code = 256;
    else if (code == 1002) code = 257;
    else if (code == 1005) code = 258;
    else if (code == 1006) code = 259;
    if (code < 0 || code >= 1024) return false;
    return g_gfx.keys_down[code];
}

int64_t qgfx_poll_key(void) {
    if (g_gfx.key_head == g_gfx.key_tail) return 0;
    int64_t k = g_gfx.key_q[g_gfx.key_head];
    g_gfx.key_head = (g_gfx.key_head + 1) % QGFX_KEY_Q_SIZE;
    return k;
}

QudsString qgfx_poll_text(void) {
    if (g_gfx.text_head == g_gfx.text_tail) return quds_str_lit("", 0);
    const char *s = g_gfx.text_q[g_gfx.text_head];
    g_gfx.text_head = (g_gfx.text_head + 1) % QGFX_TEXT_Q_SIZE;
    return quds_str_from_utf8(s, (int64_t)strlen(s));
}

QudsString qgfx_platform_name(void) {
    const char *s = "Windows (Win32 + DWM + GDI)";
    return quds_str_lit(s, (int64_t)strlen(s));
}

QudsString qgfx_style_name(void) {
    const char *s = "Windows 11 Fluent";
    return quds_str_lit(s, (int64_t)strlen(s));
}

QudsString qgfx_font_name(void) {
    return quds_str_from_utf8(g_gfx.font_name, (int64_t)strlen(g_gfx.font_name));
}

QudsString qgfx_mono_font_name(void) {
    return quds_str_from_utf8(g_gfx.mono_font_name, (int64_t)strlen(g_gfx.mono_font_name));
}

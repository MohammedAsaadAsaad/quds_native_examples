#ifndef QUDS_GFX_WINDOWS_H
#define QUDS_GFX_WINDOWS_H

#include "quds_rt.h"
#include <stdbool.h>
#include <stdint.h>

/* Window lifecycle, event loop & OS integration (Windows Win32 + DWM + GDI TrueType) */
bool     qgfx_init(QudsString title, int64_t width, int64_t height);
void     qgfx_shutdown(void);
bool     qgfx_is_running(void);
void     qgfx_poll_events(void);
void     qgfx_present(void);
void     qgfx_sleep_ms(int64_t ms);
bool     qgfx_save_bmp(QudsString path);
void     qgfx_set_title(QudsString title);
void     qgfx_set_window_dark(bool dark);

/* Dimensions, pointer, keyboard & clipboard */
int64_t    qgfx_width(void);
int64_t    qgfx_height(void);
int64_t    qgfx_mouse_x(void);
int64_t    qgfx_mouse_y(void);
bool       qgfx_mouse_down(void);
bool       qgfx_mouse_clicked(void);
bool       qgfx_mouse_double_clicked(void);
bool       qgfx_mouse_right_clicked(void);
int64_t    qgfx_wheel_delta(void);
int64_t    qgfx_poll_key(void);
QudsString qgfx_poll_text(void);
bool       qgfx_key_ctrl(void);
bool       qgfx_key_shift(void);
bool       qgfx_key_down(int64_t code);
bool       qgfx_has_input_event(void);

QudsString qgfx_clipboard_get(void);
bool       qgfx_clipboard_set(QudsString text);

QudsString qgfx_platform_name(void);
QudsString qgfx_style_name(void);
QudsString qgfx_font_name(void);
QudsString qgfx_mono_font_name(void);

uint32_t  *qgfx_framebuffer(void);
int64_t    qgfx_time_us(void);

/* Anti-aliased vector & compositing primitives */
void qgfx_clear(int64_t rgb);
void qgfx_px(int64_t x, int64_t y, int64_t rgb);
void qgfx_rect(int64_t x, int64_t y, int64_t w, int64_t h, int64_t rgb);
void qgfx_rect_a(int64_t x, int64_t y, int64_t w, int64_t h, int64_t rgb, int64_t alpha);
void qgfx_rect_outline(int64_t x, int64_t y, int64_t w, int64_t h, int64_t rgb);
void qgfx_grad_v(int64_t x, int64_t y, int64_t w, int64_t h, int64_t top_rgb, int64_t bot_rgb);
void qgfx_grad_h(int64_t x, int64_t y, int64_t w, int64_t h, int64_t left_rgb, int64_t right_rgb);
void qgfx_rrect(int64_t x, int64_t y, int64_t w, int64_t h, int64_t r, int64_t rgb);
void qgfx_rrect_a(int64_t x, int64_t y, int64_t w, int64_t h, int64_t r, int64_t rgb, int64_t alpha);
void qgfx_rrect_grad_v(int64_t x, int64_t y, int64_t w, int64_t h, int64_t r, int64_t top_rgb, int64_t bot_rgb);
void qgfx_rrect_outline(int64_t x, int64_t y, int64_t w, int64_t h, int64_t r, int64_t rgb);
void qgfx_shadow_rrect(int64_t x, int64_t y, int64_t w, int64_t h, int64_t r, int64_t spread, int64_t alpha);
void qgfx_line(int64_t x0, int64_t y0, int64_t x1, int64_t y1, int64_t rgb, int64_t thickness);
void qgfx_line_a(int64_t x0, int64_t y0, int64_t x1, int64_t y1, int64_t rgb, int64_t thickness, int64_t alpha);
void qgfx_circle(int64_t cx, int64_t cy, int64_t r, int64_t rgb);
void qgfx_circle_a(int64_t cx, int64_t cy, int64_t r, int64_t rgb, int64_t alpha);
void qgfx_ring_a(int64_t cx, int64_t cy, int64_t r, int64_t thickness, int64_t rgb, int64_t alpha);
void qgfx_area_column(int64_t x, int64_t y_top, int64_t y_bot, int64_t rgb, int64_t top_alpha, int64_t bot_alpha);
void qgfx_clip_set(int64_t x, int64_t y, int64_t w, int64_t h);
void qgfx_clip_reset(void);

/* Host TrueType Typography (exact pixel height, UI & Monospace, Arabic shaping + BiDi) */
void    qgfx_text_px(int64_t x, int64_t y, QudsString text, int64_t rgb, int64_t px_size);
void    qgfx_text_bold_px(int64_t x, int64_t y, QudsString text, int64_t rgb, int64_t px_size);
int64_t qgfx_text_width_px(QudsString text, int64_t px_size);
void    qgfx_code_text_px(int64_t x, int64_t y, QudsString text, int64_t rgb, int64_t px_size);
void    qgfx_code_text_bold_px(int64_t x, int64_t y, QudsString text, int64_t rgb, int64_t px_size);
int64_t qgfx_code_text_width_px(QudsString text, int64_t px_size);

#endif /* QUDS_GFX_WINDOWS_H */

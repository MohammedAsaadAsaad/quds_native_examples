#ifndef QUDS_UI_PLATFORM_H
#define QUDS_UI_PLATFORM_H

#include <stdbool.h>
#include <stdint.h>
#include "quds_rt.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Window, Input & Framebuffer Lifecycle */
bool       qui_init(QudsString title, int64_t width, int64_t height);
void       qui_shutdown(void);
bool       qui_is_running(void);
void       qui_poll_events(void);
void       qui_present(void);
void       qui_sleep_ms(int64_t ms);
bool       qui_save_bmp(QudsString path);
void       qui_set_title(QudsString title);

int64_t    qui_width(void);
int64_t    qui_height(void);
int64_t    qui_mouse_x(void);
int64_t    qui_mouse_y(void);
bool       qui_mouse_down(void);
bool       qui_mouse_clicked(void);
bool       qui_mouse_double_clicked(void);
bool       qui_mouse_right_clicked(void);
int64_t    qui_wheel_delta(void);
int64_t    qui_poll_key(void);
QudsString qui_poll_text(void);
bool       qui_key_ctrl(void);
bool       qui_key_shift(void);
bool       qui_has_input_event(void);
QudsString qui_platform_name(void);
QudsString qui_font_name(void);
QudsString qui_mono_font_name(void);

/* OS Clipboard (UTF-8) */
QudsString qui_clipboard_get(void);
bool       qui_clipboard_set(QudsString text);

/* 2D Surface Primitives (RGB32 Software Canvas) */
void qui_clear(int64_t rgb);
void qui_px(int64_t x, int64_t y, int64_t rgb);
void qui_rect(int64_t x, int64_t y, int64_t w, int64_t h, int64_t rgb);
void qui_rect_a(int64_t x, int64_t y, int64_t w, int64_t h, int64_t rgb, int64_t alpha);
void qui_rect_outline(int64_t x, int64_t y, int64_t w, int64_t h, int64_t rgb);
void qui_rrect(int64_t x, int64_t y, int64_t w, int64_t h, int64_t r, int64_t rgb);
void qui_rrect_a(int64_t x, int64_t y, int64_t w, int64_t h, int64_t r, int64_t rgb, int64_t alpha);
void qui_rrect_outline(int64_t x, int64_t y, int64_t w, int64_t h, int64_t r, int64_t rgb);
void qui_line(int64_t x0, int64_t y0, int64_t x1, int64_t y1, int64_t rgb, int64_t thickness);
void qui_circle_a(int64_t cx, int64_t cy, int64_t r, int64_t rgb, int64_t alpha);
void qui_clip_set(int64_t x, int64_t y, int64_t w, int64_t h);
void qui_clip_reset(void);

/* Host OS TrueType Text Renderer (UI Sans + Code Monospace, UTF-8 + Arabic Shaper + BiDi) */
void    qui_text(int64_t x, int64_t y, QudsString text, int64_t rgb, int64_t scale);
void    qui_text_bold(int64_t x, int64_t y, QudsString text, int64_t rgb, int64_t scale);
int64_t qui_text_width(QudsString text, int64_t scale);

void    qui_code_text(int64_t x, int64_t y, QudsString text, int64_t rgb, int64_t scale);
void    qui_code_text_bold(int64_t x, int64_t y, QudsString text, int64_t rgb, int64_t scale);
int64_t qui_code_text_width(QudsString text, int64_t scale);

/* Low-level real-time surface & game timing hooks */
uint32_t *qui_framebuffer(void);
bool      qui_key_down(int64_t code);
int64_t   qui_time_us(void);

#ifdef __cplusplus
}
#endif

#endif /* QUDS_UI_PLATFORM_H */

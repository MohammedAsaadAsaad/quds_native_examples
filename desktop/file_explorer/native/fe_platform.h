#ifndef QUDS_FE_PLATFORM_H
#define QUDS_FE_PLATFORM_H

#include <stdbool.h>
#include <stdint.h>
#include "quds_rt.h"

#ifdef __cplusplus
extern "C" {
#endif

/* =========================================================================
 * Window, Input & Framebuffer Lifecycle
 * ========================================================================= */
bool fe_init(QudsString title, int64_t width, int64_t height);
void fe_shutdown(void);
bool fe_is_running(void);
void fe_poll_events(void);
void fe_present(void);
void fe_sleep_ms(int64_t ms);
void fe_mark_first_frame(void);
bool fe_save_bmp(QudsString path);

int64_t    fe_width(void);
int64_t    fe_height(void);
int64_t    fe_mouse_x(void);
int64_t    fe_mouse_y(void);
bool       fe_mouse_down(void);
bool       fe_mouse_clicked(void);
bool       fe_mouse_double_clicked(void);
bool       fe_mouse_right_clicked(void);
int64_t    fe_wheel_delta(void);
int64_t    fe_poll_key(void);
bool       fe_has_input_event(void);
QudsString fe_platform_name(void);
QudsString fe_path_sep(void);
QudsString fe_font_name(void);

/* =========================================================================
 * Fast 2D Surface Primitives (RGB32 Software Canvas)
 * ========================================================================= */
void fe_clear(int64_t rgb);
void fe_px(int64_t x, int64_t y, int64_t rgb);
void fe_rect(int64_t x, int64_t y, int64_t w, int64_t h, int64_t rgb);
void fe_rect_a(int64_t x, int64_t y, int64_t w, int64_t h, int64_t rgb, int64_t alpha);
void fe_rect_outline(int64_t x, int64_t y, int64_t w, int64_t h, int64_t rgb);
void fe_rrect(int64_t x, int64_t y, int64_t w, int64_t h, int64_t r, int64_t rgb);
void fe_rrect_a(int64_t x, int64_t y, int64_t w, int64_t h, int64_t r, int64_t rgb, int64_t alpha);
void fe_rrect_outline(int64_t x, int64_t y, int64_t w, int64_t h, int64_t r, int64_t rgb);
void fe_line(int64_t x0, int64_t y0, int64_t x1, int64_t y1, int64_t rgb, int64_t thickness);
void fe_circle_a(int64_t cx, int64_t cy, int64_t r, int64_t rgb, int64_t alpha);
void fe_clip_set(int64_t x, int64_t y, int64_t w, int64_t h);
void fe_clip_reset(void);

/* Crisp bitmap text renderer (full ASCII 32..126, regular & bold) */
void    fe_text(int64_t x, int64_t y, QudsString text, int64_t rgb, int64_t scale);
void    fe_text_bold(int64_t x, int64_t y, QudsString text, int64_t rgb, int64_t scale);
int64_t fe_text_width(QudsString text, int64_t scale);

/* =========================================================================
 * Real Cross-Platform Filesystem, Quick Access & Drives API
 * ========================================================================= */
QudsString fe_home_dir(void);
QudsString fe_default_dir(void);

/* Quick Access pinned locations */
void       fe_refresh_quick_access(void);
int64_t    fe_qa_count(void);
QudsString fe_qa_name(int64_t i);
QudsString fe_qa_path(int64_t i);
int64_t    fe_qa_kind(int64_t i); /* 0=Home, 1=Desktop, 2=Documents, 3=Downloads, 4=Pictures, 5=Projects */

/* Storage Volumes / Drives */
void       fe_refresh_drives(void);
int64_t    fe_drive_count(void);
QudsString fe_drive_name(int64_t i);
QudsString fe_drive_path(int64_t i);
QudsString fe_drive_fs(int64_t i);
int64_t    fe_drive_total_mb(int64_t i);
int64_t    fe_drive_free_mb(int64_t i);
int64_t    fe_drive_kind(int64_t i); /* 0=Fixed, 1=Removable, 2=Network */

/* Directory Listing */
bool       fe_list_dir(QudsString path, bool show_hidden);
int64_t    fe_entry_count(void);
QudsString fe_entry_name(int64_t i);
QudsString fe_entry_path(int64_t i);
QudsString fe_entry_ext(int64_t i);
bool       fe_entry_is_dir(int64_t i);
bool       fe_entry_is_hidden(int64_t i);
int64_t    fe_entry_size(int64_t i);
int64_t    fe_entry_mtime_sec(int64_t i);
QudsString fe_entry_mtime_str(int64_t i);
QudsString fe_entry_perms_str(int64_t i);

/* Path Utilities & File Operations */
QudsString fe_parent_path(QudsString path);
QudsString fe_join_path(QudsString dir, QudsString name);
bool       fe_path_exists(QudsString path);
bool       fe_path_is_dir(QudsString path);
bool       fe_mkdir(QudsString path);
bool       fe_rename_item(QudsString old_path, QudsString new_path);
bool       fe_delete_item(QudsString path);
bool       fe_copy_item(QudsString src_path, QudsString dst_path);
bool       fe_move_item(QudsString src_path, QudsString dst_path);
bool       fe_open_item(QudsString path);

/* Preview & Folder Summary */
QudsString fe_read_preview(QudsString path, int64_t max_bytes);
int64_t    fe_dir_child_count(QudsString path);

/* =========================================================================
 * Self Performance & Footprint Telemetry (RAM / CPU / Startup)
 * ========================================================================= */
void    fe_refresh_self_metrics(void);
int64_t fe_self_pid(void);
int64_t fe_self_rss_kb(void);
int64_t fe_self_hwm_kb(void);
int64_t fe_self_cpu_tenths(void);
int64_t fe_startup_ms(void);
int64_t fe_app_uptime_ms(void);

#ifdef __cplusplus
}
#endif

#endif /* QUDS_FE_PLATFORM_H */

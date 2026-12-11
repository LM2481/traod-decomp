#ifndef VIEWER_UI_H
#define VIEWER_UI_H

#include <SDL2/SDL.h>
#include <OpenGL/gl.h>
#include <stdint.h>

typedef struct {
    /* Visibility & layout */
    int hud_visible;
    int drawer_open;

    /* Interactive viewer settings */
    int use_lighting;
    int use_fog;
    int rain_enabled;
    int audio_muted;
    int show_wireframe;
    int lara_active;
    int mouse_captured;

    float fov_deg;      /* 45.0 .. 100.0 */
    float fly_speed;    /* 2.0 .. 30.0 */
    float music_vol;    /* 0.0 .. 1.0 */
    float ambience_vol; /* 0.0 .. 1.0 */

    /* One-shot action requests from UI buttons */
    int req_reset_camera;
    int req_toggle_mouse;

    /* Read-only telemetry */
    float cam_x, cam_y, cam_z;
    float yaw, pitch;
    float lara_x, lara_y, lara_z;
    int lara_on_ground;

    uint32_t tex_count;
    uint32_t batch_count;
    uint32_t tri_count;
    uint32_t light_count;
} ViewerUIState;

typedef struct {
    GLuint font_tex;
    int win_w;
    int win_h;

    /* Smoothed frame timing */
    float fps;
    float frame_ms;

    /* Pointer state (logical window coords) */
    float mouse_x;
    float mouse_y;
    int mouse_down;
    int mouse_just_pressed;
    int mouse_just_released;
    int active_slider_id;
} ViewerUI;

void ui_init(ViewerUI *ui, ViewerUIState *st);
void ui_shutdown(ViewerUI *ui);
void ui_begin_frame(ViewerUI *ui, int win_w, int win_h, float dt);
int  ui_handle_event(ViewerUI *ui, const ViewerUIState *st, const SDL_Event *ev);
void ui_render(ViewerUI *ui, ViewerUIState *st);

#endif /* VIEWER_UI_H */

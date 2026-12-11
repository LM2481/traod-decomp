#include <SDL2/SDL.h>
#include <OpenGL/gl.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "viewer_ui.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

typedef struct {
    float x, y, z;
    float nx, ny, nz;
    float u, v;
} Vertex;

typedef struct {
    uint32_t flags;
    int32_t tex_id;
} Material;

typedef struct {
    uint32_t mat_id;
    uint32_t first_index;
    uint32_t index_count;
} Batch;

typedef struct {
    float x, y, z;
    float r, g, b;
    float r_in, r_out;
} GameLight;

typedef struct {
    uint32_t tex_count;
    uint32_t mat_count;
    uint32_t batch_count;
    uint32_t vert_count;
    uint32_t idx_count;
    GLuint *gl_textures;
    uint8_t *tex_has_alpha;
    Material *materials;
    Batch *batches;
    Vertex *verts;
    uint32_t *indices;
    float *vert_colors;
    uint32_t light_count;
    GameLight *lights;
    GLuint glow_tex;
} Scene;

static int load_scene(const char *path, Scene *sc) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "Failed to open %s\n", path);
        return 0;
    }
    uint32_t hdr[6];
    if (fread(hdr, sizeof(uint32_t), 6, f) != 6 || hdr[0] != 0x53315250) {
        fprintf(stderr, "Invalid scene file %s\n", path);
        fclose(f);
        return 0;
    }
    sc->tex_count = hdr[1];
    sc->mat_count = hdr[2];
    sc->batch_count = hdr[3];
    sc->vert_count = hdr[4];
    sc->idx_count = hdr[5];

    sc->gl_textures = (GLuint *)calloc(sc->tex_count, sizeof(GLuint));
    sc->tex_has_alpha = (uint8_t *)calloc(sc->tex_count, sizeof(uint8_t));
    glGenTextures((GLsizei)sc->tex_count, sc->gl_textures);

    for (uint32_t i = 0; i < sc->tex_count; i++) {
        uint32_t thdr[3];
        if (fread(thdr, sizeof(uint32_t), 3, f) != 3) {
            fclose(f);
            return 0;
        }
        uint32_t w = thdr[0], h = thdr[1], has_alpha = thdr[2];
        sc->tex_has_alpha[i] = (uint8_t)(has_alpha ? 1 : 0);
        size_t sz = (size_t)w * (size_t)h * 4;
        uint8_t *rgba = (uint8_t *)malloc(sz);
        if (!rgba || fread(rgba, 1, sz, f) != sz) {
            free(rgba);
            fclose(f);
            return 0;
        }
        glBindTexture(GL_TEXTURE_2D, sc->gl_textures[i]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, (GLsizei)w, (GLsizei)h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
        free(rgba);
    }

    sc->materials = (Material *)malloc(sc->mat_count * sizeof(Material));
    sc->batches = (Batch *)malloc(sc->batch_count * sizeof(Batch));
    sc->verts = (Vertex *)malloc(sc->vert_count * sizeof(Vertex));
    sc->indices = (uint32_t *)malloc(sc->idx_count * sizeof(uint32_t));
    if (!sc->materials || !sc->batches || !sc->verts || !sc->indices) {
        fclose(f);
        return 0;
    }

    if (fread(sc->materials, sizeof(Material), sc->mat_count, f) != sc->mat_count ||
        fread(sc->batches, sizeof(Batch), sc->batch_count, f) != sc->batch_count ||
        fread(sc->verts, sizeof(Vertex), sc->vert_count, f) != sc->vert_count ||
        fread(sc->indices, sizeof(uint32_t), sc->idx_count, f) != sc->idx_count) {
        fclose(f);
        return 0;
    }
    fclose(f);
    return 1;
}

static void free_scene(Scene *sc) {
    if (sc->gl_textures) {
        glDeleteTextures((GLsizei)sc->tex_count, sc->gl_textures);
        free(sc->gl_textures);
    }
    free(sc->tex_has_alpha);
    if (sc->glow_tex) glDeleteTextures(1, &sc->glow_tex);
    free(sc->materials);
    free(sc->batches);
    free(sc->verts);
    free(sc->indices);
    free(sc->vert_colors);
    free(sc->lights);
}

static void bake_game_lighting(Scene *sc, const char *lights_path) {
    sc->vert_colors = (float *)malloc((size_t)sc->vert_count * 3 * sizeof(float));
    if (!sc->vert_colors) return;

    uint32_t l_cnt = 0;
    GameLight *lights = NULL;
    FILE *fl = fopen(lights_path, "rb");
    if (fl) {
        if (fread(&l_cnt, sizeof(uint32_t), 1, fl) == 1 && l_cnt > 0 && l_cnt < 4096) {
            lights = (GameLight *)malloc(l_cnt * sizeof(GameLight));
            if (!lights || fread(lights, sizeof(GameLight), l_cnt, fl) != l_cnt) {
                free(lights);
                lights = NULL;
                l_cnt = 0;
            }
        }
        fclose(fl);
    }

    const float mx = -0.35f, my = 0.85f, mz = -0.35f;
    for (uint32_t i = 0; i < sc->vert_count; i++) {
        const Vertex *v = &sc->verts[i];
        /* Keep sky dome fullbright */
        float dist2 = v->x * v->x + v->y * v->y + v->z * v->z;
        if (dist2 > 3600.0f) {
            sc->vert_colors[i * 3 + 0] = 1.0f;
            sc->vert_colors[i * 3 + 1] = 1.0f;
            sc->vert_colors[i * 3 + 2] = 1.0f;
            continue;
        }

        float moon = v->nx * mx + v->ny * my + v->nz * mz;
        if (moon < 0.0f) moon = 0.0f;
        float cr = 0.24f + 0.22f * moon;
        float cg = 0.25f + 0.23f * moon;
        float cb = 0.32f + 0.28f * moon;

        for (uint32_t li = 0; li < l_cnt; li++) {
            const GameLight *lt = &lights[li];
            float dx = lt->x - v->x;
            float dy = lt->y - v->y;
            float dz = lt->z - v->z;
            float rmax = lt->r_out * 1.75f;
            float d2 = dx * dx + dy * dy + dz * dz;
            if (d2 >= rmax * rmax) continue;

            float d = sqrtf(d2);
            float atten = 1.0f;
            if (d > lt->r_in && rmax > lt->r_in) {
                float t = (d - lt->r_in) / (rmax - lt->r_in);
                atten = (1.0f - t);
                atten = atten * atten;
            }
            float ndotl = 0.35f;
            if (d > 1e-4f) {
                float dot = (v->nx * dx + v->ny * dy + v->nz * dz) / d;
                if (dot > 0.0f) ndotl = 0.35f + 0.65f * dot;
            }
            float w = atten * ndotl * 1.15f;
            cr += lt->r * w;
            cg += lt->g * w;
            cb += lt->b * w;
        }

        if (cr > 1.25f) cr = 1.25f;
        if (cg > 1.25f) cg = 1.25f;
        if (cb > 1.25f) cb = 1.25f;
        sc->vert_colors[i * 3 + 0] = cr;
        sc->vert_colors[i * 3 + 1] = cg;
        sc->vert_colors[i * 3 + 2] = cb;
    }

    sc->light_count = l_cnt;
    sc->lights = lights;

    /* Create 64x64 soft radial glow texture for streetlamp/lantern halos */
    uint8_t glow_pix[64 * 64 * 4];
    for (int y = 0; y < 64; y++) {
        for (int x = 0; x < 64; x++) {
            float dx = (x - 31.5f) / 31.5f;
            float dy = (y - 31.5f) / 31.5f;
            float d = sqrtf(dx * dx + dy * dy);
            float a = (d < 1.0f) ? powf(1.0f - d, 2.4f) : 0.0f;
            int idx = (y * 64 + x) * 4;
            glow_pix[idx + 0] = 255;
            glow_pix[idx + 1] = 255;
            glow_pix[idx + 2] = 255;
            glow_pix[idx + 3] = (uint8_t)(a * 255.0f);
        }
    }
    glGenTextures(1, &sc->glow_tex);
    glBindTexture(GL_TEXTURE_2D, sc->glow_tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, glow_pix);

    printf("Baked %u game point lights onto %u vertices\n", l_cnt, sc->vert_count);
}

static void render_light_glows(const Scene *sc, float yaw, float pitch, int use_lighting) {
    if (!use_lighting || !sc->glow_tex || sc->light_count == 0) return;

    float cy = cosf(yaw), sy = sinf(yaw);
    float cp = cosf(pitch), sp = sinf(pitch);
    /* Camera right & up vectors */
    float rx = cy, ry = 0.0f, rz = sy;
    float ux = -sy * sp, uy = cp, uz = cy * sp;

    glDisable(GL_LIGHTING);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, sc->glow_tex);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    glDepthMask(GL_FALSE);

    glBegin(GL_QUADS);
    for (uint32_t i = 0; i < sc->light_count; i++) {
        const GameLight *lt = &sc->lights[i];
        if (lt->r_in > 0.45f || lt->r_out > 2.6f) continue;
        float sz = 0.55f;
        glColor4f(lt->r, lt->g, lt->b, 0.38f);
        glTexCoord2f(0.0f, 0.0f);
        glVertex3f(lt->x - (rx + ux) * sz, lt->y - (ry + uy) * sz, lt->z - (rz + uz) * sz);
        glTexCoord2f(1.0f, 0.0f);
        glVertex3f(lt->x + (rx - ux) * sz, lt->y + (ry - uy) * sz, lt->z + (rz - uz) * sz);
        glTexCoord2f(1.0f, 1.0f);
        glVertex3f(lt->x + (rx + ux) * sz, lt->y + (ry + uy) * sz, lt->z + (rz + uz) * sz);
        glTexCoord2f(0.0f, 1.0f);
        glVertex3f(lt->x - (rx - ux) * sz, lt->y - (ry - uy) * sz, lt->z - (rz - uz) * sz);
    }
    glEnd();

    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

static void set_perspective(float fov_deg, float aspect, float znear, float zfar) {
    float fH = tanf(fov_deg * (float)M_PI / 360.0f) * znear;
    float fW = fH * aspect;
    glFrustum(-fW, fW, -fH, fH, znear, zfar);
}

static void render_scene(const Scene *sc, int use_lighting, int use_fog, int show_wireframe) {
    glDisable(GL_LIGHTING);

    if (use_fog) {
        const GLfloat fog_col[4] = {0.12f, 0.12f, 0.16f, 1.0f};
        glEnable(GL_FOG);
        glFogi(GL_FOG_MODE, GL_LINEAR);
        glFogfv(GL_FOG_COLOR, fog_col);
        glFogf(GL_FOG_START, 25.0f);
        glFogf(GL_FOG_END, 190.0f);
    } else {
        glDisable(GL_FOG);
    }

    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);

    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glVertexPointer(3, GL_FLOAT, sizeof(Vertex), &sc->verts[0].x);
    glTexCoordPointer(2, GL_FLOAT, sizeof(Vertex), &sc->verts[0].u);
    if (use_lighting && sc->vert_colors) {
        glEnableClientState(GL_COLOR_ARRAY);
        glColorPointer(3, GL_FLOAT, 0, sc->vert_colors);
    } else {
        glDisableClientState(GL_COLOR_ARRAY);
    }

    /* Pass 1: Opaque */
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_BLEND);
    for (uint32_t i = 0; i < sc->batch_count; i++) {
        const Batch *b = &sc->batches[i];
        int32_t tid = sc->materials[b->mat_id].tex_id;
        if (tid < 0 || (uint32_t)tid >= sc->tex_count) continue;
        if (sc->tex_has_alpha[tid]) continue;
        glBindTexture(GL_TEXTURE_2D, sc->gl_textures[tid]);
        glDrawElements(GL_TRIANGLES, (GLsizei)b->index_count, GL_UNSIGNED_INT, sc->indices + b->first_index);
    }

    /* Untextured dark/shadow batches (tid == -1) */
    glDisable(GL_TEXTURE_2D);
    glDisableClientState(GL_COLOR_ARRAY);
    glColor3f(0.03f, 0.03f, 0.04f);
    for (uint32_t i = 0; i < sc->batch_count; i++) {
        const Batch *b = &sc->batches[i];
        int32_t tid = sc->materials[b->mat_id].tex_id;
        if (tid >= 0 && (uint32_t)tid < sc->tex_count) continue;
        glDrawElements(GL_TRIANGLES, (GLsizei)b->index_count, GL_UNSIGNED_INT, sc->indices + b->first_index);
    }
    glEnable(GL_TEXTURE_2D);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    if (use_lighting && sc->vert_colors) {
        glEnableClientState(GL_COLOR_ARRAY);
    }

    /* Pass 2: Alpha-tested / transparent */
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.25f);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    for (uint32_t i = 0; i < sc->batch_count; i++) {
        const Batch *b = &sc->batches[i];
        int32_t tid = sc->materials[b->mat_id].tex_id;
        if (tid < 0 || (uint32_t)tid >= sc->tex_count) continue;
        if (!sc->tex_has_alpha[tid]) continue;
        glBindTexture(GL_TEXTURE_2D, sc->gl_textures[tid]);
        glDrawElements(GL_TRIANGLES, (GLsizei)b->index_count, GL_UNSIGNED_INT, sc->indices + b->first_index);
    }
    glDisable(GL_BLEND);
    glDisable(GL_ALPHA_TEST);

    if (show_wireframe) {
        glDisableClientState(GL_COLOR_ARRAY);
        glDisable(GL_TEXTURE_2D);
        glDisable(GL_LIGHTING);
        glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
        glEnable(GL_POLYGON_OFFSET_LINE);
        glPolygonOffset(-1.0f, -1.0f);
        glColor3f(0.10f, 0.90f, 0.40f);
        glDrawElements(GL_TRIANGLES, (GLsizei)sc->idx_count, GL_UNSIGNED_INT, sc->indices);
        glDisable(GL_POLYGON_OFFSET_LINE);
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    }

    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
}

static const char *resolve_resource_path(const char *arg_path, const char *filename, char *buf, size_t buf_sz) {
    if (arg_path) return arg_path;
    char *base = SDL_GetBasePath();
    if (base) {
        snprintf(buf, buf_sz, "%s../Resources/%s", base, filename);
        FILE *f = fopen(buf, "rb");
        if (f) {
            fclose(f);
            SDL_free(base);
            return buf;
        }
        snprintf(buf, buf_sz, "%s%s", base, filename);
        f = fopen(buf, "rb");
        if (f) {
            fclose(f);
            SDL_free(base);
            return buf;
        }
        SDL_free(base);
    }
    snprintf(buf, buf_sz, "build/%s", filename);
    return buf;
}

/* --- Cln collision triangle for floor/wall queries --- */
typedef struct {
    float v[3][3]; /* OpenGL Y-up meters */
    float n[3];    /* OpenGL Y-up normal */
} ClnColTri;

static ClnColTri *g_col_tris = NULL;
static uint32_t g_col_tri_count = 0;

/* --- Roof-masked rain system matching TRAOD.exe (0x4AB760 / 0x46B8D0) --- */
#define RAIN_COUNT 1800
#define ROOF_GRID 256

typedef struct {
    float x, y, z;
    float px, py, pz;
    float speed;
} RainDrop;

typedef struct {
    GLuint tex;
    int enabled;
    RainDrop drops[RAIN_COUNT];
    float roof_y[ROOF_GRID * ROOF_GRID];
    float min_x, max_x, min_z, max_z;
    int has_roof_grid;
} RainSystem;

static float frand01(uint32_t *state) {
    *state = (*state * 1664525u) + 1013904223u;
    return (float)(*state >> 8) / 16777216.0f;
}

static void init_rain(RainSystem *rs, const char *tex_path, const char *cln_path) {
    memset(rs, 0, sizeof(*rs));
    rs->enabled = 1;

    FILE *ft = fopen(tex_path, "rb");
    if (ft) {
        uint32_t wh[2];
        if (fread(wh, sizeof(uint32_t), 2, ft) == 2 && wh[0] <= 512 && wh[1] <= 512) {
            size_t sz = (size_t)wh[0] * (size_t)wh[1] * 4;
            uint8_t *rgba = (uint8_t *)malloc(sz);
            if (rgba && fread(rgba, 1, sz, ft) == sz) {
                glGenTextures(1, &rs->tex);
                glBindTexture(GL_TEXTURE_2D, rs->tex);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, (GLsizei)wh[0], (GLsizei)wh[1], 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
            }
            free(rgba);
        }
        fclose(ft);
    }

    for (int i = 0; i < ROOF_GRID * ROOF_GRID; i++) {
        rs->roof_y[i] = -100.0f;
    }

    FILE *fc = fopen(cln_path, "rb");
    if (fc) {
        uint32_t tri_cnt = 0;
        if (fread(&tri_cnt, sizeof(uint32_t), 1, fc) == 1 && tri_cnt > 0 && tri_cnt < 100000) {
            /* paris1_cln.bin bounds in OpenGL Y-up: x [-23..-3.5], z [-7.7..12.3] */
            rs->min_x = -24.0f; rs->max_x = -3.0f;
            rs->min_z = -8.5f;  rs->max_z = 13.0f;
            float inv_dx = (float)ROOF_GRID / (rs->max_x - rs->min_x);
            float inv_dz = (float)ROOF_GRID / (rs->max_z - rs->min_z);

            typedef struct {
                float nx, ny, nz, d;
                float u0, u1, u2;
                uint32_t axis;
                float v0, v1, v2;
                uint32_t flags;
            } ClnTri;

            ClnTri *tris = (ClnTri *)malloc(tri_cnt * sizeof(ClnTri));
            if (tris && fread(tris, sizeof(ClnTri), tri_cnt, fc) == tri_cnt) {
                g_col_tris = (ClnColTri *)malloc(tri_cnt * sizeof(ClnColTri));
                g_col_tri_count = tri_cnt;
                for (uint32_t i = 0; i < tri_cnt; i++) {
                    const ClnTri *t = &tris[i];
                    float us[3] = {t->u0, t->u1, t->u2};
                    float vs[3] = {t->v0, t->v1, t->v2};
                    float ox[3], oy[3], oz[3];
                    float bmin_x = 1e9f, bmax_x = -1e9f, bmin_z = 1e9f, bmax_z = -1e9f, max_y = -1e9f;
                    for (int k = 0; k < 3; k++) {
                        float x = 0, y = 0, z = 0;
                        if (t->axis == 1 && fabsf(t->nx) > 1e-6f) {
                            y = us[k]; z = vs[k]; x = -(t->ny * y + t->nz * z + t->d) / t->nx;
                        } else if (t->axis == 2 && fabsf(t->ny) > 1e-6f) {
                            x = us[k]; z = vs[k]; y = -(t->nx * x + t->nz * z + t->d) / t->ny;
                        } else if (t->axis == 3 && fabsf(t->nz) > 1e-6f) {
                            x = us[k]; y = vs[k]; z = -(t->nx * x + t->ny * y + t->d) / t->nz;
                        }
                        ox[k] = x; oy[k] = z; oz[k] = -y;
                        if (g_col_tris) {
                            g_col_tris[i].v[k][0] = ox[k];
                            g_col_tris[i].v[k][1] = oy[k];
                            g_col_tris[i].v[k][2] = oz[k];
                        }
                        if (ox[k] < bmin_x) bmin_x = ox[k];
                        if (ox[k] > bmax_x) bmax_x = ox[k];
                        if (oz[k] < bmin_z) bmin_z = oz[k];
                        if (oz[k] > bmax_z) bmax_z = oz[k];
                        if (oy[k] > max_y) max_y = oy[k];
                    }
                    if (g_col_tris) {
                        g_col_tris[i].n[0] = t->nx;
                        g_col_tris[i].n[1] = t->nz;
                        g_col_tris[i].n[2] = -t->ny;
                    }
                    int gx0 = (int)floorf((bmin_x - rs->min_x) * inv_dx);
                    int gx1 = (int)ceilf((bmax_x - rs->min_x) * inv_dx);
                    int gz0 = (int)floorf((bmin_z - rs->min_z) * inv_dz);
                    int gz1 = (int)ceilf((bmax_z - rs->min_z) * inv_dz);
                    if (gx0 < 0) gx0 = 0;
                    if (gz0 < 0) gz0 = 0;
                    if (gx1 >= ROOF_GRID) gx1 = ROOF_GRID - 1;
                    if (gz1 >= ROOF_GRID) gz1 = ROOF_GRID - 1;
                    for (int gz = gz0; gz <= gz1; gz++) {
                        for (int gx = gx0; gx <= gx1; gx++) {
                            int idx = gz * ROOF_GRID + gx;
                            if (max_y > rs->roof_y[idx]) {
                                rs->roof_y[idx] = max_y;
                            }
                        }
                    }
                }
                rs->has_roof_grid = 1;
            }
            free(tris);
        }
        fclose(fc);
    }

    uint32_t rng = 0x13579BDFu;
    for (int i = 0; i < RAIN_COUNT; i++) {
        rs->drops[i].x = -15.887f + (frand01(&rng) - 0.5f) * 8.192f;
        rs->drops[i].y = 1.0f + frand01(&rng) * 5.12f;
        rs->drops[i].z = 8.569f + (frand01(&rng) - 0.5f) * 8.192f;
        rs->drops[i].px = rs->drops[i].x;
        rs->drops[i].py = rs->drops[i].y + 0.11f;
        rs->drops[i].pz = rs->drops[i].z;
        /* TRAOD.exe: (80.0 + rand(32.0)) mm/tick @ 60Hz = 4.8..6.72 m/s */
        rs->drops[i].speed = 4.8f + frand01(&rng) * 1.92f;
    }
}

static float sample_roof_y(const RainSystem *rs, float x, float z) {
    if (!rs->has_roof_grid) return -100.0f;
    if (x < rs->min_x || x > rs->max_x || z < rs->min_z || z > rs->max_z) return -100.0f;
    int gx = (int)((x - rs->min_x) / (rs->max_x - rs->min_x) * (ROOF_GRID - 1));
    int gz = (int)((z - rs->min_z) / (rs->max_z - rs->min_z) * (ROOF_GRID - 1));
    return rs->roof_y[gz * ROOF_GRID + gx];
}

static void update_and_render_rain(RainSystem *rs, float dt, float cam_x, float cam_y, float cam_z, float yaw) {
    (void)yaw;
    if (!rs->enabled) return;

    /* TRAOD.exe: spawn +2.56m above cam, max fall 5.12m, +-4.096m volume */
    const float half_w = 4.096f;
    const float top_y = cam_y + 2.56f;
    const float bot_y = top_y - 5.12f;

    for (int i = 0; i < RAIN_COUNT; i++) {
        RainDrop *d = &rs->drops[i];
        d->px = d->x;
        d->py = d->y;
        d->pz = d->z;
        d->y -= d->speed * dt;

        int wrapped = 0;
        while (d->x < cam_x - half_w) { d->x += half_w * 2.0f; wrapped = 1; }
        while (d->x > cam_x + half_w) { d->x -= half_w * 2.0f; wrapped = 1; }
        while (d->z < cam_z - half_w) { d->z += half_w * 2.0f; wrapped = 1; }
        while (d->z > cam_z + half_w) { d->z -= half_w * 2.0f; wrapped = 1; }
        if (d->y < bot_y) { d->y += 5.12f; wrapped = 1; }
        if (d->y > top_y) { d->y -= 5.12f; wrapped = 1; }
        if (wrapped) {
            d->px = d->x;
            d->py = d->y + 0.11f;
            d->pz = d->z;
        }
    }

    glDisable(GL_LIGHTING);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    glDepthMask(GL_FALSE);
    glLineWidth(1.2f);

    /* TRAOD.exe 0x46BA21/0x46BA3C: gradient line from 0xFF000000 (tail) to cool blue (head) */
    glBegin(GL_LINES);
    for (int i = 0; i < RAIN_COUNT; i++) {
        const RainDrop *d = &rs->drops[i];
        float ry = sample_roof_y(rs, d->x, d->z);
        if (d->y < ry - 0.15f) continue;

        float tail_y = d->y + (d->speed * 0.022f);
        glColor3f(0.0f, 0.0f, 0.0f);
        glVertex3f(d->px, tail_y, d->pz);
        glColor3f(0.18f, 0.24f, 0.42f);
        glVertex3f(d->x, d->y, d->z);
    }
    glEnd();

    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

/* --- Looping SDL2 dual-track WAV audio mixer (music + ambience) --- */
typedef struct {
    SDL_AudioDeviceID dev;
    uint8_t *buf0;
    uint32_t len0;
    uint32_t pos0;
    uint8_t *buf1;
    uint32_t len1;
    uint32_t pos1;
    int muted;
    float music_vol;
    float ambience_vol;
} AudioPlayer;

static void audio_callback(void *userdata, Uint8 *stream, int len) {
    AudioPlayer *ap = (AudioPlayer *)userdata;
    if (ap->muted || ((!ap->buf0 || ap->len0 == 0) && (!ap->buf1 || ap->len1 == 0))) {
        memset(stream, 0, (size_t)len);
        return;
    }
    int16_t *out = (int16_t *)stream;
    int samp_cnt = len / 2;
    const int16_t *b0 = (const int16_t *)ap->buf0;
    const int16_t *b1 = (const int16_t *)ap->buf1;
    uint32_t s0_len = ap->len0 / 2;
    uint32_t s1_len = ap->len1 / 2;
    uint32_t p0 = ap->pos0 / 2;
    uint32_t p1 = ap->pos1 / 2;
    float mvol = ap->music_vol;
    float avol = ap->ambience_vol;

    for (int i = 0; i < samp_cnt; i++) {
        int32_t mix = 0;
        if (b0 && s0_len > 0) {
            mix += (int32_t)(b0[p0] * mvol);
            p0 = (p0 + 1) % s0_len;
        }
        if (b1 && s1_len > 0) {
            mix += (int32_t)(b1[p1] * avol);
            p1 = (p1 + 1) % s1_len;
        }
        if (mix > 32767) mix = 32767;
        else if (mix < -32768) mix = -32768;
        out[i] = (int16_t)mix;
    }
    ap->pos0 = p0 * 2;
    ap->pos1 = p1 * 2;
}

static void init_audio(AudioPlayer *ap, const char *wav0_path, const char *wav1_path) {
    memset(ap, 0, sizeof(*ap));
    ap->music_vol = 0.75f;
    ap->ambience_vol = 0.55f;
    SDL_AudioSpec spec0, spec1;
    int has0 = SDL_LoadWAV(wav0_path, &spec0, &ap->buf0, &ap->len0) != NULL;
    int has1 = SDL_LoadWAV(wav1_path, &spec1, &ap->buf1, &ap->len1) != NULL;
    if (!has0 && !has1) {
        fprintf(stderr, "Audio note: %s\n", SDL_GetError());
        return;
    }
    SDL_AudioSpec spec = has0 ? spec0 : spec1;
    spec.callback = audio_callback;
    spec.userdata = ap;
    ap->dev = SDL_OpenAudioDevice(NULL, 0, &spec, NULL, 0);
    if (ap->dev) {
        SDL_PauseAudioDevice(ap->dev, 0);
    } else {
        if (ap->buf0) { SDL_FreeWAV(ap->buf0); ap->buf0 = NULL; }
        if (ap->buf1) { SDL_FreeWAV(ap->buf1); ap->buf1 = NULL; }
    }
}

static void free_audio(AudioPlayer *ap) {
    if (ap->dev) SDL_CloseAudioDevice(ap->dev);
    if (ap->buf0) SDL_FreeWAV(ap->buf0);
    if (ap->buf1) SDL_FreeWAV(ap->buf1);
}

/* --- Playable Lara Rig + CPU Skinning + CLN Floor/Wall Collision --- */
typedef struct {
    int32_t parent;
    float lx, ly, lz;
} LaraBone;

typedef struct {
    uint32_t tex_id;
    uint32_t first_idx;
    uint32_t idx_cnt;
} LaraBatch;

typedef struct {
    float x0, y0, z0;
    float x1, y1, z1;
    float nx, ny, nz;
    float w0, u, v;
    uint16_t b0, b1;
} LaraVert;

typedef struct {
    float tx, ty, tz;
    float qx, qy, qz, qw;
} LaraKey;

typedef struct {
    uint32_t n_frames;
    LaraKey *keys; /* n_frames * bone_cnt */
} LaraAnim;

typedef struct {
    uint32_t bone_cnt, tex_cnt, batch_cnt, vert_cnt, idx_cnt, anim_cnt;
    LaraBone *bones;
    GLuint *gl_tex;
    LaraBatch *batches;
    LaraVert *verts;
    uint32_t *indices;
    LaraAnim *anims;
    float *skinned_pos; /* 3 * vert_cnt */
    float *skinned_nrm; /* 3 * vert_cnt */
    float *uvs;         /* 2 * vert_cnt */
    float bone_mats[64][16]; /* 4x4 row-major in TRAOD CHR coords */

    int active;
    float x, y, z;   /* OpenGL Y-up meters */
    float vy;
    float yaw;       /* radians */
    int anim_idx;
    float anim_time;
    int on_ground;
} LaraRig;

static int load_lara_rig(LaraRig *lr, const char *path) {
    memset(lr, 0, sizeof(*lr));
    lr->x = -15.887f; lr->y = 1.40f; lr->z = 8.569f;
    lr->yaw = 0.0f; lr->on_ground = 1;

    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    uint32_t hdr[7];
    if (fread(hdr, sizeof(uint32_t), 7, f) != 7 || hdr[0] != 0x4152414C) {
        fclose(f);
        return 0;
    }
    lr->bone_cnt = hdr[1];
    lr->tex_cnt = hdr[2];
    lr->batch_cnt = hdr[3];
    lr->vert_cnt = hdr[4];
    lr->idx_cnt = hdr[5];
    lr->anim_cnt = hdr[6];

    lr->bones = (LaraBone *)malloc(lr->bone_cnt * sizeof(LaraBone));
    fread(lr->bones, sizeof(LaraBone), lr->bone_cnt, f);

    lr->gl_tex = (GLuint *)calloc(lr->tex_cnt, sizeof(GLuint));
    glGenTextures((GLsizei)lr->tex_cnt, lr->gl_tex);
    for (uint32_t i = 0; i < lr->tex_cnt; i++) {
        uint32_t wh[2];
        fread(wh, sizeof(uint32_t), 2, f);
        size_t sz = (size_t)wh[0] * (size_t)wh[1] * 4;
        uint8_t *rgba = (uint8_t *)malloc(sz);
        fread(rgba, 1, sz, f);
        glBindTexture(GL_TEXTURE_2D, lr->gl_tex[i]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, (GLsizei)wh[0], (GLsizei)wh[1], 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
        free(rgba);
    }

    lr->batches = (LaraBatch *)malloc(lr->batch_cnt * sizeof(LaraBatch));
    lr->verts = (LaraVert *)malloc(lr->vert_cnt * sizeof(LaraVert));
    lr->indices = (uint32_t *)malloc(lr->idx_cnt * sizeof(uint32_t));
    fread(lr->batches, sizeof(LaraBatch), lr->batch_cnt, f);
    fread(lr->verts, sizeof(LaraVert), lr->vert_cnt, f);
    fread(lr->indices, sizeof(uint32_t), lr->idx_cnt, f);

    lr->anims = (LaraAnim *)calloc(lr->anim_cnt, sizeof(LaraAnim));
    for (uint32_t a = 0; a < lr->anim_cnt; a++) {
        fread(&lr->anims[a].n_frames, sizeof(uint32_t), 1, f);
        size_t kcnt = (size_t)lr->anims[a].n_frames * lr->bone_cnt;
        lr->anims[a].keys = (LaraKey *)malloc(kcnt * sizeof(LaraKey));
        fread(lr->anims[a].keys, sizeof(LaraKey), kcnt, f);
    }
    fclose(f);

    lr->skinned_pos = (float *)malloc(lr->vert_cnt * 3 * sizeof(float));
    lr->skinned_nrm = (float *)malloc(lr->vert_cnt * 3 * sizeof(float));
    lr->uvs = (float *)malloc(lr->vert_cnt * 2 * sizeof(float));
    for (uint32_t i = 0; i < lr->vert_cnt; i++) {
        lr->uvs[i * 2 + 0] = lr->verts[i].u;
        lr->uvs[i * 2 + 1] = lr->verts[i].v;
    }
    printf("Loaded Lara rig: %u bones, %u verts, %u anims\n", lr->bone_cnt, lr->vert_cnt, lr->anim_cnt);
    return 1;
}

static void quat_to_mat3(float qx, float qy, float qz, float qw, float m[9]) {
    float xx = qx * qx, yy = qy * qy, zz = qz * qz;
    float xy = qx * qy, xz = qx * qz, yz = qy * qz;
    float wx = qw * qx, wy = qw * qy, wz = qw * qz;
    m[0] = 1.0f - 2.0f * (yy + zz); m[1] = 2.0f * (xy - wz);        m[2] = 2.0f * (xz + wy);
    m[3] = 2.0f * (xy + wz);        m[4] = 1.0f - 2.0f * (xx + zz); m[5] = 2.0f * (yz - wx);
    m[6] = 2.0f * (xz - wy);        m[7] = 2.0f * (yz + wx);        m[8] = 1.0f - 2.0f * (xx + yy);
}

static int point_in_tri_xz(float px, float pz, const ClnColTri *t, float *out_y) {
    float x0 = t->v[0][0], z0 = t->v[0][2];
    float x1 = t->v[1][0], z1 = t->v[1][2];
    float x2 = t->v[2][0], z2 = t->v[2][2];
    float d0 = (px - x1) * (z0 - z1) - (x0 - x1) * (pz - z1);
    float d1 = (px - x2) * (z1 - z2) - (x1 - x2) * (pz - z2);
    float d2 = (px - x0) * (z2 - z0) - (x2 - x0) * (pz - z0);
    int has_neg = (d0 < -1e-4f) || (d1 < -1e-4f) || (d2 < -1e-4f);
    int has_pos = (d0 > 1e-4f) || (d1 > 1e-4f) || (d2 > 1e-4f);
    if (has_neg && has_pos) return 0;
    if (fabsf(t->n[1]) < 0.5f) return 0;
    float dx = px - x0, dz = pz - z0;
    *out_y = t->v[0][1] - (t->n[0] * dx + t->n[2] * dz) / t->n[1];
    return 1;
}

static float query_floor_y(float x, float y_ref, float z) {
    float best_y = -1e9f;
    for (uint32_t i = 0; i < g_col_tri_count; i++) {
        const ClnColTri *t = &g_col_tris[i];
        if (t->n[1] < 0.65f) continue;
        float ty;
        if (point_in_tri_xz(x, z, t, &ty)) {
            if (ty <= y_ref + 0.28f && ty > best_y) {
                best_y = ty;
            }
        }
    }
    return (best_y > -1e8f) ? best_y : y_ref;
}

static void update_lara_and_skin(LaraRig *lr, float dt, const uint8_t *keys, float *cam_yaw) {
    if (!lr->vert_cnt || !lr->anim_cnt) return;

    /* Original 2003 TRAOD Tank Controls:
       A/D (or Left/Right) = Turn, W/Up = Run (Shift = Walk), S/Down = Back, Space = Jump */
    const float turn_speed = 2.6f;
    if (keys[SDL_SCANCODE_A] || keys[SDL_SCANCODE_LEFT])  lr->yaw -= turn_speed * dt;
    if (keys[SDL_SCANCODE_D] || keys[SDL_SCANCODE_RIGHT]) lr->yaw += turn_speed * dt;

    float fx = sinf(lr->yaw), fz = -cosf(lr->yaw);
    int walking = (keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT]);
    if (keys[SDL_SCANCODE_W] || keys[SDL_SCANCODE_UP]) {
        float spd = walking ? 1.85f : 4.25f;
        lr->x += fx * spd * dt;
        lr->z += fz * spd * dt;
        lr->anim_idx = walking ? 1 : 2; /* LARA_WALK or LARA_RUN */
    } else if (keys[SDL_SCANCODE_S] || keys[SDL_SCANCODE_DOWN]) {
        lr->x -= fx * 1.45f * dt;
        lr->z -= fz * 1.45f * dt;
        lr->anim_idx = 1;
    } else {
        lr->anim_idx = 0; /* LARA_ST_LOOK */
    }

    /* Smoothly follow behind Lara's facing direction */
    float diff = lr->yaw - *cam_yaw;
    while (diff > (float)M_PI) diff -= 2.0f * (float)M_PI;
    while (diff < -(float)M_PI) diff += 2.0f * (float)M_PI;
    *cam_yaw += diff * fminf(1.0f, dt * 5.0f);

    if (keys[SDL_SCANCODE_SPACE] && lr->on_ground) {
        lr->vy = 6.2f;
        lr->on_ground = 0;
    }
    lr->vy -= 18.0f * dt;
    lr->y += lr->vy * dt;

    float floor_y = query_floor_y(lr->x, lr->y, lr->z);
    if (lr->y <= floor_y) {
        lr->y = floor_y;
        lr->vy = 0.0f;
        lr->on_ground = 1;
    } else if (lr->y - floor_y > 0.15f) {
        lr->on_ground = 0;
    }

    const LaraAnim *an = &lr->anims[lr->anim_idx % lr->anim_cnt];
    lr->anim_time += dt * 30.0f;
    uint32_t f0 = ((uint32_t)lr->anim_time) % an->n_frames;

    /* Evaluate hierarchy in TRAOD CHR coords (row-vector conjugate quaternion) */
    for (uint32_t b = 0; b < lr->bone_cnt; b++) {
        const LaraKey *k = &an->keys[f0 * lr->bone_cnt + b];
        float r[9];
        quat_to_mat3(-k->qx, -k->qy, -k->qz, k->qw, r);
        float lx = lr->bones[b].lx + (b == 0 ? k->tx : 0.0f);
        float ly = lr->bones[b].ly + (b == 0 ? k->ty : 0.0f);
        float lz = lr->bones[b].lz + (b == 0 ? k->tz : 0.0f);
        int p = lr->bones[b].parent;
        if (p < 0) {
            for (int row = 0; row < 3; row++) {
                lr->bone_mats[b][row * 4 + 0] = r[row * 3 + 0];
                lr->bone_mats[b][row * 4 + 1] = r[row * 3 + 1];
                lr->bone_mats[b][row * 4 + 2] = r[row * 3 + 2];
            }
            lr->bone_mats[b][3] = lx;
            lr->bone_mats[b][7] = ly;
            lr->bone_mats[b][11] = lz;
        } else {
            const float *pm = lr->bone_mats[p];
            for (int row = 0; row < 3; row++) {
                for (int col = 0; col < 3; col++) {
                    lr->bone_mats[b][row * 4 + col] =
                        pm[row * 4 + 0] * r[0 * 3 + col] +
                        pm[row * 4 + 1] * r[1 * 3 + col] +
                        pm[row * 4 + 2] * r[2 * 3 + col];
                }
                lr->bone_mats[b][row * 4 + 3] =
                    pm[row * 4 + 0] * lx + pm[row * 4 + 1] * ly + pm[row * 4 + 2] * lz + pm[row * 4 + 3];
            }
        }
    }

    const float chr_scale = 0.0019f;
    float cy = cosf(lr->yaw), sy = sinf(lr->yaw);
    for (uint32_t i = 0; i < lr->vert_cnt; i++) {
        const LaraVert *v = &lr->verts[i];
        const float *m0 = lr->bone_mats[v->b0];
        const float *m1 = lr->bone_mats[v->b1];
        float p0x = m0[0] * v->x0 + m0[1] * v->y0 + m0[2] * v->z0 + m0[3];
        float p0y = m0[4] * v->x0 + m0[5] * v->y0 + m0[6] * v->z0 + m0[7];
        float p0z = m0[8] * v->x0 + m0[9] * v->y0 + m0[10] * v->z0 + m0[11];
        float p1x = m1[0] * v->x1 + m1[1] * v->y1 + m1[2] * v->z1 + m1[3];
        float p1y = m1[4] * v->x1 + m1[5] * v->y1 + m1[6] * v->z1 + m1[7];
        float p1z = m1[8] * v->x1 + m1[9] * v->y1 + m1[10] * v->z1 + m1[11];
        float w1 = 1.0f - v->w0;
        /* Convert CHR Z-up -> OpenGL Y-up (x, z, -y) * chr_scale, then rotate by yaw */
        float lx = (p0x * v->w0 + p1x * w1) * chr_scale;
        float ly = (p0z * v->w0 + p1z * w1) * chr_scale;
        float lz = -(p0y * v->w0 + p1y * w1) * chr_scale;
        lr->skinned_pos[i * 3 + 0] = lr->x + (lx * cy - lz * sy);
        lr->skinned_pos[i * 3 + 1] = lr->y + ly;
        lr->skinned_pos[i * 3 + 2] = lr->z + (lx * sy + lz * cy);

        float nx = m0[0] * v->nx + m0[1] * v->ny + m0[2] * v->nz;
        float ny = m0[4] * v->nx + m0[5] * v->ny + m0[6] * v->nz;
        float nz = m0[8] * v->nx + m0[9] * v->ny + m0[10] * v->nz;
        float glnx = nx, glny = nz, glnz = -ny;
        lr->skinned_nrm[i * 3 + 0] = glnx * cy - glnz * sy;
        lr->skinned_nrm[i * 3 + 1] = glny;
        lr->skinned_nrm[i * 3 + 2] = glnx * sy + glnz * cy;
    }
}

static void render_lara(const LaraRig *lr) {
    if (!lr->active || !lr->vert_cnt) return;
    glEnable(GL_TEXTURE_2D);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_BLEND);
    glColor3f(0.82f, 0.80f, 0.78f);

    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glVertexPointer(3, GL_FLOAT, 0, lr->skinned_pos);
    glTexCoordPointer(2, GL_FLOAT, 0, lr->uvs);
    for (uint32_t i = 0; i < lr->batch_cnt; i++) {
        glBindTexture(GL_TEXTURE_2D, lr->gl_tex[lr->batches[i].tex_id]);
        glDrawElements(GL_TRIANGLES, (GLsizei)lr->batches[i].idx_cnt, GL_UNSIGNED_INT, lr->indices + lr->batches[i].first_idx);
    }
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
}

int main(int argc, char **argv) {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) != 0) {
        fprintf(stderr, "SDL_Init error: %s\n", SDL_GetError());
        return 1;
    }

    char path_buf[1024], rain_tex_buf[1024], cln_buf[1024], wav_buf[1024], amb_buf[1024], lights_buf[1024], lara_buf[1024];
    const char *scene_path = resolve_resource_path(argc > 1 ? argv[1] : NULL, "paris1_scene.bin", path_buf, sizeof(path_buf));
    const char *rain_tex_path = resolve_resource_path(NULL, "rain_tex.bin", rain_tex_buf, sizeof(rain_tex_buf));
    const char *cln_path = resolve_resource_path(NULL, "paris1_cln.bin", cln_buf, sizeof(cln_buf));
    const char *wav_path = resolve_resource_path(NULL, "paris1_music.wav", wav_buf, sizeof(wav_buf));
    const char *amb_path = resolve_resource_path(NULL, "paris1_ambience.wav", amb_buf, sizeof(amb_buf));
    const char *lights_path = resolve_resource_path(NULL, "paris1_lights.bin", lights_buf, sizeof(lights_buf));
    const char *lara_path = resolve_resource_path(NULL, "lara_rig.bin", lara_buf, sizeof(lara_buf));

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);

    int win_w = 1280, win_h = 800;
    SDL_Window *win = SDL_CreateWindow(
        "TRAOD Level Viewer - PARIS1",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        win_w, win_h,
        SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI
    );
    if (!win) {
        fprintf(stderr, "SDL_CreateWindow error: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    SDL_GLContext ctx = SDL_GL_CreateContext(win);
    if (!ctx) {
        fprintf(stderr, "SDL_GL_CreateContext error: %s\n", SDL_GetError());
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 1;
    }
    SDL_GL_SetSwapInterval(1);
    SDL_SetRelativeMouseMode(SDL_TRUE);

    Scene scene = {0};
    if (!load_scene(scene_path, &scene)) {
        SDL_GL_DeleteContext(ctx);
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 1;
    }
    printf("Loaded %u textures, %u batches, %u tris from %s\n",
           scene.tex_count, scene.batch_count, scene.idx_count / 3, scene_path);
    bake_game_lighting(&scene, lights_path);

    RainSystem rain;
    init_rain(&rain, rain_tex_path, cln_path);

    AudioPlayer audio;
    init_audio(&audio, wav_path, amb_path);

    LaraRig lara;
    load_lara_rig(&lara, lara_path);

    ViewerUI ui;
    ViewerUIState ui_st;
    ui_init(&ui, &ui_st);
    ui_st.tex_count = scene.tex_count;
    ui_st.batch_count = scene.batch_count;
    ui_st.tri_count = scene.idx_count / 3;
    ui_st.light_count = scene.light_count;

    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_NORMALIZE);
    glClearColor(0.14f, 0.13f, 0.17f, 1.0f);

    float cam_x = -15.887f, cam_y = 3.2f, cam_z = 8.569f;
    float yaw = 0.3f, pitch = -0.10f;
    int running = 1;
    uint64_t prev_ticks = SDL_GetTicks64();

    while (running) {
        uint64_t now = SDL_GetTicks64();
        float dt = (float)(now - prev_ticks) / 1000.0f;
        if (dt > 0.1f) dt = 0.1f;
        prev_ticks = now;

        SDL_GetWindowSize(win, &win_w, &win_h);
        ui_begin_frame(&ui, win_w, win_h, dt);

        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ui_handle_event(&ui, &ui_st, &ev)) {
                continue;
            }
            if (ev.type == SDL_QUIT) {
                running = 0;
            } else if (ev.type == SDL_KEYDOWN) {
                if (ev.key.keysym.sym == SDLK_ESCAPE) {
                    running = 0;
                } else if (ev.key.keysym.sym == SDLK_TAB) {
                    ui_st.show_wireframe = !ui_st.show_wireframe;
                } else if (ev.key.keysym.sym == SDLK_l) {
                    ui_st.use_lighting = !ui_st.use_lighting;
                } else if (ev.key.keysym.sym == SDLK_p) {
                    ui_st.rain_enabled = !ui_st.rain_enabled;
                } else if (ev.key.keysym.sym == SDLK_n) {
                    ui_st.audio_muted = !ui_st.audio_muted;
                } else if (ev.key.keysym.sym == SDLK_v) {
                    ui_st.lara_active = !ui_st.lara_active;
                } else if (ev.key.keysym.sym == SDLK_f) {
                    ui_st.use_fog = !ui_st.use_fog;
                } else if (ev.key.keysym.sym == SDLK_h) {
                    ui_st.hud_visible = !ui_st.hud_visible;
                } else if (ev.key.keysym.sym == SDLK_c) {
                    ui_st.drawer_open = !ui_st.drawer_open;
                } else if (ev.key.keysym.sym == SDLK_m) {
                    ui_st.mouse_captured = !ui_st.mouse_captured;
                    SDL_SetRelativeMouseMode(ui_st.mouse_captured ? SDL_TRUE : SDL_FALSE);
                } else if (ev.key.keysym.sym == SDLK_r) {
                    cam_x = -15.887f; cam_y = 3.2f; cam_z = 8.569f;
                    yaw = 0.3f; pitch = -0.10f;
                }
            } else if (ev.type == SDL_MOUSEMOTION && ui_st.mouse_captured) {
                yaw += ev.motion.xrel * 0.0025f;
                pitch -= ev.motion.yrel * 0.0025f;
                if (pitch > 1.52f) pitch = 1.52f;
                if (pitch < -1.52f) pitch = -1.52f;
            } else if (ev.type == SDL_WINDOWEVENT && ev.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
                win_w = ev.window.data1;
                win_h = ev.window.data2;
            }
        }

        if (ui_st.req_reset_camera) {
            ui_st.req_reset_camera = 0;
            cam_x = -15.887f; cam_y = 3.2f; cam_z = 8.569f;
            yaw = 0.3f; pitch = -0.10f;
        }
        if (ui_st.req_toggle_mouse) {
            ui_st.req_toggle_mouse = 0;
            ui_st.mouse_captured = !ui_st.mouse_captured;
            SDL_SetRelativeMouseMode(ui_st.mouse_captured ? SDL_TRUE : SDL_FALSE);
        }

        /* Sync UI state to viewer systems */
        rain.enabled = ui_st.rain_enabled;
        audio.muted = ui_st.audio_muted;
        audio.music_vol = ui_st.music_vol;
        audio.ambience_vol = ui_st.ambience_vol;
        lara.active = ui_st.lara_active;

        const uint8_t *keys = SDL_GetKeyboardState(NULL);
        if (lara.active) {
            update_lara_and_skin(&lara, dt, keys, &yaw);
            float fx = sinf(yaw) * cosf(pitch);
            float fy = sinf(pitch);
            float fz = -cosf(yaw) * cosf(pitch);
            cam_x = lara.x - fx * 3.0f;
            cam_y = (lara.y + 1.55f) - fy * 3.0f;
            cam_z = lara.z - fz * 3.0f;
        } else {
            float speed = (keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT])
                              ? ui_st.fly_speed * 3.0f
                              : ui_st.fly_speed;
            float fx = sinf(yaw) * cosf(pitch);
            float fy = sinf(pitch);
            float fz = -cosf(yaw) * cosf(pitch);
            float rx = cosf(yaw);
            float rz = sinf(yaw);

            if (keys[SDL_SCANCODE_W]) { cam_x += fx * speed * dt; cam_y += fy * speed * dt; cam_z += fz * speed * dt; }
            if (keys[SDL_SCANCODE_S]) { cam_x -= fx * speed * dt; cam_y -= fy * speed * dt; cam_z -= fz * speed * dt; }
            if (keys[SDL_SCANCODE_D]) { cam_x += rx * speed * dt; cam_z += rz * speed * dt; }
            if (keys[SDL_SCANCODE_A]) { cam_x -= rx * speed * dt; cam_z -= rz * speed * dt; }
            if (keys[SDL_SCANCODE_SPACE] || keys[SDL_SCANCODE_E]) { cam_y += speed * dt; }
            if (keys[SDL_SCANCODE_C] || keys[SDL_SCANCODE_Q]) { cam_y -= speed * dt; }
        }

        int draw_w = win_w, draw_h = win_h;
        SDL_GL_GetDrawableSize(win, &draw_w, &draw_h);
        glViewport(0, 0, draw_w, draw_h);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        set_perspective(ui_st.fov_deg, (float)draw_w / (float)(draw_h > 0 ? draw_h : 1), 0.1f, 400.0f);

        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();
        glRotatef(-pitch * 180.0f / (float)M_PI, 1.0f, 0.0f, 0.0f);
        glRotatef(yaw * 180.0f / (float)M_PI, 0.0f, 1.0f, 0.0f);
        glTranslatef(-cam_x, -cam_y, -cam_z);

        render_scene(&scene, ui_st.use_lighting, ui_st.use_fog, ui_st.show_wireframe);
        render_lara(&lara);
        render_light_glows(&scene, yaw, pitch, ui_st.use_lighting);
        update_and_render_rain(&rain, dt, cam_x, cam_y, cam_z, yaw);

        ui_st.cam_x = cam_x; ui_st.cam_y = cam_y; ui_st.cam_z = cam_z;
        ui_st.yaw = yaw; ui_st.pitch = pitch;
        ui_st.lara_x = lara.x; ui_st.lara_y = lara.y; ui_st.lara_z = lara.z;
        ui_st.lara_on_ground = lara.on_ground;
        ui_render(&ui, &ui_st);

        SDL_GL_SwapWindow(win);
    }

    ui_shutdown(&ui);
    free_audio(&audio);
    free_scene(&scene);
    SDL_GL_DeleteContext(ctx);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}

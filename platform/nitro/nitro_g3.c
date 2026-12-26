#include "nitro/g3.h"
#include "ds_3d.h"
#include "ds_2d.h"

#include <math.h>
#include <string.h>

/* Internal helpers from ds_3d.c */
void ds3d_mat4_identity(Ds3dMat4 *m);
void ds3d_mat4_mul(Ds3dMat4 *out, const Ds3dMat4 *a, const Ds3dMat4 *b);
void ds3d_mat4_mul_vec4(const Ds3dMat4 *m, float x, float y, float z, float w, float out[4]);

static float fx32_to_f(fx32 v) { return (float)v / 4096.0f; }
static float fx16_to_f(fx16 v) { return (float)v / 4096.0f; }

static void rgb555_to_f3(u16 c, float out[3]) {
    out[0] = (float)(c & 0x1Fu) / 31.0f;
    out[1] = (float)((c >> 5) & 0x1Fu) / 31.0f;
    out[2] = (float)((c >> 10) & 0x1Fu) / 31.0f;
}

static Ds3dMat4 mtx44_to_ds3d(const MtxFx44 *m) {
    Ds3dMat4 r;
    for (int row = 0; row < 4; ++row) {
        for (int col = 0; col < 4; ++col) {
            r.m[row * 4 + col] = fx32_to_f(m->m[row][col]);
        }
    }
    return r;
}

static Ds3dMat4 mtx43_to_ds3d(const MtxFx43 *m) {
    Ds3dMat4 r;
    ds3d_mat4_identity(&r);
    /* Nitro MtxFx43 is row-major 4x3 (rows 0..2 = rotation/scale, row 3 = translation). */
    r.m[0]  = fx32_to_f(m->m[0][0]); r.m[1]  = fx32_to_f(m->m[0][1]); r.m[2]  = fx32_to_f(m->m[0][2]);
    r.m[4]  = fx32_to_f(m->m[1][0]); r.m[5]  = fx32_to_f(m->m[1][1]); r.m[6]  = fx32_to_f(m->m[1][2]);
    r.m[8]  = fx32_to_f(m->m[2][0]); r.m[9]  = fx32_to_f(m->m[2][1]); r.m[10] = fx32_to_f(m->m[2][2]);
    r.m[12] = fx32_to_f(m->m[3][0]); r.m[13] = fx32_to_f(m->m[3][1]); r.m[14] = fx32_to_f(m->m[3][2]);
    return r;
}

void G3_MtxMode(GXMtxMode mode) {
    ds3d_get_context()->mtx_mode = mode;
}

void G3_PushMtx(void) {
    Ds3dContext *c = ds3d_get_context();
    if (c->mtx_mode == GX_MTXMODE_PROJECTION) {
        if (c->proj_sp < 1) c->proj_stack[c->proj_sp++] = c->proj_mtx;
    } else if (c->mtx_mode == GX_MTXMODE_POSITION || c->mtx_mode == GX_MTXMODE_POSITION_VECTOR) {
        if (c->pos_sp < DS3D_MTX_STACK_SIZE) {
            c->pos_stack[c->pos_sp] = c->pos_mtx;
            c->vec_stack[c->pos_sp] = c->vec_mtx;
            c->pos_sp++;
        }
    }
}

void G3_PopMtx(int num) {
    Ds3dContext *c = ds3d_get_context();
    if (c->mtx_mode == GX_MTXMODE_PROJECTION) {
        if (c->proj_sp > 0) {
            c->proj_mtx = c->proj_stack[--c->proj_sp];
            c->mvp_dirty = true;
        }
    } else if (c->mtx_mode == GX_MTXMODE_POSITION || c->mtx_mode == GX_MTXMODE_POSITION_VECTOR) {
        if (c->pos_sp <= 0 && num >= 0) return;
        c->pos_sp -= num;
        if (c->pos_sp < 0) c->pos_sp = 0;
        if (c->pos_sp >= DS3D_MTX_STACK_SIZE) c->pos_sp = DS3D_MTX_STACK_SIZE - 1;
        c->pos_mtx = c->pos_stack[c->pos_sp];
        c->vec_mtx = c->vec_stack[c->pos_sp];
        c->mvp_dirty = true;
    }
}

void G3_StoreMtx(int num) {
    Ds3dContext *c = ds3d_get_context();
    if (num >= 0 && num < DS3D_MTX_STACK_SIZE) {
        c->pos_stack[num] = c->pos_mtx;
        c->vec_stack[num] = c->vec_mtx;
    }
}

void G3_RestoreMtx(int num) {
    Ds3dContext *c = ds3d_get_context();
    if (num >= 0 && num < DS3D_MTX_STACK_SIZE) {
        c->pos_mtx = c->pos_stack[num];
        c->vec_mtx = c->vec_stack[num];
        c->mvp_dirty = true;
    }
}

void G3_Identity(void) {
    Ds3dContext *c = ds3d_get_context();
    switch (c->mtx_mode) {
    case GX_MTXMODE_PROJECTION:
        ds3d_mat4_identity(&c->proj_mtx);
        c->mvp_dirty = true;
        break;
    case GX_MTXMODE_POSITION:
        ds3d_mat4_identity(&c->pos_mtx);
        c->mvp_dirty = true;
        break;
    case GX_MTXMODE_POSITION_VECTOR:
        ds3d_mat4_identity(&c->pos_mtx);
        ds3d_mat4_identity(&c->vec_mtx);
        c->mvp_dirty = true;
        break;
    case GX_MTXMODE_TEXTURE:
        ds3d_mat4_identity(&c->tex_mtx);
        break;
    }
}

void G3_LoadMtx44(const MtxFx44 *m) {
    if (!m) return;
    Ds3dContext *c = ds3d_get_context();
    Ds3dMat4 dm = mtx44_to_ds3d(m);
    if (c->mtx_mode == GX_MTXMODE_PROJECTION) {
        c->proj_mtx = dm;
        c->mvp_dirty = true;
    } else if (c->mtx_mode == GX_MTXMODE_TEXTURE) {
        c->tex_mtx = dm;
    } else {
        c->pos_mtx = dm;
        if (c->mtx_mode == GX_MTXMODE_POSITION_VECTOR) c->vec_mtx = dm;
        c->mvp_dirty = true;
    }
}

void G3_LoadMtx43(const MtxFx43 *m) {
    if (!m) return;
    Ds3dContext *c = ds3d_get_context();
    Ds3dMat4 dm = mtx43_to_ds3d(m);
    if (c->mtx_mode == GX_MTXMODE_PROJECTION) {
        c->proj_mtx = dm;
        c->mvp_dirty = true;
    } else if (c->mtx_mode == GX_MTXMODE_TEXTURE) {
        c->tex_mtx = dm;
    } else {
        c->pos_mtx = dm;
        if (c->mtx_mode == GX_MTXMODE_POSITION_VECTOR) c->vec_mtx = dm;
        c->mvp_dirty = true;
    }
}

void G3_MultMtx44(const MtxFx44 *m) {
    if (!m) return;
    Ds3dContext *c = ds3d_get_context();
    Ds3dMat4 dm = mtx44_to_ds3d(m);
    if (c->mtx_mode == GX_MTXMODE_PROJECTION) {
        ds3d_mat4_mul(&c->proj_mtx, &c->proj_mtx, &dm);
        c->mvp_dirty = true;
    } else if (c->mtx_mode == GX_MTXMODE_TEXTURE) {
        ds3d_mat4_mul(&c->tex_mtx, &c->tex_mtx, &dm);
    } else {
        ds3d_mat4_mul(&c->pos_mtx, &c->pos_mtx, &dm);
        if (c->mtx_mode == GX_MTXMODE_POSITION_VECTOR) {
            ds3d_mat4_mul(&c->vec_mtx, &c->vec_mtx, &dm);
        }
        c->mvp_dirty = true;
    }
}

void G3_MultMtx43(const MtxFx43 *m) {
    if (!m) return;
    Ds3dContext *c = ds3d_get_context();
    Ds3dMat4 dm = mtx43_to_ds3d(m);
    if (c->mtx_mode == GX_MTXMODE_PROJECTION) {
        ds3d_mat4_mul(&c->proj_mtx, &c->proj_mtx, &dm);
        c->mvp_dirty = true;
    } else if (c->mtx_mode == GX_MTXMODE_TEXTURE) {
        ds3d_mat4_mul(&c->tex_mtx, &c->tex_mtx, &dm);
    } else {
        ds3d_mat4_mul(&c->pos_mtx, &c->pos_mtx, &dm);
        if (c->mtx_mode == GX_MTXMODE_POSITION_VECTOR) {
            ds3d_mat4_mul(&c->vec_mtx, &c->vec_mtx, &dm);
        }
        c->mvp_dirty = true;
    }
}

void G3_Scale(fx32 x, fx32 y, fx32 z) {
    Ds3dContext *c = ds3d_get_context();
    Ds3dMat4 s;
    ds3d_mat4_identity(&s);
    s.m[0] = fx32_to_f(x);
    s.m[5] = fx32_to_f(y);
    s.m[10] = fx32_to_f(z);
    if (c->mtx_mode == GX_MTXMODE_PROJECTION) {
        ds3d_mat4_mul(&c->proj_mtx, &c->proj_mtx, &s);
        c->mvp_dirty = true;
    } else if (c->mtx_mode == GX_MTXMODE_TEXTURE) {
        ds3d_mat4_mul(&c->tex_mtx, &c->tex_mtx, &s);
    } else {
        ds3d_mat4_mul(&c->pos_mtx, &c->pos_mtx, &s);
        c->mvp_dirty = true;
    }
}

void G3_Translate(fx32 x, fx32 y, fx32 z) {
    Ds3dContext *c = ds3d_get_context();
    Ds3dMat4 t;
    ds3d_mat4_identity(&t);
    t.m[12] = fx32_to_f(x);
    t.m[13] = fx32_to_f(y);
    t.m[14] = fx32_to_f(z);
    if (c->mtx_mode == GX_MTXMODE_PROJECTION) {
        ds3d_mat4_mul(&c->proj_mtx, &c->proj_mtx, &t);
        c->mvp_dirty = true;
    } else if (c->mtx_mode == GX_MTXMODE_TEXTURE) {
        ds3d_mat4_mul(&c->tex_mtx, &c->tex_mtx, &t);
    } else {
        ds3d_mat4_mul(&c->pos_mtx, &c->pos_mtx, &t);
        c->mvp_dirty = true;
    }
}

void G3_PerspectiveW(fx32 fovySin, fx32 fovyCos, fx32 aspect, fx32 n, fx32 f, fx32 scaleW, BOOL draw) {
    (void)scaleW;
    Ds3dContext *c = ds3d_get_context();
    float s = fx32_to_f(fovySin);
    float co = fx32_to_f(fovyCos);
    float asp = fx32_to_f(aspect);
    if (c->aspect_override > 0.0f) {
        asp = c->aspect_override;
    }
    if (fabsf(s) < 1e-6f || fabsf(asp) < 1e-6f) return;
    float fn = fx32_to_f(n);
    float ff = fx32_to_f(f);
    if (fabsf(ff - fn) < 1e-6f) return;

    float cot = co / s;
    Ds3dMat4 p;
    memset(&p, 0, sizeof(p));
    p.m[0]  = cot / asp;
    p.m[5]  = cot;
    p.m[10] = -(ff + fn) / (ff - fn);
    p.m[11] = -1.0f;
    p.m[14] = -(2.0f * ff * fn) / (ff - fn);

    if (draw) {
        c->mtx_mode = GX_MTXMODE_PROJECTION;
        c->proj_mtx = p;
        c->mvp_dirty = true;
    }
}

void G3_OrthoW(fx32 t, fx32 b, fx32 l, fx32 r, fx32 n, fx32 f, fx32 scaleW, BOOL draw) {
    (void)scaleW;
    Ds3dContext *c = ds3d_get_context();
    float ft = fx32_to_f(t), fb = fx32_to_f(b);
    float fl = fx32_to_f(l), fr = fx32_to_f(r);
    float fn = fx32_to_f(n), ff = fx32_to_f(f);
    if (fabsf(fr - fl) < 1e-6f || fabsf(ft - fb) < 1e-6f || fabsf(ff - fn) < 1e-6f) return;

    Ds3dMat4 p;
    memset(&p, 0, sizeof(p));
    p.m[0]  = 2.0f / (fr - fl);
    p.m[5]  = 2.0f / (ft - fb);
    p.m[10] = -2.0f / (ff - fn);
    p.m[12] = -(fr + fl) / (fr - fl);
    p.m[13] = -(ft + fb) / (ft - fb);
    p.m[14] = -(ff + fn) / (ff - fn);
    p.m[15] = 1.0f;
    if (draw) {
        c->mtx_mode = GX_MTXMODE_PROJECTION;
        c->proj_mtx = p;
        c->mvp_dirty = true;
    }
}

void G3_LookAt(const VecFx32 *camPos, const VecFx32 *camUp, const VecFx32 *target, MtxFx43 *mtx) {
    if (!camPos || !camUp || !target) return;
    float ex = fx32_to_f(camPos->x), ey = fx32_to_f(camPos->y), ez = fx32_to_f(camPos->z);
    float tx = fx32_to_f(target->x), ty = fx32_to_f(target->y), tz = fx32_to_f(target->z);
    float ux = fx32_to_f(camUp->x),  uy = fx32_to_f(camUp->y),  uz = fx32_to_f(camUp->z);

    float fx = ex - tx, fy = ey - ty, fz = ez - tz;
    float flen = sqrtf(fx * fx + fy * fy + fz * fz);
    if (flen < 1e-6f) return;
    fx /= flen; fy /= flen; fz /= flen;

    float sx = uy * fz - uz * fy;
    float sy = uz * fx - ux * fz;
    float sz = ux * fy - uy * fx;
    float slen = sqrtf(sx * sx + sy * sy + sz * sz);
    if (slen < 1e-6f) return;
    sx /= slen; sy /= slen; sz /= slen;

    float vx = fy * sz - fz * sy;
    float vy = fz * sx - fx * sz;
    float vz = fx * sy - fy * sx;

    Ds3dMat4 m;
    ds3d_mat4_identity(&m);
    m.m[0] = sx; m.m[4] = sy; m.m[8]  = sz; m.m[12] = -(sx * ex + sy * ey + sz * ez);
    m.m[1] = vx; m.m[5] = vy; m.m[9]  = vz; m.m[13] = -(vx * ex + vy * ey + vz * ez);
    m.m[2] = fx; m.m[6] = fy; m.m[10] = fz; m.m[14] = -(fx * ex + fy * ey + fz * ez);

    Ds3dContext *c = ds3d_get_context();
    c->pos_mtx = m;
    c->mvp_dirty = true;
    if (mtx) {
        mtx->m[0][0] = (fx32)(m.m[0] * 4096.0f);  mtx->m[0][1] = (fx32)(m.m[1] * 4096.0f);  mtx->m[0][2] = (fx32)(m.m[2] * 4096.0f);
        mtx->m[1][0] = (fx32)(m.m[4] * 4096.0f);  mtx->m[1][1] = (fx32)(m.m[5] * 4096.0f);  mtx->m[1][2] = (fx32)(m.m[6] * 4096.0f);
        mtx->m[2][0] = (fx32)(m.m[8] * 4096.0f);  mtx->m[2][1] = (fx32)(m.m[9] * 4096.0f);  mtx->m[2][2] = (fx32)(m.m[10] * 4096.0f);
        mtx->m[3][0] = (fx32)(m.m[12] * 4096.0f); mtx->m[3][1] = (fx32)(m.m[13] * 4096.0f); mtx->m[3][2] = (fx32)(m.m[14] * 4096.0f);
    }
}

void G3_Begin(GXBegin primitive) {
    Ds3dContext *c = ds3d_get_context();
    c->in_begin = true;
    c->prim_type = primitive;
    c->prim_count = 0;
    c->strip_parity = 0;
}

void G3_End(void) {
    ds3d_get_context()->in_begin = false;
}

static void emit_triangle(Ds3dContext *c, const Ds3dVertex *a, const Ds3dVertex *b, const Ds3dVertex *d) {
    if (c->triangle_count >= DS3D_MAX_TRIANGLES) return;
    Ds3dTriangle *t = &c->triangles[c->triangle_count++];
    t->v[0] = *a;
    t->v[1] = *b;
    t->v[2] = *d;
    t->cull_mode = c->cull_mode;
    t->poly_mode = c->poly_mode;
    t->polygon_id = c->polygon_id;
    t->tex_fmt = c->tex_fmt;
    t->tex_addr = c->tex_addr;
    t->pltt_addr = c->pltt_addr;
    t->tex_w = c->tex_w;
    t->tex_h = c->tex_h;
    t->pltt0_transparent = c->pltt0_transparent;
}

void G3_Vtx(fx16 x, fx16 y, fx16 z) {
    Ds3dContext *c = ds3d_get_context();
    if (!c->in_begin) return;

    if (c->mvp_dirty) {
        ds3d_mat4_mul(&c->mvp_mtx, &c->proj_mtx, &c->pos_mtx);
        c->mvp_dirty = false;
    }

    float clip[4];
    ds3d_mat4_mul_vec4(&c->mvp_mtx, fx16_to_f(x), fx16_to_f(y), fx16_to_f(z), 1.0f, clip);

    Ds3dVertex v;
    v.x = clip[0]; v.y = clip[1]; v.z = clip[2]; v.w = clip[3];
    v.r = c->cur_r; v.g = c->cur_g; v.b = c->cur_b; v.a = c->poly_alpha;
    v.u = c->cur_u; v.v = c->cur_v;

    if (c->prim_type == GX_BEGIN_TRIANGLES) {
        c->prim_buf[c->prim_count++] = v;
        if (c->prim_count == 3) {
            emit_triangle(c, &c->prim_buf[0], &c->prim_buf[1], &c->prim_buf[2]);
            c->prim_count = 0;
        }
    } else if (c->prim_type == GX_BEGIN_QUADS) {
        c->prim_buf[c->prim_count++] = v;
        if (c->prim_count == 4) {
            emit_triangle(c, &c->prim_buf[0], &c->prim_buf[1], &c->prim_buf[2]);
            emit_triangle(c, &c->prim_buf[0], &c->prim_buf[2], &c->prim_buf[3]);
            c->prim_count = 0;
        }
    } else if (c->prim_type == GX_BEGIN_TRIANGLE_STRIP) {
        if (c->prim_count < 3) {
            c->prim_buf[c->prim_count++] = v;
            if (c->prim_count == 3) {
                emit_triangle(c, &c->prim_buf[0], &c->prim_buf[1], &c->prim_buf[2]);
                c->strip_parity = 1;
            }
        } else {
            c->prim_buf[0] = c->prim_buf[1];
            c->prim_buf[1] = c->prim_buf[2];
            c->prim_buf[2] = v;
            if (c->strip_parity & 1) {
                emit_triangle(c, &c->prim_buf[1], &c->prim_buf[0], &c->prim_buf[2]);
            } else {
                emit_triangle(c, &c->prim_buf[0], &c->prim_buf[1], &c->prim_buf[2]);
            }
            c->strip_parity ^= 1;
        }
    } else if (c->prim_type == GX_BEGIN_QUAD_STRIP) {
        if (c->prim_count < 4) {
            c->prim_buf[c->prim_count++] = v;
            if (c->prim_count == 4) {
                emit_triangle(c, &c->prim_buf[0], &c->prim_buf[1], &c->prim_buf[3]);
                emit_triangle(c, &c->prim_buf[0], &c->prim_buf[3], &c->prim_buf[2]);
            }
        } else {
            c->prim_buf[0] = c->prim_buf[2];
            c->prim_buf[1] = c->prim_buf[3];
            c->prim_buf[2] = v;
            c->prim_count = 3;
        }
    }
}

void G3_Vtx10(fx16 x, fx16 y, fx16 z) {
    G3_Vtx(x, y, z);
}

void G3_Normal(fx16 x, fx16 y, fx16 z) {
    Ds3dContext *c = ds3d_get_context();
    float nx = fx16_to_f(x), ny = fx16_to_f(y), nz = fx16_to_f(z);
    c->cur_nx = nx; c->cur_ny = ny; c->cur_nz = nz;

    /* Evaluate DS directional lighting equations */
    float r = c->mat_emi[0];
    float g = c->mat_emi[1];
    float b = c->mat_emi[2];

    for (int i = 0; i < 4; ++i) {
        if ((c->light_mask & (1 << i)) == 0) continue;
        float dot = -(nx * c->lights[i].dx + ny * c->lights[i].dy + nz * c->lights[i].dz);
        if (dot < 0.0f) dot = 0.0f;
        r += c->lights[i].r * (c->mat_diff[0] * dot + c->mat_amb[0]);
        g += c->lights[i].g * (c->mat_diff[1] * dot + c->mat_amb[1]);
        b += c->lights[i].b * (c->mat_diff[2] * dot + c->mat_amb[2]);
    }
    if (r > 1.0f) r = 1.0f;
    if (g > 1.0f) g = 1.0f;
    if (b > 1.0f) b = 1.0f;
    c->cur_r = r; c->cur_g = g; c->cur_b = b;
}

void G3_Color(u16 rgb555) {
    Ds3dContext *c = ds3d_get_context();
    float rgb[3];
    rgb555_to_f3(rgb555, rgb);
    c->cur_r = rgb[0]; c->cur_g = rgb[1]; c->cur_b = rgb[2];
}

void G3_TexCoord(fx32 s, fx32 t) {
    Ds3dContext *c = ds3d_get_context();
    float w = (c->tex_w > 0) ? (float)c->tex_w : 1.0f;
    float h = (c->tex_h > 0) ? (float)c->tex_h : 1.0f;
    c->cur_u = fx32_to_f(s) / w;
    c->cur_v = fx32_to_f(t) / h;
}

void G3_PolygonAttr(int lightMask, GXPolygonMode polyMode, GXCull cullMode,
                    int polygonID, int alpha, int misc) {
    (void)misc;
    Ds3dContext *c = ds3d_get_context();
    c->light_mask = lightMask & 0x0F;
    c->poly_mode = polyMode;
    c->cull_mode = cullMode;
    c->polygon_id = polygonID & 0x3F;
    c->poly_alpha = (float)(alpha & 0x1F) / 31.0f;
}

void G3_TexImageParam(GXTexFmt texFmt, int repeat, int flip,
                      int width, int height, int pltt0Transparent, u32 texAddr) {
    (void)repeat;
    (void)flip;
    Ds3dContext *c = ds3d_get_context();
    c->tex_fmt = texFmt;
    c->tex_w = width;
    c->tex_h = height;
    c->pltt0_transparent = (pltt0Transparent != 0);
    c->tex_addr = texAddr;
}

void G3_TexPlttBase(u32 addr, GXTexFmt texFmt) {
    (void)texFmt;
    ds3d_get_context()->pltt_addr = addr;
}

void G3_MaterialColorDiffAmb(u16 diffuse, u16 ambient, BOOL IsSetVtxColor) {
    Ds3dContext *c = ds3d_get_context();
    rgb555_to_f3(diffuse, c->mat_diff);
    rgb555_to_f3(ambient, c->mat_amb);
    if (IsSetVtxColor) {
        c->cur_r = c->mat_diff[0];
        c->cur_g = c->mat_diff[1];
        c->cur_b = c->mat_diff[2];
    }
}

void G3_MaterialColorSpecEmi(u16 specular, u16 emission, BOOL IsShininess) {
    (void)IsShininess;
    Ds3dContext *c = ds3d_get_context();
    rgb555_to_f3(specular, c->mat_spec);
    rgb555_to_f3(emission, c->mat_emi);
}

void G3_LightVector(GXLightId lightID, fx16 x, fx16 y, fx16 z) {
    Ds3dContext *c = ds3d_get_context();
    int i = (int)lightID & 3;
    c->lights[i].dx = fx16_to_f(x);
    c->lights[i].dy = fx16_to_f(y);
    c->lights[i].dz = fx16_to_f(z);
}

void G3_LightColor(GXLightId lightID, u16 rgb555) {
    Ds3dContext *c = ds3d_get_context();
    int i = (int)lightID & 3;
    float rgb[3];
    rgb555_to_f3(rgb555, rgb);
    c->lights[i].r = rgb[0];
    c->lights[i].g = rgb[1];
    c->lights[i].b = rgb[2];
}

void G3X_SetClearColor(u16 rgb555, int alpha, int depth, int polygonID, BOOL fog) {
    (void)polygonID;
    (void)fog;
    Ds3dContext *c = ds3d_get_context();
    uint8_t a8 = (uint8_t)(((alpha & 0x1F) * 255) / 31);
    c->clear_rgba = ds2d_rgb555_to_rgba8888(rgb555, a8);
    c->clear_depth = (float)(depth & 0x7FFF) / 32767.0f;
}

void G3X_SetToonTable(const u16 *rgb555_table32) {
    if (!rgb555_table32) return;
    memcpy(ds3d_get_context()->toon_table, rgb555_table32, sizeof(u16) * 32u);
}

void G3X_SetEdgeColorTable(const u16 *rgb555_table8) {
    if (!rgb555_table8) return;
    memcpy(ds3d_get_context()->edge_table, rgb555_table8, sizeof(u16) * 8u);
}

void G3X_AlphaTest(BOOL enable, int ref) {
    Ds3dContext *c = ds3d_get_context();
    c->alpha_test = (enable != FALSE);
    c->alpha_ref = ref & 0x1F;
}

void G3X_AlphaBlend(BOOL enable) {
    ds3d_get_context()->alpha_blend = (enable != FALSE);
}

void G3X_AntiAlias(BOOL enable) {
    ds3d_get_context()->anti_alias = (enable != FALSE);
}

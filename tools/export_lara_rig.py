#!/usr/bin/env python3
"""Export Lara's 62-bone rig, mesh, textures, and decoded animations to build/lara_rig.bin."""

import math
import os
import struct
import zlib

from export_paris1 import decode_bgra8888, decode_dxt1, decode_dxt3

GMX_PATH = (
    "/Users/lawrencemichael/.wine/drive_c/GOG Games/"
    "Tomb Raider - The Angel of Darkness/app/Data/Maps/PARIS1.GMX.CLZ"
)
OUT_PATH = "build/lara_rig.bin"
ANIM_INDICES = [69, 355, 405]  # LARA_ST_LOOK (idle), LARA_WALK, LARA_RUN


def eval_channel(a1, cp, n_frames):
    """Evaluate a segmented keyframe channel across frames 0..n_frames-1."""
    out = [0] * n_frames
    if cp >= len(a1) - 6:
        return out
    p = cp
    start_f = 0
    while start_f < n_frames and p + 6 <= len(a1):
        end_f, ctype = struct.unpack_from("<HH", a1, p)
        p += 4
        if end_f >= n_frames:
            end_f = n_frames - 1
        if end_f < start_f:
            break
        kind = ctype & 0xFF
        span = end_f - start_f + 1
        if kind in (0x0A, 0x01, 0x00):
            val = struct.unpack_from("<h", a1, p)[0]
            p += 2
            for f in range(start_f, end_f + 1):
                out[f] = val
        elif kind in (0x0C, 0x04) and p + span * 2 <= len(a1):
            vals = struct.unpack_from(f"<{span}h", a1, p)
            p += span * 2
            for k, v in enumerate(vals):
                out[start_f + k] = v
        else:
            v0 = struct.unpack_from("<h", a1, p)[0]
            p += 2
            for f in range(start_f, end_f + 1):
                out[f] = v0
        if end_f >= n_frames - 1:
            break
        start_f = end_f + 1
    return out


def decode_anim(a1, anim_idx, n_rig_bones):
    off = struct.unpack_from("<I", a1, 0x18 + anim_idx * 4)[0]
    u = struct.unpack_from("<17I", a1, off + 64)
    base, n_frames, n_bones = u[0], u[10], u[11]
    frames = []  # [f][b] = (tx, ty, tz, qx, qy, qz, qw)
    for f in range(n_frames):
        frames.append([(0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 1.0)] * n_rig_bones)

    for b in range(min(n_bones, n_rig_bones)):
        ptr, flg = struct.unpack_from("<II", a1, base + 0x10 + b * 8)
        nxt_ptr = struct.unpack_from("<I", a1, base + 0x10 + (b + 1) * 8)[0] if b + 1 < n_bones else (ptr + 16)
        n_ch = max(4, min(7, (nxt_ptr - ptr) // 4))
        ch_ptrs = struct.unpack_from(f"<{n_ch}I", a1, ptr)
        ch_data = [eval_channel(a1, cp, n_frames) for cp in ch_ptrs]
        for f in range(n_frames):
            vals = [ch[f] for ch in ch_data]
            tx, ty, tz = 0.0, 0.0, 0.0
            if b == 0 and n_ch == 7:
                tx, ty, tz = vals[0] / 16.0, vals[1] / 16.0, vals[2] / 16.0
                qx, qy, qz, qw = vals[3], vals[4], vals[5], vals[6]
            elif n_ch == 5 and vals[3] == 255:
                qx, qy, qz, qw = vals[0], vals[1], vals[2], vals[4]
            else:
                qx, qy, qz, qw = vals[-4], vals[-3], vals[-2], vals[-1]
            qx /= 16384.0
            qy /= 16384.0
            qz /= 16384.0
            qw /= 16384.0
            ql = math.sqrt(qx * qx + qy * qy + qz * qz + qw * qw)
            if ql > 1e-5:
                qx, qy, qz, qw = qx / ql, qy / ql, qz / ql, qw / ql
            else:
                qx, qy, qz, qw = 0.0, 0.0, 0.0, 1.0
            frames[f][b] = (tx, ty, tz, qx, qy, qz, qw)
    return n_frames, frames


def main():
    raw = open(GMX_PATH, "rb").read()
    dec = zlib.decompress(raw[4:])

    _, o20, s20 = struct.unpack_from("<III", dec, 8 + 20 * 12)
    c20 = dec[0x800 + o20 : 0x800 + o20 + s20]
    bone_cnt = struct.unpack_from("<I", c20, 20)[0]
    skel_off = struct.unpack_from("<I", c20, 8)[0]
    tex_sec_off = struct.unpack_from("<I", c20, 4)[0]
    mesh_off = struct.unpack_from("<I", c20, 16)[0]

    # 1. Bones: local_pos, world_bind_pos, inv_bind_mat, parent_idx
    wpos, lpos, inv_mats = [], [], []
    for b in range(bone_cnt):
        bo = skel_off + b * 0x1C0
        lx, ly, lz = struct.unpack_from("<3f", c20, bo + 0x80)
        m = struct.unpack_from("<16f", c20, bo + 0x90)
        inv_mats.append(m)
        tx, ty, tz = m[12], m[13], m[14]
        wx = -(tx * m[0] + ty * m[1] + tz * m[2])
        wy = -(tx * m[4] + ty * m[5] + tz * m[6])
        wz = -(tx * m[8] + ty * m[9] + tz * m[10])
        wpos.append((wx, wy, wz))
        lpos.append((lx, ly, lz))

    parents = [-1]
    for b in range(1, bone_cnt):
        px = wpos[b][0] - lpos[b][0]
        py = wpos[b][1] - lpos[b][1]
        pz = wpos[b][2] - lpos[b][2]
        best_p, best_d = 0, 1e18
        for p in range(b):
            d = (wpos[p][0] - px) ** 2 + (wpos[p][1] - py) ** 2 + (wpos[p][2] - pz) ** 2
            if d < best_d:
                best_d = d
                best_p = p
        parents.append(best_p)

    # 2. Textures & materials
    mat_cnt = struct.unpack_from("<I", c20, tex_sec_off)[0]
    tpos = tex_sec_off + 4 + mat_cnt * 24
    tex_cnt = struct.unpack_from("<I", c20, tpos)[0]
    tpos += 4
    mats = []
    for i in range(mat_cnt):
        m = struct.unpack_from("<6i", c20, tex_sec_off + 4 + i * 24)
        mats.append(m[2] if 0 <= m[2] < tex_cnt else 0)
    texs = []
    for i in range(tex_cnt):
        fourcc, _, _, _, w, h, sz = struct.unpack_from("<7I", c20, tpos)
        blob = c20[tpos + 28 : tpos + 28 + sz]
        tpos += 28 + sz
        if fourcc == 0x31545844:
            rgba = decode_dxt1(blob, w, h)
        elif fourcc == 0x33545844:
            rgba = decode_dxt3(blob, w, h)
        elif fourcc == 0x15:
            rgba = decode_bgra8888(blob, w, h)
        else:
            rgba = bytes([255, 0, 255, 255] * (w * h))
        texs.append((w, h, rgba))

    # 3. Vertices (skinned body + HEAD rigid 53..58)
    verts = []   # (x0,y0,z0, x1,y1,z1, nx,ny,nz, w0, u, v, b0, b1)
    indices = []
    batches = []  # (tex_id, first_idx, idx_cnt)

    lv_cnt = struct.unpack_from("<I", c20, mesh_off + 12)[0]
    lv_off = mesh_off + 16
    for vi in range(lv_cnt):
        vo = lv_off + vi * 38
        vals = struct.unpack_from("<19h", c20, vo)
        b_raw = struct.unpack_from("<H", c20, vo + 32)[0]
        b0 = min(b_raw & 0xFF, bone_cnt - 1)
        b1 = min((b_raw >> 8) & 0xFF, bone_cnt - 1)
        verts.append((
            vals[0] / 16.0, vals[1] / 16.0, vals[2] / 16.0,
            vals[3] / 16.0, vals[4] / 16.0, vals[5] / 16.0,
            vals[6] / 32767.0, vals[7] / 32767.0, vals[8] / 32767.0,
            vals[15] / 32767.0, vals[17] / 32767.0, vals[18] / 32767.0,
            b0, b1
        ))

    li_off = lv_off + lv_cnt * 38
    li_cnt = struct.unpack_from("<I", c20, li_off)[0]
    l_idx = struct.unpack_from(f"<{li_cnt}H", c20, li_off + 4)
    lb_off = li_off + 4 + li_cnt * 2
    lb_cnt = struct.unpack_from("<I", c20, lb_off)[0]
    for bi in range(lb_cnt):
        w0, w1, w2 = struct.unpack_from("<3I", c20, lb_off + 4 + bi * 12)
        idx_cnt = (w0 >> 16) & 0xFFFF
        start_idx = w1 & 0xFFFF
        lmat = (w1 >> 16) & 0xFFFF
        ptype = (w2 >> 16) & 0xFFFF
        if idx_cnt < 3 or lmat >= mat_cnt or ptype != 5:
            continue
        first_out = len(indices)
        for k in range(idx_cnt - 2):
            a, b, c = l_idx[start_idx + k], l_idx[start_idx + k + 1], l_idx[start_idx + k + 2]
            if a == b or b == c or a == c:
                continue
            indices.extend((a, c, b) if (k & 1) else (a, b, c))
        if len(indices) > first_out:
            batches.append((mats[lmat], first_out, len(indices) - first_out))

    # HEAD rigid submeshes 53..58
    rpos = lb_off + 4 + lb_cnt * 12 + 4
    for si in range(61):
        _, _, _, bone_id, _, rv_cnt = struct.unpack_from("<6i", c20, rpos)
        rv_off = rpos + 24
        ri_off = rv_off + rv_cnt * 19
        ri_cnt = struct.unpack_from("<I", c20, ri_off)[0]
        rb_off = ri_off + 4 + ri_cnt * 2
        rb_cnt = struct.unpack_from("<I", c20, rb_off)[0]
        if bone_id == 13 and 53 <= si <= 58:
            vbase = len(verts)
            for vi in range(rv_cnt):
                vo = rv_off + vi * 19
                x0, y0, z0 = struct.unpack_from("<3h", c20, vo)
                nb0, nb1, nb2 = struct.unpack_from("<3b", c20, vo + 6)
                tu, tv = struct.unpack_from("<2h", c20, vo + 15)
                verts.append((
                    x0 / 16.0, y0 / 16.0, z0 / 16.0,
                    x0 / 16.0, y0 / 16.0, z0 / 16.0,
                    nb0 / 127.0, nb1 / 127.0, nb2 / 127.0,
                    1.0, tu / 32767.0, tv / 32767.0,
                    13, 13
                ))
            r_idx = struct.unpack_from(f"<{ri_cnt}H", c20, ri_off + 4)
            for bi in range(rb_cnt):
                w0, w1, w2 = struct.unpack_from("<3I", c20, rb_off + 4 + bi * 12)
                idx_cnt = (w0 >> 16) & 0xFFFF
                start_idx = w1 & 0xFFFF
                lmat = (w1 >> 16) & 0xFFFF
                ptype = (w2 >> 16) & 0xFFFF
                if idx_cnt < 3 or lmat >= mat_cnt or ptype != 5:
                    continue
                first_out = len(indices)
                for k in range(idx_cnt - 2):
                    a, b, c = r_idx[start_idx + k], r_idx[start_idx + k + 1], r_idx[start_idx + k + 2]
                    if a == b or b == c or a == c:
                        continue
                    indices.extend((vbase + a, vbase + c, vbase + b) if (k & 1) else (vbase + a, vbase + b, vbase + c))
                if len(indices) > first_out:
                    batches.append((mats[lmat], first_out, len(indices) - first_out))
        rpos = rb_off + 4 + rb_cnt * 12

    # 4. Animations from entry [1]
    _, o1, s1 = struct.unpack_from("<III", dec, 8 + 1 * 12)
    a1 = dec[0x800 + o1 : 0x800 + o1 + s1]
    anims = [decode_anim(a1, idx, bone_cnt) for idx in ANIM_INDICES]

    os.makedirs("build", exist_ok=True)
    with open(OUT_PATH, "wb") as f:
        f.write(struct.pack("<6I", 0x4152414C, bone_cnt, len(texs), len(batches), len(verts), len(indices)))  # 'LARA'
        f.write(struct.pack("<I", len(anims)))
        for b in range(bone_cnt):
            f.write(struct.pack("<i3f", parents[b], lpos[b][0], lpos[b][1], lpos[b][2]))
        for w, h, rgba in texs:
            f.write(struct.pack("<2I", w, h))
            f.write(rgba)
        for tid, first_i, i_cnt in batches:
            f.write(struct.pack("<3I", tid, first_i, i_cnt))
        for v in verts:
            f.write(struct.pack("<12f2H", *v))
        f.write(struct.pack(f"<{len(indices)}I", *indices))
        for n_frames, frames in anims:
            f.write(struct.pack("<I", n_frames))
            for fr in frames:
                for b in range(bone_cnt):
                    f.write(struct.pack("<7f", *fr[b]))

    print(f"Exported {OUT_PATH}: {bone_cnt} bones, {len(verts)} verts, {len(indices)//3} tris, {len(anims)} anims ({os.path.getsize(OUT_PATH)/1024:.1f} KB)")


if __name__ == "__main__":
    main()

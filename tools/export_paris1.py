#!/usr/bin/env python3
"""Export PARIS1 rooms, materials, and decoded RGBA8888 textures from PARIS1.GMX.CLZ."""

import os
import struct
import zlib

MAPS_DIR = (
    "/Users/lawrencemichael/.wine/drive_c/GOG Games/"
    "Tomb Raider - The Angel of Darkness/app/Data/Maps"
)
GMX_FILES = ["PARIS1.GMX.CLZ"]
OUT_PATH = "build/paris1_scene.bin"
LIGHTS_OUT_PATH = "build/paris1_lights.bin"


def rgb565_to_rgba(c):
    r = ((c >> 11) & 0x1F) * 255 // 31
    g = ((c >> 5) & 0x3F) * 255 // 63
    b = (c & 0x1F) * 255 // 31
    return r, g, b


def decode_dxt1(data, w, h):
    out = bytearray(w * h * 4)
    bw = max(1, (w + 3) // 4)
    bh = max(1, (h + 3) // 4)
    off = 0
    for by in range(bh):
        for bx in range(bw):
            if off + 8 > len(data):
                break
            c0, c1, bits = struct.unpack_from("<HHI", data, off)
            off += 8
            r0, g0, b0 = rgb565_to_rgba(c0)
            r1, g1, b1 = rgb565_to_rgba(c1)
            colors = [(r0, g0, b0, 255), (r1, g1, b1, 255)]
            if c0 > c1:
                colors.append(((2 * r0 + r1) // 3, (2 * g0 + g1) // 3, (2 * b0 + b1) // 3, 255))
                colors.append(((r0 + 2 * r1) // 3, (g0 + 2 * g1) // 3, (b0 + 2 * b1) // 3, 255))
            else:
                colors.append(((r0 + r1) // 2, (g0 + g1) // 2, (b0 + b1) // 2, 255))
                colors.append((0, 0, 0, 0))
            for py in range(4):
                y = by * 4 + py
                if y >= h:
                    continue
                for px in range(4):
                    x = bx * 4 + px
                    if x >= w:
                        continue
                    code = (bits >> (2 * (py * 4 + px))) & 3
                    r, g, b, a = colors[code]
                    idx = (y * w + x) * 4
                    out[idx] = r
                    out[idx + 1] = g
                    out[idx + 2] = b
                    out[idx + 3] = a
    return bytes(out)


def decode_dxt3(data, w, h):
    out = bytearray(w * h * 4)
    bw = max(1, (w + 3) // 4)
    bh = max(1, (h + 3) // 4)
    off = 0
    for by in range(bh):
        for bx in range(bw):
            if off + 16 > len(data):
                break
            alpha_q = struct.unpack_from("<Q", data, off)[0]
            c0, c1, bits = struct.unpack_from("<HHI", data, off + 8)
            off += 16
            r0, g0, b0 = rgb565_to_rgba(c0)
            r1, g1, b1 = rgb565_to_rgba(c1)
            colors = [
                (r0, g0, b0),
                (r1, g1, b1),
                ((2 * r0 + r1) // 3, (2 * g0 + g1) // 3, (2 * b0 + b1) // 3),
                ((r0 + 2 * r1) // 3, (g0 + 2 * g1) // 3, (b0 + 2 * b1) // 3),
            ]
            for py in range(4):
                y = by * 4 + py
                if y >= h:
                    continue
                for px in range(4):
                    x = bx * 4 + px
                    if x >= w:
                        continue
                    pidx = py * 4 + px
                    code = (bits >> (2 * pidx)) & 3
                    a4 = (alpha_q >> (4 * pidx)) & 0xF
                    a = a4 * 17
                    r, g, b = colors[code]
                    idx = (y * w + x) * 4
                    out[idx] = r
                    out[idx + 1] = g
                    out[idx + 2] = b
                    out[idx + 3] = a
    return bytes(out)


def decode_bgra8888(data, w, h):
    need = w * h * 4
    out = bytearray(need)
    src = data[:need]
    for i in range(0, min(len(src), need), 4):
        out[i] = src[i + 2]
        out[i + 1] = src[i + 1]
        out[i + 2] = src[i]
        out[i + 3] = src[i + 3]
    return bytes(out)


def main():
    all_textures = []   # (w, h, has_alpha, rgba_bytes)
    all_materials = []  # (flags, global_tex_id)
    all_verts = []      # packed bytes: 8 floats (x,y,z,nx,ny,nz,u,v)
    all_indices = []    # uint32
    all_batches = []    # (global_mat_id, first_index, index_count)

    seen_rooms = set()
    seen_lights = set()
    all_lights = []
    pending_lights = []  # (rhash, px, py, pz, cr, cg, cb, r_in, r_out)

    # Load main PARIS1.GMX.CLZ, plus pull only missing room 0xF3E07424 from PARIS1C.GMX.CLZ
    sources = [("PARIS1.GMX.CLZ", None), ("PARIS1C.GMX.CLZ", {0xF3E07424})]
    for gmx_name, room_filter in sources:
        gmx_path = os.path.join(MAPS_DIR, gmx_name)
        if not os.path.exists(gmx_path):
            continue
        raw = open(gmx_path, "rb").read()
        dec = zlib.decompress(raw[4:])
        _, entry_cnt, _ = struct.unpack_from("<IHH", dec, 0)

        # Find scene graph entry (0x40666666) for room world centers & point lights
        room_world_ctr = {}
        zone_entries = []
        for ei in range(entry_cnt):
            _, o, s = struct.unpack_from("<III", dec, 8 + ei * 12)
            chunk = dec[0x800 + o : 0x800 + o + s]
            if len(chunk) >= 24 and struct.unpack_from("<I", chunk, 0)[0] == 0x40666666:
                e5_cnt = struct.unpack_from("<I", chunk, 16)[0]
                e5_offs = struct.unpack_from(f"<{e5_cnt}I", chunk, 20)
                for off in e5_offs:
                    rhash = struct.unpack_from("<I", chunk, off + 0x64)[0]
                    wc = struct.unpack_from("<3f", chunk, off + 0x70)
                    room_world_ctr[rhash] = wc
                    l_start, l_end = struct.unpack_from("<II", chunk, off + 0xC0)
                    if l_start != 0 and l_end >= l_start:
                        lp = off + l_start
                        while lp <= off + l_end:
                            px, py, pz, _ = struct.unpack_from("<4f", chunk, lp + 0x20)
                            ltype, _ = struct.unpack_from("<II", chunk, lp + 0x68)
                            cr, cg, cb, _ = struct.unpack_from("<4f", chunk, lp + 0x70)
                            r_in, r_out, _, _ = struct.unpack_from("<4f", chunk, lp + 0x80)
                            if ltype == 1 and r_out > 10.0:
                                pending_lights.append((rhash, px, py, pz, cr, cg, cb, r_in, r_out))
                            nxt = struct.unpack_from("<I", chunk, lp + 4)[0]
                            if nxt == 0:
                                break
                            lp = off + nxt
            elif len(chunk) > 2000000 and struct.unpack_from("<I", chunk, 0)[0] == 0x20:
                zone_entries.append(chunk)

        for z in zone_entries:
            u = struct.unpack_from("<5I", z, 0)
            sec1_off, sec3_off = u[1], u[3]

            mat_cnt, _, tex_cnt, _ = struct.unpack_from("<4I", z, sec1_off)
            mat_base = len(all_materials)
            tex_base = len(all_textures)

            for i in range(mat_cnt):
                m = struct.unpack_from("<6i", z, sec1_off + 16 + i * 24)
                flags = m[0]
                local_tex = m[2]
                global_tex = (tex_base + local_tex) if (0 <= local_tex < tex_cnt) else -1
                all_materials.append((flags, global_tex))

            tex_hdr_off = sec1_off + 16 + mat_cnt * 24
            tex_data_off = tex_hdr_off + tex_cnt * 40
            cur_data = tex_data_off
            for i in range(tex_cnt):
                fourcc, _, _, _, _, w, h, sz, _, _ = struct.unpack_from("<10I", z, tex_hdr_off + i * 40)
                blob = z[cur_data : cur_data + sz]
                cur_data += sz
                if fourcc == 0x31545844:  # DXT1
                    rgba = decode_dxt1(blob, w, h)
                    has_alpha = any(rgba[k + 3] < 255 for k in range(0, len(rgba), 4))
                elif fourcc == 0x33545844:  # DXT3
                    rgba = decode_dxt3(blob, w, h)
                    has_alpha = any(rgba[k + 3] < 255 for k in range(0, len(rgba), 4))
                elif fourcc == 0x15:  # A8R8G8B8
                    rgba = decode_bgra8888(blob, w, h)
                    has_alpha = any(rgba[k + 3] < 255 for k in range(0, len(rgba), 4))
                else:
                    rgba = bytes([255, 0, 255, 255] * (w * h))
                    has_alpha = False
                all_textures.append((w, h, 1 if has_alpha else 0, rgba))

            # Parse all rooms in sec3 (deduplicating by rhash)
            pos = sec3_off + 4
            room_cnt = struct.unpack_from("<I", z, sec3_off)[0]
            for _ in range(room_cnt):
                hdr = struct.unpack_from("<14I", z, pos)
                rhash = hdr[0]
                v_cnt, i_cnt, b_cnt = hdr[4], hdr[6], hdr[8]
                v_off = pos + 56
                i_off = v_off + v_cnt * 40
                b_off = i_off + i_cnt * 2
                if rhash not in seen_rooms and rhash in room_world_ctr and (room_filter is None or rhash in room_filter):
                    seen_rooms.add(rhash)
                    wx, wy, wz = room_world_ctr[rhash]
                    vert_base = len(all_verts)
                    for vi in range(v_cnt):
                        vo = v_off + vi * 40
                        vx, vy, vz, tu, tv = struct.unpack_from("<5f", z, vo)
                        vx += wx
                        vy += wy
                        vz += wz
                        nb0, nb1, nb2, _ = z[vo + 28 : vo + 32]
                        nx = (nb0 - 128) / 127.0
                        ny = (nb1 - 128) / 127.0
                        nz = (nb2 - 128) / 127.0
                        all_verts.append(
                            struct.pack(
                                "<8f",
                                vx / 1000.0, vz / 1000.0, -vy / 1000.0,
                                nx, nz, -ny,
                                tu, tv,
                            )
                        )

                    room_indices = struct.unpack_from(f"<{i_cnt}H", z, i_off)
                    for bi in range(b_cnt):
                        bo = b_off + bi * 64
                        _, idx_cnt, start_idx, local_mat, _, _, _, ptype = struct.unpack_from("<8I", z, bo)
                        if idx_cnt < 3 or local_mat >= mat_cnt:
                            continue
                        first_out = len(all_indices)
                        if ptype == 5:  # Triangle strip
                            for k in range(idx_cnt - 2):
                                a = room_indices[start_idx + k]
                                b = room_indices[start_idx + k + 1]
                                c = room_indices[start_idx + k + 2]
                                if a == b or b == c or a == c:
                                    continue
                                if k & 1:
                                    all_indices.extend((vert_base + a, vert_base + c, vert_base + b))
                                else:
                                    all_indices.extend((vert_base + a, vert_base + b, vert_base + c))
                        elif ptype == 4:  # Triangle list
                            for k in range(0, idx_cnt - 2, 3):
                                a = room_indices[start_idx + k]
                                b = room_indices[start_idx + k + 1]
                                c = room_indices[start_idx + k + 2]
                                all_indices.extend((vert_base + a, vert_base + b, vert_base + c))
                        tri_idx_cnt = len(all_indices) - first_out
                        if tri_idx_cnt > 0:
                            all_batches.append((mat_base + local_mat, first_out, tri_idx_cnt))

                pos = b_off + b_cnt * 64

            # Also export world-space static objects (doors/props) following rooms in sec3
            if room_filter is None:
                obj_cnt = struct.unpack_from("<I", z, pos)[0]
                pos += 4
                for _ in range(obj_cnt):
                    hdr = struct.unpack_from("<13I", z, pos)
                    v_cnt, i_cnt, b_cnt = hdr[3], hdr[5], hdr[7]
                    v_off = pos + 52
                    i_off = v_off + v_cnt * 40
                    b_off = i_off + i_cnt * 2
                    if v_cnt > 0 and i_cnt >= 3:
                        xs, ys, zs = [], [], []
                        for vi in range(v_cnt):
                            vx, vy, vz = struct.unpack_from("<3f", z, v_off + vi * 40)
                            xs.append(vx); ys.append(vy); zs.append(vz)
                        cx = (min(xs) + max(xs)) * 0.5 / 1000.0
                        cy = (min(ys) + max(ys)) * 0.5 / 1000.0
                        cz = (min(zs) + max(zs)) * 0.5 / 1000.0
                        if abs(cx) > 0.5 or abs(cy) > 0.5 or abs(cz) > 0.5:
                            vert_base = len(all_verts)
                            for vi in range(v_cnt):
                                vo = v_off + vi * 40
                                vx, vy, vz, tu, tv = struct.unpack_from("<5f", z, vo)
                                nb0, nb1, nb2, _ = z[vo + 28 : vo + 32]
                                nx = (nb0 - 128) / 127.0
                                ny = (nb1 - 128) / 127.0
                                nz = (nb2 - 128) / 127.0
                                all_verts.append(
                                    struct.pack(
                                        "<8f",
                                        vx / 1000.0, vz / 1000.0, -vy / 1000.0,
                                        nx, nz, -ny,
                                        tu, tv,
                                    )
                                )
                            obj_indices = struct.unpack_from(f"<{i_cnt}H", z, i_off)
                            for bi in range(b_cnt):
                                bo = b_off + bi * 64
                                _, idx_cnt, start_idx, local_mat, _, _, _, ptype = struct.unpack_from("<8I", z, bo)
                                if idx_cnt < 3 or local_mat >= mat_cnt:
                                    continue
                                first_out = len(all_indices)
                                if ptype == 5:
                                    for k in range(idx_cnt - 2):
                                        a = obj_indices[start_idx + k]
                                        b = obj_indices[start_idx + k + 1]
                                        c = obj_indices[start_idx + k + 2]
                                        if a == b or b == c or a == c:
                                            continue
                                        if k & 1:
                                            all_indices.extend((vert_base + a, vert_base + c, vert_base + b))
                                        else:
                                            all_indices.extend((vert_base + a, vert_base + b, vert_base + c))
                                elif ptype == 4:
                                    for k in range(0, idx_cnt - 2, 3):
                                        a = obj_indices[start_idx + k]
                                        b = obj_indices[start_idx + k + 1]
                                        c = obj_indices[start_idx + k + 2]
                                        all_indices.extend((vert_base + a, vert_base + b, vert_base + c))
                                tri_idx_cnt = len(all_indices) - first_out
                                if tri_idx_cnt > 0:
                                    all_batches.append((mat_base + local_mat, first_out, tri_idx_cnt))
                    pos = b_off + b_cnt * 64

    for rhash, px, py, pz, cr, cg, cb, r_in, r_out in pending_lights:
        if rhash not in seen_rooms:
            continue
        lkey = (round(px, 1), round(py, 1), round(pz, 1), round(cr, 1), round(cg, 1), round(cb, 1), round(r_out, 1))
        if lkey not in seen_lights:
            seen_lights.add(lkey)
            all_lights.append((px / 1000.0, pz / 1000.0, -py / 1000.0, cr / 128.0, cg / 128.0, cb / 128.0, r_in / 1000.0, r_out / 1000.0))

    os.makedirs("build", exist_ok=True)
    with open(LIGHTS_OUT_PATH, "wb") as lf:
        lf.write(struct.pack("<I", len(all_lights)))
        for l in all_lights:
            lf.write(struct.pack("<8f", *l))
    print(f"Exported {LIGHTS_OUT_PATH}: {len(all_lights)} unique point lights across {len(seen_rooms)} unique rooms")
    with open(OUT_PATH, "wb") as f:
        f.write(
            struct.pack(
                "<6I",
                0x53315250,  # 'PR1S'
                len(all_textures),
                len(all_materials),
                len(all_batches),
                len(all_verts),
                len(all_indices),
            )
        )
        for w, h, has_alpha, rgba in all_textures:
            f.write(struct.pack("<3I", w, h, has_alpha))
            f.write(rgba)
        for flags, gtex in all_materials:
            f.write(struct.pack("<Ii", flags, gtex))
        for m_id, first_idx, idx_cnt in all_batches:
            f.write(struct.pack("<3I", m_id, first_idx, idx_cnt))
        f.write(b"".join(all_verts))
        f.write(struct.pack(f"<{len(all_indices)}I", *all_indices))

    print(
        f"Exported {OUT_PATH}: {len(all_textures)} textures, {len(all_materials)} materials, "
        f"{len(all_batches)} batches, {len(all_verts)} verts, {len(all_indices)//3} tris "
        f"({os.path.getsize(OUT_PATH) / (1024*1024):.1f} MB)"
    )


if __name__ == "__main__":
    main()

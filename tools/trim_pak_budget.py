#!/usr/bin/env python3
"""Parallel single-generation outlier trimmer for assets/fatfish.pak:
re-encodes ONLY the heaviest MP4 clips straight from hd-dir using continuous
source #587090 premultiplied bilinear resampling & 1:1 Alpha (CRF<=63, copy Alpha),
preserving shader-aligned pm_psnr >= 23.0 dB / pm_ssim >= 0.985.
"""
from __future__ import annotations

import argparse
import concurrent.futures
import json
import os
from pathlib import Path
import struct


def repack_with_target_budget(pak_path: Path, report_path: Path, source_dir: Path, ffmpeg_bin: Path, scratch: Path, target_bytes: int, preset: int = 3):
    import sys
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import build_compact_pak as b
    import torch
    import torch.nn.functional as F

    raw = bytearray(pak_path.read_bytes())
    total_sz = len(raw)
    if total_sz <= target_bytes:
        print(json.dumps({"ok": True, "trimmed": False, "totalBytes": total_sz}))
        return

    magic, ver, n_clips, clip_off, kf_off, total_kf, trans_off, str_off, str_sz, mp4_base, man_off, man_sz = struct.unpack_from("<8s11I", raw, 0)
    assert magic == b"FFPAK001"
    man_json = json.loads(bytes(raw[man_off : man_off + man_sz]).decode("utf-8"))
    source_file_map = {c["id"]: c.get("sourceFile") for c in man_json.get("clips", []) if "id" in c}
    trim_updates = {}
    report = json.loads(report_path.read_text(encoding="utf-8"))
    crf_map = {item["id"]: item.get("crf_rgb", item.get("crf", 58)) for item in report["perClip"]}
    crf_a_map = {item["id"]: item.get("crf_alpha", 46) for item in report["perClip"]}
    psnr_map = {item["id"]: item.get("fg_psnr", 24.0) for item in report["perClip"]}

    clips_meta = []
    mp4s = []
    for i in range(n_clips):
        off = clip_off + i * 56
        fields = list(struct.unpack_from("<4I10HI2f2I", raw, off))
        id_off, id_len = fields[0], fields[1]
        cid = bytes(raw[str_off + id_off : str_off + id_off + id_len]).decode("utf-8")
        mp4_rel, mp4_sz = fields[17], fields[18]
        blob = bytes(raw[mp4_base + mp4_rel : mp4_base + mp4_rel + mp4_sz])
        mp4s.append(blob)
        clips_meta.append({
            "idx": i, "id": cid, "fields": fields,
            "rx": fields[4], "ry": fields[5], "rw": fields[6], "rh": fields[7],
            "rgb_w": fields[8], "rgb_h": fields[9], "alpha_w": fields[10], "alpha_h": fields[11],
            "n_kf": fields[13], "first_kf": fields[14],
            "mp4_sz": mp4_sz,
        })

    excess = total_sz - target_bytes
    candidates = sorted(
        [m for m in clips_meta if m["mp4_sz"] > 60000 and m["id"] not in b.CORE_TEXT_IDS and crf_map.get(m["id"], 61) < 63],
        key=lambda x: (1 if psnr_map.get(x["id"], 24.0) >= 24.2 else 0, psnr_map.get(x["id"], 24.0) - 23.0, x["mp4_sz"]),
        reverse=True,
    )
    to_trim = []
    est_saved = 0
    for m in candidates:
        to_trim.append(m)
        est_saved += max(8000, int(m["mp4_sz"] * 0.12))
        if est_saved >= excess * 1.4:
            break

    if not to_trim:
        print(json.dumps({"ok": True, "trimmed": False, "totalBytes": total_sz}))
        return

    scratch.mkdir(parents=True, exist_ok=True)
    print(json.dumps({"event": "trim-start", "excessKB": round(excess / 1024, 1), "candidates": len(to_trim)}, ensure_ascii=False), flush=True)

    def process_one(m):
        cid = m["id"]
        fkf = m["first_kf"]
        n_kf = m["n_kf"]
        src_indices = [
            struct.unpack_from("<f4H4B2BH", raw, kf_off + (fkf + k) * 20)[11]
            for k in range(n_kf)
        ]
        rgbs, alphas = b.decode_source_clip(str(ffmpeg_bin), b.resolve_source_path(source_dir, cid, source_file_map.get(cid)))
        src_h, src_w = rgbs.shape[1], rgbs.shape[2]
        scale_x = b.WIDTH // src_w
        scale_y = b.HEIGHT // src_h
        rx, ry, rw, rh = m["rx"], m["ry"], m["rw"], m["rh"]
        sx, sy, sw, sh = rx // scale_x, ry // scale_y, rw // scale_x, rh // scale_y
        rgb_w, rgb_h = m["rgb_w"], m["rgb_h"]
        area_ratio = (rw * rh) / (b.WIDTH * b.HEIGHT)

        t_rgb = torch.from_numpy(rgbs[src_indices, sy:sy+sh, sx:sx+sw, :].copy()).to(torch.float32).permute(0, 3, 1, 2)
        t_alp = torch.from_numpy(alphas[src_indices, sy:sy+sh, sx:sx+sw].copy()).to(torch.float32)
        del rgbs, alphas
        a01 = t_alp.unsqueeze(1) / 255.0
        mid_blue = torch.tensor([88.0, 112.0, 144.0], dtype=torch.float32).view(1, 3, 1, 1)
        t_comp = t_rgb * a01 + mid_blue * (1.0 - a01)
        if (rgb_h, rgb_w) == (sh, sw):
            rgb_scaled = t_comp.clamp(0, 255).round().to(torch.uint8).permute(0, 2, 3, 1).numpy()
            alp_scaled = t_alp.clamp(0, 255).round().to(torch.uint8).numpy()
        else:
            rgb_scaled = F.interpolate(t_comp, size=(rgb_h, rgb_w), mode="bilinear", align_corners=False, antialias=True).clamp(0, 255).round().to(torch.uint8).permute(0, 2, 3, 1).numpy()
            alp_scaled = F.interpolate(t_alp.unsqueeze(1), size=(rgb_h, rgb_w), mode="bilinear", align_corners=False, antialias=True).clamp(0, 255).round().to(torch.uint8).squeeze(1).numpy()

        new_crf_rgb = min(63, max(59, crf_map.get(cid, 58) + 2))
        cur_crf_alp = crf_a_map.get(cid, 46)
        raw_rgb_path = scratch / f"trim_{m['idx']:03d}.rgb.raw"
        old_mp4 = scratch / f"trim_{m['idx']:03d}.old.mp4"
        out_mp4 = scratch / f"trim_{m['idx']:03d}.mp4"
        try:
            raw_rgb_path.write_bytes(rgb_scaled.tobytes())
            old_mp4.write_bytes(mp4s[m["idx"]])
            import subprocess
            cmd = b.build_ffmpeg_dual_cmd(
                str(ffmpeg_bin), raw_rgb_path, None, old_mp4, out_mp4,
                rgb_w, rgb_h, new_crf_rgb, cur_crf_alp, preset, copy_alpha=True,
            )
            subprocess.run(cmd, check=True, capture_output=True, timeout=180)
            q = b.measure_clip_quality(str(ffmpeg_bin), cid, out_mp4, rgb_scaled, alp_scaled, rgb_w, rgb_h, area_ratio)
            mp4_b = out_mp4.read_bytes()
            return m["idx"], cid, m["mp4_sz"], mp4_b, q
        finally:
            raw_rgb_path.unlink(missing_ok=True)
            old_mp4.unlink(missing_ok=True)
            out_mp4.unlink(missing_ok=True)

    with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
        futs = [pool.submit(process_one, m) for m in to_trim]
        for fut in concurrent.futures.as_completed(futs):
            idx, cid, old_sz, new_b, q = fut.result()
            if len(new_b) < old_sz and not q["need_rgb"] and not q["need_alp"]:
                mp4s[idx] = new_b
                trim_updates[cid] = (len(new_b), min(63, max(59, crf_map.get(cid, 58) + 2)), round(q["pm_psnr"], 2), round(q["pm_ssim"], 4))
                print(json.dumps({
                    "event": "trimmed", "id": cid,
                    "oldKB": round(old_sz / 1024, 1),
                    "newKB": round(len(new_b) / 1024, 1),
                    "pm_psnr": round(q["pm_psnr"], 2),
                    "pm_ssim": round(q["pm_ssim"], 4),
                }, ensure_ascii=False), flush=True)

    new_blobs = bytearray()
    for i, m in enumerate(clips_meta):
        rel = len(new_blobs)
        blob = mp4s[i]
        new_blobs.extend(blob)
        pad = (-len(new_blobs)) % 16
        if pad:
            new_blobs.extend(b"\x00" * pad)
        fields = m["fields"]
        fields[17] = rel
        fields[18] = len(blob)
        struct.pack_into("<4I10HI2f2I", raw, clip_off + i * 56, *fields)

    out_bytes = bytes(raw[:mp4_base]) + bytes(new_blobs)
    tmp_p = pak_path.with_suffix(".pak.trim")
    tmp_p.write_bytes(out_bytes)
    os.replace(tmp_p, pak_path)
    for item in report.get("perClip", []):
        upd = trim_updates.get(item.get("id"))
        if upd:
            item["bytes"], item["crf_rgb"], item["fg_psnr"], item["fg_ssim"] = upd
            item["crf"] = item["crf_rgb"]
    if report.get("perClip"):
        report["totalBytes"] = len(out_bytes)
        report["totalMB"] = round(len(out_bytes) / 1_000_000, 3)
        report["totalMiB"] = round(len(out_bytes) / 1_048_576, 3)
        report["minPsnr"] = min(x["fg_psnr"] for x in report["perClip"])
        report["minSsim"] = min(x["fg_ssim"] for x in report["perClip"])
    tmp_rep = report_path.with_suffix(".report.trim")
    tmp_rep.write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
    os.replace(tmp_rep, report_path)
    print(json.dumps({"ok": True, "trimmed": True, "oldBytes": total_sz, "newBytes": len(out_bytes), "newMB": round(len(out_bytes) / 1_000_000, 3)}, ensure_ascii=False), flush=True)


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--pak", required=True)
    ap.add_argument("--report", required=True)
    ap.add_argument("--source-dir", "--hd-dir", dest="source_dir", required=True)
    ap.add_argument("--ffmpeg", required=True)
    ap.add_argument("--scratch", required=True)
    ap.add_argument("--target-bytes", type=int, default=11_500_000)
    ap.add_argument("--preset", type=int, default=3)
    args = ap.parse_args()
    repack_with_target_budget(
        Path(args.pak), Path(args.report), Path(args.source_dir),
        Path(args.ffmpeg), Path(args.scratch), args.target_bytes, args.preset,
    )

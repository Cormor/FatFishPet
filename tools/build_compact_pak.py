#!/usr/bin/env python3
"""Build compact arbitrary-FPS-ready FatFishPet asset container (assets/fatfish.pak).

Optimized CUDA + parallel CPU pipeline:
1. Prefetch-decode 24fps VP9/VP8-alpha *.webm sources via ffmpeg bulk pipe read.
2. Move clip frames once to CUDA for GPU-accelerated visBoxes, foreground MADs, VFR selection,
   Practical-RIFE 4.25 anti-artifact inspection, continuous #587090 premultiplied compositing,
   and single-kernel bilinear antialiased resampling.
3. Parallel SVT-AV1 10-bit RGB (enable-tf=0) + 8-bit 1:1 full-res Alpha (enable-tf=0/restoration=0)
   dual-track encode with TV->Full shader-aligned quality gates and CRF<=63 budget loop.
4. Pack into aligned binary FFPAK001 container with atomic pre-replace net size verification.
"""
from __future__ import annotations

import argparse
import concurrent.futures
import importlib.util
import json
import math
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import time

WIDTH, HEIGHT = 1280, 720
MID_BLUE = (88, 112, 144)  # #587090
FLAG_STATIC_PAIR = 1
FLAG_HAS_RIGID_BOX = 2
FLAG_SCENE_CUT_FUSE = 4

PAK_MAGIC = b"FFPAK001"
PAK_VERSION = 1

CORE_TEXT_IDS = {
    "吃白饭", "深度思考碎碎念", "待机呼吸休闲", "女仆屈膝礼仪",
    "东张西望", "写福字", "吃Token", "是啊，吃什么",
}
PAK_SAFE_TARGET_BYTES = 11_500_000
PAK_HARD_LIMIT_BYTES = 11_850_000
REPO_HARD_LIMIT_BYTES = 13_850_000


def align_up(v: int, a: int) -> int:
    return ((v + a - 1) // a) * a


def align_down(v: int, a: int) -> int:
    return (v // a) * a


def clamp_int(v: int, lo: int, hi: int) -> int:
    return max(lo, min(hi, v))


def resolve_source_path(source_dir: Path, clip_id: str, source_file: str | None = None) -> Path:
    candidates = [source_dir / f"{clip_id}.webm", source_dir / f"{clip_id}.mp4"]
    if source_file:
        sf_name = Path(source_file).name
        if sf_name:
            candidates.append(source_dir / sf_name)
            candidates.append(source_dir / f"{Path(sf_name).stem}.webm")
    for c in candidates:
        if c.is_file():
            return c
    raise FileNotFoundError(
        f"Source clip not found for {clip_id} in {source_dir}. "
        f"Obtain the 109 WebM clips from https://github.com/PC2005-cloud/dsh-pet (dsh-pet/assets/webm/)."
    )


def preflight_rebuild_env(ffmpeg_bin: str, rife_model_dir: Path) -> None:
    import torch

    if not torch.cuda.is_available():
        raise RuntimeError(
            "build_compact_pak.py requires an NVIDIA CUDA GPU and CUDA-enabled PyTorch "
            "(torch.cuda.is_available() returned False)."
        )
    if not (rife_model_dir / "IFNet_HDv3.py").is_file() or not (rife_model_dir / "flownet.pkl").is_file():
        raise FileNotFoundError(
            f"Practical-RIFE 4.25 files (IFNet_HDv3.py / flownet.pkl) not found in {rife_model_dir}."
        )
    dec_out = subprocess.run([ffmpeg_bin, "-hide_banner", "-decoders"], capture_output=True, text=True, timeout=15)
    enc_out = subprocess.run([ffmpeg_bin, "-hide_banner", "-encoders"], capture_output=True, text=True, timeout=15)
    if dec_out.returncode != 0 or "libvpx-vp9" not in dec_out.stdout:
        raise RuntimeError(f"FFmpeg at {ffmpeg_bin} must include libvpx-vp9 decoder.")
    if enc_out.returncode != 0 or "libsvtav1" not in enc_out.stdout:
        raise RuntimeError(f"FFmpeg at {ffmpeg_bin} must include libsvtav1 encoder.")


def _probe_webm_video(ffmpeg_bin: str, webm_path: Path) -> tuple[str, int, int]:
    probe = subprocess.run(
        [ffmpeg_bin, "-hide_banner", "-i", str(webm_path)],
        capture_output=True, text=True, timeout=30,
    )
    m = re.search(
        r"Stream #\d+:\d+.*?:\s*Video:\s*(vp8|vp9)\b.*?,\s*(\d{2,4})x(\d{2,4})\b",
        probe.stderr, re.IGNORECASE | re.DOTALL,
    )
    if not m:
        return "libvpx-vp9", 640, 360
    codec = m.group(1).lower()
    dec = "libvpx" if codec == "vp8" else "libvpx-vp9"
    return dec, int(m.group(2)), int(m.group(3))


def decode_source_clip(ffmpeg_bin: str, src_path: Path):
    import numpy as np

    if src_path.suffix.lower() == ".webm":
        dec, src_w, src_h = _probe_webm_video(ffmpeg_bin, src_path)
        cmd = [
            ffmpeg_bin, "-hide_banner", "-loglevel", "error",
            "-c:v", dec,
            "-i", str(src_path),
            "-an", "-f", "rawvideo", "-pix_fmt", "rgba", "pipe:1",
        ]
        proc = subprocess.run(cmd, capture_output=True, timeout=180)
        if proc.returncode != 0:
            raise RuntimeError(f"ffmpeg webm decode failed for {src_path}: {proc.stderr.decode('utf-8', 'ignore')}")
        frame_bytes = src_w * src_h * 4
        n_frames = len(proc.stdout) // frame_bytes
        if n_frames == 0 or len(proc.stdout) != n_frames * frame_bytes:
            raise RuntimeError(f"Invalid webm payload for {src_path}: {len(proc.stdout)} bytes")
        arr = np.frombuffer(proc.stdout, dtype=np.uint8).reshape((n_frames, src_h, src_w, 4))
        rgbs = np.ascontiguousarray(arr[:, :, :, :3])
        alphas = np.ascontiguousarray(arr[:, :, :, 3])
        return rgbs, alphas

    cmd = [
        ffmpeg_bin, "-hide_banner", "-loglevel", "error",
        "-i", str(src_path),
        "-an", "-f", "rawvideo", "-pix_fmt", "rgb24", "pipe:1",
    ]
    proc = subprocess.run(cmd, capture_output=True, timeout=180)
    if proc.returncode != 0:
        raise RuntimeError(f"ffmpeg decode failed for {src_path}: {proc.stderr.decode('utf-8', 'ignore')}")
    frame_bytes = 2560 * 720 * 3
    n_frames = len(proc.stdout) // frame_bytes
    if n_frames == 0 or len(proc.stdout) != n_frames * frame_bytes:
        raise RuntimeError(f"Invalid decoded frame payload for {src_path}: {len(proc.stdout)} bytes")
    arr = np.frombuffer(proc.stdout, dtype=np.uint8).reshape((n_frames, 720, 2560, 3))
    rgbs = np.ascontiguousarray(arr[:, :, :1280, :])
    alphas = np.ascontiguousarray(arr[:, :, 1280:, 0])
    return rgbs, alphas


decode_hd_clip = decode_source_clip


def analyze_and_inspect_gpu(rife_model, clip: dict, rgbs_np, alphas_np):
    import numpy as np
    import torch
    import torch.nn.functional as F

    cid = clip["id"]
    n_src, src_h, src_w = rgbs_np.shape[:3]
    scale_x = WIDTH // src_w
    scale_y = HEIGHT // src_h
    if src_w * scale_x != WIDTH or src_h * scale_y != HEIGHT:
        raise RuntimeError(f"Unsupported source dimensions {src_w}x{src_h} for {cid}")

    static_thresh = 1.6 if cid in ("睡觉-循环", "睡觉-开始", "睡觉-起来", "待机呼吸休闲", "深度思考碎碎念") else 1.2
    static_flow_thresh = 1.2 * (src_w / 640.0)

    with torch.no_grad():
        rgbs_u8 = torch.from_numpy(rgbs_np).cuda(non_blocking=False)
        alphas_u8 = torch.from_numpy(alphas_np).cuda(non_blocking=False)

        # 1. Exact ROI bounding box & per-frame visBoxes on GPU in source space (8px @ 640x360 -> 16px @ 1280x720)
        fg = alphas_u8 > 8
        any_x = fg.any(dim=1)  # [N, src_w]
        any_y = fg.any(dim=2)  # [N, src_h]
        xs = torch.arange(src_w, device="cuda", dtype=torch.int32).unsqueeze(0)
        ys = torch.arange(src_h, device="cuda", dtype=torch.int32).unsqueeze(0)
        x_min_f = torch.where(any_x, xs, src_w).min(dim=1).values
        x_max_f = torch.where(any_x, xs + 1, 0).max(dim=1).values
        y_min_f = torch.where(any_y, ys, src_h).min(dim=1).values
        y_max_f = torch.where(any_y, ys + 1, 0).max(dim=1).values

        has_fg = any_x.any(dim=1)
        x0_all = x_min_f[has_fg]
        min_x = int(x0_all.min().item()) if len(x0_all) else 0
        min_y = int(y_min_f[has_fg].min().item()) if len(x0_all) else 0
        max_x = int(x_max_f[has_fg].max().item()) if len(x0_all) else src_w
        max_y = int(y_max_f[has_fg].max().item()) if len(x0_all) else src_h

        is_native_360 = (src_w <= 700)
        pad_px = 3 if is_native_360 else 6
        roi_align = 8 if is_native_360 else 16
        min_box = 64

        sx0 = clamp_int(align_down(max(0, min_x - pad_px), roi_align), 0, max(0, src_w - min_box))
        sy0 = clamp_int(align_down(max(0, min_y - pad_px), roi_align), 0, max(0, src_h - min_box))
        sx1 = clamp_int(align_up(min(src_w, max_x + pad_px), roi_align), min(src_w, sx0 + min_box), src_w)
        sy1 = clamp_int(align_up(min(src_h, max_y + pad_px), roi_align), min(src_h, sy0 + min_box), src_h)
        sw, sh = sx1 - sx0, sy1 - sy0
        rx0, ry0, rw, rh = sx0 * scale_x, sy0 * scale_y, sw * scale_x, sh * scale_y
        roi = (rx0, ry0, rw, rh)
        area_ratio = (rw * rh) / (WIDTH * HEIGHT)
        is_particle = area_ratio > 0.72

        vis_boxes = np.zeros((n_src, 4), dtype=np.uint16)
        has_fg_np = has_fg.cpu().numpy()
        x0n = x_min_f.cpu().numpy()
        x1n = x_max_f.cpu().numpy()
        y0n = y_min_f.cpu().numpy()
        y1n = y_max_f.cpu().numpy()
        for i in range(n_src):
            if not has_fg_np[i]:
                vis_boxes[i] = (0, 0, 65535, 65535)
            else:
                vis_boxes[i] = (
                    clamp_int(round(int(x0n[i]) / src_w * 65535), 0, 65535),
                    clamp_int(round(int(y0n[i]) / src_h * 65535), 0, 65535),
                    clamp_int(round(int(x1n[i]) / src_w * 65535), 0, 65535),
                    clamp_int(round(int(y1n[i]) / src_h * 65535), 0, 65535),
                )

        rgb_roi = rgbs_u8[:, sy0:sy1, sx0:sx1, :]
        alp_roi = alphas_u8[:, sy0:sy1, sx0:sx1]

        # 2. Chunked vectorized foreground MAD + approx p99 across frames on GPU
        mads = np.zeros(max(0, n_src - 1), dtype=np.float32)
        p99s = np.zeros(max(0, n_src - 1), dtype=np.float32)
        for c0 in range(0, max(0, n_src - 1), 60):
            c1 = min(n_src - 1, c0 + 60)
            r0 = rgb_roi[c0:c1].to(torch.float32)
            r1 = rgb_roi[c0 + 1:c1 + 1].to(torch.float32)
            a0 = alp_roi[c0:c1].to(torch.float32)
            a1 = alp_roi[c0 + 1:c1 + 1].to(torch.float32)
            d_all = 0.7 * (r1 - r0).abs().mean(dim=3) + 0.3 * (a1 - a0).abs()
            fg_pair = (a1 > 8.0) | (a0 > 8.0)
            cnt = fg_pair.sum(dim=(1, 2)).clamp(min=1)
            fg_d = d_all * fg_pair
            mads[c0:c1] = (fg_d.sum(dim=(1, 2)) / cnt).cpu().numpy()
            if src_w <= 640:
                pooled = fg_d.flatten(1)
            else:
                pooled = F.avg_pool2d(fg_d.unsqueeze(1), kernel_size=2, stride=2).flatten(1)
            k_top = max(1, int(round(pooled.shape[1] * 0.01)))
            p99s[c0:c1] = torch.topk(pooled, k_top, dim=1).values[:, -1].cpu().numpy()

        del rgbs_u8, alphas_u8

        # 3. Select VFR keyframes (MAD-driven)
        if n_src <= 2:
            kf_idx = list(range(n_src))
        else:
            kf_idx = [0]
            last_kept = 0
            acc_mad = 0.0
            for i in range(1, n_src - 1):
                acc_mad += float(mads[i - 1])
                gap = i - last_kept
                local_mad = float(mads[i - 1])
                local_p99 = float(p99s[i - 1])
                if local_p99 > 14.0 or local_mad > 3.5:
                    max_gap = 1
                elif is_particle or cid in ("放烟花", "烟花", "转圈圈", "原地左转奔跑", "原地右转奔跑"):
                    max_gap = 2 if (local_mad > 3.0 or local_p99 > 20.0) else 4
                elif cid in ("睡觉-循环", "睡觉-开始", "睡觉-起来", "待机呼吸休闲", "深度思考碎碎念"):
                    max_gap = 3 if (local_mad > 1.8 or acc_mad > 5.0) else 5
                elif cid in ("写福字", "是啊，吃什么", "吃Token"):
                    max_gap = 2 if local_mad > 1.5 else 3
                else:
                    max_gap = 2 if (local_mad > 2.2 or local_p99 > 16.0 or acc_mad > 5.5) else 4

                keep = False
                if gap >= max_gap:
                    keep = True
                elif acc_mad > 6.5 and gap >= 2:
                    keep = True
                elif local_mad > 8.5:
                    keep = True
                elif (local_p99 > 35.0 and local_mad > 1.5) and gap >= 2:
                    keep = True
                if keep:
                    kf_idx.append(i)
                    last_kept = i
                    acc_mad = 0.0
            if kf_idx[-1] != n_src - 1:
                kf_idx.append(n_src - 1)

        # Target resolution first so RIFE motion_radius scales cleanly to encoded coords
        if is_native_360:
            rgb_w, rgb_h = sw, sh
        else:
            if area_ratio > 0.72:
                scale = 0.50
            elif area_ratio > 0.45:
                scale = 0.60
            else:
                scale = 0.72
            if cid in CORE_TEXT_IDS:
                scale = max(scale, 0.70)
            rgb_w = clamp_int(align_up(round(rw * scale), 16), 64, WIDTH)
            rgb_h = clamp_int(align_up(round(rh * scale), 16), 64, HEIGHT)
        alpha_w, alpha_h = rgb_w, rgb_h
        scale_enc = rgb_w / float(sw)
        max_rad_cap = 32 if is_particle else 48

        # 4. Practical-RIFE 4.25 anti-artifact & full-displacement inspection for ALL keyframe pairs
        pw = align_up(sw, 64)
        ph = align_up(sh, 64)
        pad_r = pw - sw
        pad_b = ph - sh
        rigid_boxes = []
        motion_radii = []
        flow_flags = []
        is_text_prop = cid in ("写福字", "深度思考碎碎念", "是啊，吃什么", "吃Token", "看书", "玩魔方")

        for k_pos in range(len(kf_idx)):
            i0 = kf_idx[k_pos]
            i1 = kf_idx[min(k_pos + 1, len(kf_idx) - 1)]
            if i0 == i1:
                flg = FLAG_STATIC_PAIR
                if is_text_prop:
                    flg |= FLAG_HAS_RIGID_BOX
                    rigid_boxes.append((10, 8, 245, 190))
                else:
                    rigid_boxes.append((0, 0, 0, 0))
                motion_radii.append(2)
                flow_flags.append(flg)
                continue

            a0 = alp_roi[i0].to(torch.float32) / 255.0
            a1 = alp_roi[i1].to(torch.float32) / 255.0
            c0 = (rgb_roi[i0].to(torch.float32).permute(2, 0, 1) / 255.0) * a0 + 0.25 * (1.0 - a0)
            c1 = (rgb_roi[i1].to(torch.float32).permute(2, 0, 1) / 255.0) * a1 + 0.25 * (1.0 - a1)

            if pad_r or pad_b:
                c0 = F.pad(c0, (0, pad_r, 0, pad_b))
                c1 = F.pad(c1, (0, pad_r, 0, pad_b))

            t_rife = 0.5 if (i1 - i0 == 1) else ((i0 + i1) // 2 - i0) / float(i1 - i0)
            inp = torch.cat([c0, c1], dim=0).unsqueeze(0)
            flow_list, _, merged = rife_model(inp, timestep=t_rife, scale_list=[16, 8, 4, 2, 1], training=False, fastmode=True)

            fg_ab = (a0 > 0.08) | (a1 > 0.08)
            if i1 - i0 >= 2:
                i_mid = (i0 + i1) // 2
                am = alp_roi[i_mid].to(torch.float32) / 255.0
                cm = (rgb_roi[i_mid].to(torch.float32).permute(2, 0, 1) / 255.0) * am + 0.25 * (1.0 - am)
                pred = merged[4][0, :, :sh, :sw].clamp(0.0, 1.0)
                err_map = (pred - cm).abs().mean(dim=0)
                fg_m = (am > 0.08) | fg_ab
                rife_err = float((err_map[fg_m].mean().item() * 255.0) if fg_m.any() else 0.0)
            else:
                fg_m = fg_ab
                rife_err = 0.0

            f_full = flow_list[4][0, 2:4, :sh, :sw] - flow_list[4][0, :2, :sh, :sw]
            f_mag = torch.sqrt(f_full[0] ** 2 + f_full[1] ** 2)
            p95_f = float(torch.quantile(f_mag[fg_m], 0.95).item()) if fg_m.any() else 0.0

            fg_f = fg_m.to(torch.float32).unsqueeze(0).unsqueeze(0)
            fg_cnt = F.avg_pool2d(fg_f, 3, stride=1, padding=1)
            f_smooth = (F.avg_pool2d(f_mag.unsqueeze(0).unsqueeze(0) * fg_f, 3, stride=1, padding=1) / fg_cnt.clamp(min=1e-4))[0, 0]
            sel = fg_m & (fg_cnt[0, 0] >= 0.30)
            if not sel.any():
                sel = fg_m
            q995_f = float(torch.quantile(f_smooth[sel], 0.995).item()) if sel.any() else 0.0
            del inp, flow_list, merged

            pair_mad = float(mads[i0:i1].mean())
            flg = 0
            if pair_mad < static_thresh and p95_f < static_flow_thresh:
                flg |= FLAG_STATIC_PAIR
            if rife_err > 48.0 and pair_mad > 28.0:
                flg |= FLAG_SCENE_CUT_FUSE
            if is_text_prop:
                flg |= FLAG_HAS_RIGID_BOX
                rigid_boxes.append((10, 8, 245, 190))
            else:
                rigid_boxes.append((0, 0, 0, 0))
            m_rad = clamp_int(int(math.ceil(max(2.0, q995_f * scale_enc + 4.0))), 2, max_rad_cap)
            motion_radii.append(m_rad)
            flow_flags.append(flg)

        # 5. Compute tiny 64x36 normalized RGBA thumbnails for first & last frame
        def make_thumb(f_idx: int):
            r = rgb_roi[f_idx].to(torch.float32).permute(2, 0, 1) / 255.0
            a = alp_roi[f_idx].to(torch.float32).unsqueeze(0) / 255.0
            full = torch.zeros((1, 4, src_h, src_w), device="cuda", dtype=torch.float32)
            full[0, :3, sy0:sy1, sx0:sx1] = r
            full[0, 3:4, sy0:sy1, sx0:sx1] = a
            return full

        full0 = make_thumb(0)
        full1 = make_thumb(n_src - 1)
        first_thumb = F.interpolate(full0, size=(36, 64), mode="bilinear", align_corners=False).squeeze(0).permute(1, 2, 0).cpu().numpy()
        last_thumb = F.interpolate(full1, size=(36, 64), mode="bilinear", align_corners=False).squeeze(0).permute(1, 2, 0).cpu().numpy()
        del full0, full1

        # 6. Target 1:1 full-res Alpha + continuous source #587090 premultiplication (skip interpolate at exact 1:1)
        kf_t = torch.tensor(kf_idx, device="cuda", dtype=torch.long)
        kf_rgb = rgb_roi[kf_t].to(torch.float32).permute(0, 3, 1, 2)
        kf_alp = alp_roi[kf_t].to(torch.float32)
        a01 = kf_alp.unsqueeze(1) / 255.0
        mid_blue = torch.tensor([88.0, 112.0, 144.0], device="cuda", dtype=torch.float32).view(1, 3, 1, 1)
        kf_comp = kf_rgb * a01 + mid_blue * (1.0 - a01)

        if (rgb_h, rgb_w) == (sh, sw):
            rgb_scaled = kf_comp.clamp(0.0, 255.0).round().to(torch.uint8).permute(0, 2, 3, 1).cpu().numpy()
            alp_scaled = kf_alp.clamp(0.0, 255.0).round().to(torch.uint8).cpu().numpy()
        else:
            rgb_scaled = F.interpolate(kf_comp, size=(rgb_h, rgb_w), mode="bilinear", align_corners=False, antialias=True)
            rgb_scaled = rgb_scaled.clamp(0.0, 255.0).round().to(torch.uint8).permute(0, 2, 3, 1).cpu().numpy()
            alp_scaled = F.interpolate(kf_alp.unsqueeze(1), size=(alpha_h, alpha_w), mode="bilinear", align_corners=False, antialias=True)
            alp_scaled = alp_scaled.clamp(0.0, 255.0).round().to(torch.uint8).squeeze(1).cpu().numpy()
        del rgb_roi, alp_roi, kf_rgb, kf_alp, kf_comp, a01
        torch.cuda.empty_cache()

    if cid in CORE_TEXT_IDS:
        crf_rgb, crf_alpha = 56, 42
    elif area_ratio > 0.72:
        crf_rgb, crf_alpha = 62, 48
    elif area_ratio > 0.45:
        crf_rgb, crf_alpha = 62, 46
    else:
        crf_rgb, crf_alpha = 61, 46

    return {
        "clip": clip,
        "n_src": n_src,
        "roi": roi,
        "rgb_w": rgb_w,
        "rgb_h": rgb_h,
        "alpha_w": alpha_w,
        "alpha_h": alpha_h,
        "kf_idx": kf_idx,
        "vis_boxes": vis_boxes[kf_idx],
        "rigid_boxes": rigid_boxes,
        "motion_radii": motion_radii,
        "flow_flags": flow_flags,
        "rgb_scaled": np.ascontiguousarray(rgb_scaled),
        "alp_scaled": np.ascontiguousarray(alp_scaled),
        "crf_rgb": crf_rgb,
        "crf_alpha": crf_alpha,
        "area_ratio": round(area_ratio, 3),
        "first_thumb": first_thumb,
        "last_thumb": last_thumb,
    }


def load_rife_model(model_root: Path):
    import torch
    torch.set_num_threads(3)
    torch.backends.cuda.matmul.allow_tf32 = True
    torch.backends.cudnn.allow_tf32 = True
    sys.path.insert(0, str(model_root))
    spec = importlib.util.spec_from_file_location("official_rife425", model_root / "IFNet_HDv3.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    model = module.IFNet()
    weights = torch.load(model_root / "flownet.pkl", map_location="cpu", weights_only=True)
    weights = {
        k.removeprefix("module."): v
        for k, v in weights.items()
        if not k.removeprefix("module.").startswith(("teacher.", "caltime."))
    }
    model.load_state_dict(weights, strict=True)
    return model.cuda().eval()


def ssim_fg(a, b, mask):
    import numpy as np
    x = a[mask].astype(np.float64)
    y = b[mask].astype(np.float64)
    if len(x) < 16:
        return 1.0, 99.0
    mse = float(np.mean((x - y) ** 2))
    psnr = 99.0 if mse < 1e-8 else 10.0 * math.log10((255.0 * 255.0) / mse)
    mx, my = float(x.mean()), float(y.mean())
    vx, vy = float(x.var()), float(y.var())
    cov = float(np.mean((x - mx) * (y - my)))
    c1, c2 = (0.01 * 255) ** 2, (0.03 * 255) ** 2
    ssim = ((2 * mx * my + c1) * (2 * cov + c2)) / ((mx ** 2 + my ** 2 + c1) * (vx + vy + c2))
    return float(ssim), float(psnr)


def build_ffmpeg_dual_cmd(
    ffmpeg_bin: str,
    raw_rgb_path: Path | None,
    raw_alpha_path: Path | None,
    existing_mp4: Path | None,
    dst_mp4: Path,
    rgb_w: int,
    rgb_h: int,
    c_rgb: int,
    c_alp: int,
    preset: int,
    copy_rgb: bool = False,
    copy_alpha: bool = False,
) -> list[str]:
    if copy_rgb and copy_alpha:
        raise ValueError("Cannot copy both RGB and Alpha tracks simultaneously")

    cmd = [ffmpeg_bin, "-hide_banner", "-loglevel", "error", "-y"]
    if copy_rgb:
        if existing_mp4 is None or raw_alpha_path is None:
            raise ValueError("copy_rgb requires existing_mp4 and raw_alpha_path")
        cmd += [
            "-i", str(existing_mp4),
            "-f", "rawvideo", "-pix_fmt", "gray", "-video_size", f"{rgb_w}x{rgb_h}", "-framerate", "12", "-i", str(raw_alpha_path),
            "-map", "0:v:0", "-c:v:0", "copy",
            "-map", "1:v:0", "-c:v:1", "libsvtav1", "-preset:v:1", str(preset), "-crf:v:1", str(c_alp),
            "-pix_fmt:v:1", "yuv420p", "-g:v:1", "240",
            "-svtav1-params:v:1", "enable-tf=0:enable-overlays=0:enable-restoration=0:tune=0:aq-mode=0:lp=2",
            "-colorspace:v:1", "bt709", "-color_primaries:v:1", "bt709", "-color_trc:v:1", "bt709", "-color_range:v:1", "tv",
        ]
    elif copy_alpha:
        if raw_rgb_path is None or existing_mp4 is None:
            raise ValueError("copy_alpha requires raw_rgb_path and existing_mp4")
        cmd += [
            "-f", "rawvideo", "-pix_fmt", "rgb24", "-video_size", f"{rgb_w}x{rgb_h}", "-framerate", "12", "-i", str(raw_rgb_path),
            "-i", str(existing_mp4),
            "-map", "0:v:0", "-c:v:0", "libsvtav1", "-preset:v:0", str(preset), "-crf:v:0", str(c_rgb),
            "-pix_fmt:v:0", "yuv420p10le", "-g:v:0", "240",
            "-svtav1-params:v:0", "enable-tf=0:enable-overlays=0:lp=2",
            "-colorspace:v:0", "bt709", "-color_primaries:v:0", "bt709", "-color_trc:v:0", "bt709", "-color_range:v:0", "tv",
            "-map", "1:v:1", "-c:v:1", "copy",
        ]
    else:
        if raw_rgb_path is None or raw_alpha_path is None:
            raise ValueError("Dual encode requires both raw_rgb_path and raw_alpha_path")
        cmd += [
            "-f", "rawvideo", "-pix_fmt", "rgb24", "-video_size", f"{rgb_w}x{rgb_h}", "-framerate", "12", "-i", str(raw_rgb_path),
            "-f", "rawvideo", "-pix_fmt", "gray", "-video_size", f"{rgb_w}x{rgb_h}", "-framerate", "12", "-i", str(raw_alpha_path),
            "-map", "0:v:0", "-c:v:0", "libsvtav1", "-preset:v:0", str(preset), "-crf:v:0", str(c_rgb),
            "-pix_fmt:v:0", "yuv420p10le", "-g:v:0", "240",
            "-svtav1-params:v:0", "enable-tf=0:enable-overlays=0:lp=2",
            "-colorspace:v:0", "bt709", "-color_primaries:v:0", "bt709", "-color_trc:v:0", "bt709", "-color_range:v:0", "tv",
            "-map", "1:v:0", "-c:v:1", "libsvtav1", "-preset:v:1", str(preset), "-crf:v:1", str(c_alp),
            "-pix_fmt:v:1", "yuv420p", "-g:v:1", "240",
            "-svtav1-params:v:1", "enable-tf=0:enable-overlays=0:enable-restoration=0:tune=0:aq-mode=0:lp=2",
            "-colorspace:v:1", "bt709", "-color_primaries:v:1", "bt709", "-color_trc:v:1", "bt709", "-color_range:v:1", "tv",
        ]

    cmd += ["-an", "-movflags", "+faststart", str(dst_mp4)]
    return cmd


def measure_clip_quality(
    ffmpeg_bin: str,
    clip_id: str,
    mp4_path: Path,
    rgb_scaled,
    alp_scaled,
    rgb_w: int,
    rgb_h: int,
    area_ratio: float,
) -> dict:
    import numpy as np

    n_kf = rgb_scaled.shape[0]
    dec_rgb_res = subprocess.run([
        ffmpeg_bin, "-hide_banner", "-loglevel", "error",
        "-i", str(mp4_path), "-map", "0:v:0", "-f", "rawvideo", "-pix_fmt", "rgb24", "pipe:1"
    ], capture_output=True, timeout=60)
    if dec_rgb_res.returncode != 0:
        raise RuntimeError(f"verify RGB decode failed for {clip_id}: {dec_rgb_res.stderr.decode('utf-8', 'ignore')}")
    expected_rgb_bytes = n_kf * rgb_h * rgb_w * 3
    if len(dec_rgb_res.stdout) != expected_rgb_bytes:
        raise RuntimeError(f"RGB decoded size mismatch for {clip_id}: {len(dec_rgb_res.stdout)} != {expected_rgb_bytes}")

    dec_alp_res = subprocess.run([
        ffmpeg_bin, "-hide_banner", "-loglevel", "error",
        "-i", str(mp4_path), "-map", "0:v:1", "-f", "rawvideo", "-pix_fmt", "yuv420p", "pipe:1"
    ], capture_output=True, timeout=60)
    if dec_alp_res.returncode != 0:
        raise RuntimeError(f"verify Alpha decode failed for {clip_id}: {dec_alp_res.stderr.decode('utf-8', 'ignore')}")
    y_sz = rgb_w * rgb_h
    expected_yuv_bytes = n_kf * (y_sz * 3 // 2)
    if len(dec_alp_res.stdout) != expected_yuv_bytes:
        raise RuntimeError(f"Alpha decoded size mismatch for {clip_id}: {len(dec_alp_res.stdout)} != {expected_yuv_bytes}")

    dec_rgb = np.frombuffer(dec_rgb_res.stdout, dtype=np.uint8).reshape(n_kf, rgb_h, rgb_w, 3).astype(np.float32)
    da_y = np.frombuffer(dec_alp_res.stdout, dtype=np.uint8).reshape(n_kf, -1)[:, :y_sz].reshape(n_kf, rgb_h, rgb_w).astype(np.float32)

    # Exact GPU Shader TV->Full + smoothstep + division-free premultiplied un-matte
    raw_a = np.clip((da_y - 16.0) / 219.0, 0.0, 1.0)
    u = np.clip((raw_a - (6.0 / 255.0)) / (13.0 / 255.0), 0.0, 1.0)
    sh_a = np.where(
        raw_a <= (6.0 / 255.0),
        0.0,
        np.where(raw_a > 0.992, 1.0, raw_a * (u * u * (3.0 - 2.0 * u))),
    )
    scale_a = np.where(raw_a > 1e-5, sh_a / np.maximum(raw_a, 1e-5), 0.0)

    mb = np.array([88.0, 112.0, 144.0], dtype=np.float32).reshape(1, 1, 1, 3)
    alp_f = alp_scaled.astype(np.float32)
    gt_a01 = alp_f[..., None] / 255.0
    pm_gt = np.minimum(np.clip(rgb_scaled.astype(np.float32) - mb * (1.0 - gt_a01), 0.0, 255.0), alp_f[..., None])
    pm_dec = np.minimum(np.clip(dec_rgb - mb * (1.0 - raw_a[..., None]), 0.0, raw_a[..., None] * 255.0) * scale_a[..., None], sh_a[..., None] * 255.0)

    fg_mask = alp_scaled > 32
    _, pm_psnr = ssim_fg(pm_gt, pm_dec, fg_mask)
    all_mask = np.ones((n_kf, rgb_h, rgb_w), dtype=bool)
    pm_ssim, _ = ssim_fg(pm_gt, pm_dec, all_mask)

    bg = alp_scaled <= 4
    if bg.any():
        leak20_max_px = int(max((((raw_a * 255.0)[f] > 20.0) & bg[f]).sum() for f in range(n_kf)))
        leak20_ratio = leak20_max_px / float(y_sz)
        sh_ov = int((sh_a * 255.0)[bg].max())
    else:
        leak20_ratio = 0.0
        sh_ov = 0

    edge = (alp_scaled > 4) & (alp_scaled < 251)
    edge_mae = float(np.abs((sh_a * 255.0)[edge] - alp_f[edge]).mean()) if edge.any() else 0.0

    leak_lim = 0.0008 if area_ratio > 0.72 else 0.00025
    need_rgb = (pm_psnr < 23.0) or (pm_ssim < 0.985)
    need_alp = (leak20_ratio > leak_lim) or (sh_ov > 105) or (edge_mae > 9.5)
    penalty = (
        max(0.0, 23.0 - pm_psnr) / 2.0
        + max(0.0, 0.985 - pm_ssim) * 200.0
        + max(0.0, leak20_ratio - leak_lim) * 5000.0
        + max(0.0, edge_mae - 9.5) / 2.0
        + max(0.0, float(sh_ov) - 105.0) / 20.0
    )
    return {
        "pm_psnr": float(pm_psnr),
        "pm_ssim": float(pm_ssim),
        "leak20_ratio": float(leak20_ratio),
        "sh_ov": int(sh_ov),
        "edge_mae": float(edge_mae),
        "need_rgb": bool(need_rgb),
        "need_alp": bool(need_alp),
        "penalty": float(penalty),
    }


def encode_and_verify_clip(job):
    (
        clip_idx, clip_id, ffmpeg_bin, work_dir,
        rgb_scaled, alp_scaled,
        rgb_w, rgb_h, alpha_w, alpha_h,
        crf_rgb, crf_alpha, preset, area_ratio,
    ) = job

    raw_rgb_path = work_dir / f"{clip_idx:03d}.rgb.raw"
    raw_alpha_path = work_dir / f"{clip_idx:03d}.alpha.raw"
    out_mp4 = work_dir / f"{clip_idx:03d}.mp4"
    tmp_mp4 = work_dir / f"{clip_idx:03d}.reenc.mp4"
    n_kf = rgb_scaled.shape[0]

    raw_rgb_path.write_bytes(rgb_scaled.tobytes())
    raw_alpha_path.write_bytes(alp_scaled.tobytes())

    def run_cmd(cmd: list[str]):
        res = subprocess.run(cmd, capture_output=True, text=True, timeout=180)
        if res.returncode != 0:
            raise RuntimeError(f"AV1 encode failed for {clip_id}: {res.stderr[-800:]}")

    run_cmd(build_ffmpeg_dual_cmd(
        ffmpeg_bin, raw_rgb_path, raw_alpha_path, None, out_mp4,
        rgb_w, rgb_h, crf_rgb, crf_alpha, preset,
    ))
    q = measure_clip_quality(ffmpeg_bin, clip_id, out_mp4, rgb_scaled, alp_scaled, rgb_w, rgb_h, area_ratio)

    used_rgb = crf_rgb
    used_alp = crf_alpha
    for _retry in range(8):
        if not q["need_rgb"] and not q["need_alp"]:
            break
        next_rgb = max(48, used_rgb - 2) if q["need_rgb"] else used_rgb
        next_alp = max(26, used_alp - 3) if q["need_alp"] else used_alp
        if (next_rgb, next_alp) == (used_rgb, used_alp):
            print(
                f"[WARN] {clip_id} reached CRF floor ({used_rgb}, {used_alp}) "
                f"with penalty={q['penalty']:.3f}, leak={q['leak20_ratio']:.5f}, ov={q['sh_ov']}, mae={q['edge_mae']:.2f}",
                flush=True,
            )
            break
        copy_rgb = not q["need_rgb"]
        copy_alp = not q["need_alp"]
        run_cmd(build_ffmpeg_dual_cmd(
            ffmpeg_bin,
            None if copy_rgb else raw_rgb_path,
            None if copy_alp else raw_alpha_path,
            out_mp4, tmp_mp4,
            rgb_w, rgb_h, next_rgb, next_alp, preset,
            copy_rgb=copy_rgb, copy_alpha=copy_alp,
        ))
        q_new = measure_clip_quality(ffmpeg_bin, clip_id, tmp_mp4, rgb_scaled, alp_scaled, rgb_w, rgb_h, area_ratio)
        if q_new["penalty"] <= q["penalty"]:
            os.replace(tmp_mp4, out_mp4)
            q = q_new
        else:
            tmp_mp4.unlink(missing_ok=True)
            print(
                f"[WARN] {clip_id} retry ({next_rgb}, {next_alp}) worsened penalty "
                f"({q_new['penalty']:.3f} > {q['penalty']:.3f}), advancing floor search",
                flush=True,
            )
        used_rgb = next_rgb
        used_alp = next_alp

    mp4_bytes = out_mp4.read_bytes()
    return {
        "clip_idx": clip_idx,
        "id": clip_id,
        "mp4_bytes": mp4_bytes,
        "size_bytes": len(mp4_bytes),
        "out_mp4": str(out_mp4),
        "raw_rgb_path": str(raw_rgb_path),
        "raw_alpha_path": str(raw_alpha_path),
        "fg_psnr": round(q["pm_psnr"], 2),
        "fg_ssim": round(q["pm_ssim"], 4),
        "pm_psnr": round(q["pm_psnr"], 2),
        "pm_ssim": round(q["pm_ssim"], 4),
        "leak20_ratio": round(q["leak20_ratio"], 6),
        "sh_ov": q["sh_ov"],
        "edge_mae": round(q["edge_mae"], 2),
        "used_crf": used_rgb,
        "used_crf_rgb": used_rgb,
        "used_crf_alpha": used_alp,
        "keyframes": n_kf,
        "rgb_w": rgb_w,
        "rgb_h": rgb_h,
        "alpha_w": alpha_w,
        "alpha_h": alpha_h,
        "area_ratio": area_ratio,
        "rgb_locked": False,
        "raw_pruned": False,
    }


def compute_repo_net_bytes(repo_root: Path, skip_dirs: set[Path], skip_files: set[Path], pak_replacement_bytes: int) -> int:
    total = 0
    for root, dirs, files in os.walk(repo_root):
        root_p = Path(root).resolve()
        dirs[:] = [
            d for d in dirs
            if (root_p / d).resolve() not in skip_dirs and d != ".git"
        ]
        for fn in files:
            fp = (root_p / fn).resolve()
            if fp in skip_files:
                continue
            total += fp.stat().st_size
    return total + pak_replacement_bytes


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--assets", required=True)
    ap.add_argument("--source-dir", "--hd-dir", dest="source_dir", required=True)
    ap.add_argument("--rife-model", required=True)
    ap.add_argument("--ffmpeg", required=True)
    ap.add_argument("--output", required=True)
    ap.add_argument("--scratch", required=True)
    ap.add_argument("--report", required=True)
    ap.add_argument("--ids", nargs="+")
    ap.add_argument("--preset", type=int, default=3)
    ap.add_argument("--jobs", type=int, default=6)
    ap.add_argument("--keep-work", action="store_true")
    ap.add_argument("--check-repo-budget", action="store_true", help="Also verify net repo size <= REPO_HARD_LIMIT_BYTES excluding build/runtime/cache dirs")
    args = ap.parse_args()

    import numpy as np
    import torch

    started = time.monotonic()
    preflight_rebuild_env(args.ffmpeg, Path(args.rife_model).resolve())
    repo_root = Path(__file__).resolve().parent.parent
    assets = Path(args.assets).resolve()
    source_dir = Path(args.source_dir).resolve()
    scratch = Path(args.scratch).resolve()
    scratch.mkdir(parents=True, exist_ok=True)
    work_dir = (scratch / "work").resolve()
    shutil.rmtree(work_dir, ignore_errors=True)
    work_dir.mkdir(parents=True, exist_ok=True)

    manifest = json.loads((assets / "manifest.json").read_text(encoding="utf-8"))
    all_clips = manifest["clips"]
    clips = all_clips
    if args.ids:
        wanted = set(args.ids)
        clips = [c for c in all_clips if c["id"] in wanted]

    is_full_build = (not args.ids) and (len(clips) == len(all_clips))
    out_path = Path(args.output).resolve()
    out_path.parent.mkdir(parents=True, exist_ok=True)
    tmp_out = out_path.with_suffix(".pak.tmp")

    try:
        print(json.dumps({"event": "start", "clips": len(clips), "preset": args.preset, "jobs": args.jobs}, ensure_ascii=False), flush=True)
        rife_model = load_rife_model(Path(args.rife_model).resolve())

        import gc
        prepared = []
        first_thumbs = []
        last_thumbs = []
        enc_results = {}
        enc_futs = {}

        def register_encoded(res: dict):
            enc_results[res["id"]] = res
            if (not is_full_build) or (res["id"] in CORE_TEXT_IDS) or (res["used_crf_rgb"] >= 63):
                Path(res["raw_rgb_path"]).unlink(missing_ok=True)
                Path(res["raw_alpha_path"]).unlink(missing_ok=True)
                res["raw_pruned"] = True
            else:
                kept = sorted(
                    [r for r in enc_results.values() if not r["raw_pruned"]],
                    key=lambda r: r["size_bytes"],
                    reverse=True,
                )
                for drop in kept[48:]:
                    Path(drop["raw_rgb_path"]).unlink(missing_ok=True)
                    Path(drop["raw_alpha_path"]).unlink(missing_ok=True)
                    drop["raw_pruned"] = True
            print(json.dumps({
                "event": "encoded", "done": len(enc_results), "total": len(clips),
                "id": res["id"], "kb": round(res["size_bytes"] / 1024, 1),
                "pm_psnr": res["pm_psnr"], "pm_ssim": res["pm_ssim"],
                "leak": res["leak20_ratio"], "ov": res["sh_ov"], "mae": res["edge_mae"],
                "crf_rgb": res["used_crf_rgb"], "crf_alp": res["used_crf_alpha"],
            }, ensure_ascii=False), flush=True)

        # Streaming pipeline: max 2 prefetched decodes + immediate encode overlap + empty_cache() per clip
        with concurrent.futures.ThreadPoolExecutor(max_workers=2) as dec_pool, \
             concurrent.futures.ThreadPoolExecutor(max_workers=max(2, min(10, args.jobs))) as enc_pool:
            inflight = {}
            prefetch_n = min(2, len(clips))
            for i in range(prefetch_n):
                c0 = clips[i]
                inflight[i] = dec_pool.submit(decode_source_clip, args.ffmpeg, resolve_source_path(source_dir, c0["id"], c0.get("sourceFile")))

            for idx, clip in enumerate(clips):
                if idx + prefetch_n < len(clips):
                    c_next = clips[idx + prefetch_n]
                    inflight[idx + prefetch_n] = dec_pool.submit(decode_source_clip, args.ffmpeg, resolve_source_path(source_dir, c_next["id"], c_next.get("sourceFile")))

                rgbs_np, alphas_np = inflight.pop(idx).result()
                info = analyze_and_inspect_gpu(rife_model, clip, rgbs_np, alphas_np)
                del rgbs_np, alphas_np
                first_thumbs.append(info.pop("first_thumb"))
                last_thumbs.append(info.pop("last_thumb"))

                job = (
                    idx, clip["id"], args.ffmpeg, work_dir,
                    info.pop("rgb_scaled"), info.pop("alp_scaled"),
                    info["rgb_w"], info["rgb_h"], info["alpha_w"], info["alpha_h"],
                    info["crf_rgb"], info["crf_alpha"], args.preset, info["area_ratio"],
                )
                fut = enc_pool.submit(encode_and_verify_clip, job)
                enc_futs[fut] = clip["id"]
                prepared.append(info)
                print(json.dumps({
                    "event": "analyzed", "done": idx + 1, "total": len(clips),
                    "id": clip["id"], "roi": info["roi"], "kf": len(info["kf_idx"])
                }, ensure_ascii=False), flush=True)

                done_now = [f for f in list(enc_futs.keys()) if f.done()]
                for df in done_now:
                    enc_futs.pop(df)
                    register_encoded(df.result())

                if (idx + 1) % 4 == 0:
                    gc.collect()

            del rife_model
            torch.cuda.empty_cache()
            gc.collect()

            for df in concurrent.futures.as_completed(list(enc_futs.keys())):
                register_encoded(df.result())

        # Build string pool, transition matrix, manifest bytes first so full-package overhead is exact
        n_clips = len(prepared)
        trans_matrix = bytearray(n_clips * n_clips)
        for i in range(n_clips):
            lt = last_thumbs[i]
            for j in range(n_clips):
                ft = first_thumbs[j]
                mask = (lt[..., 3] > 0.05) | (ft[..., 3] > 0.05)
                if not mask.any():
                    mad_val = 0
                else:
                    d_rgb = np.abs(lt[..., :3] - ft[..., :3]).mean(axis=2) * 255.0
                    d_a = np.abs(lt[..., 3] - ft[..., 3]) * 255.0
                    mad_val = int(round(float((0.75 * d_rgb[mask] + 0.25 * d_a[mask]).mean())))
                trans_matrix[i * n_clips + j] = clamp_int(mad_val, 0, 255)

        manifest_bytes = json.dumps(manifest, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
        str_pool_bytes = sum(len(it["clip"]["id"].encode("utf-8")) + len(it["clip"].get("category", "").encode("utf-8")) for it in prepared)
        total_kf_est = sum(len(it["kf_idx"]) for it in prepared)
        overhead = 64 + n_clips * 56 + total_kf_est * 20 + n_clips * n_clips + str_pool_bytes + len(manifest_bytes) + n_clips * 16

        # Full-build RGB-only budget convergence loop (strictly capped at libsvtav1 max CRF 63)
        if is_full_build:
            for round_idx in range(4):
                est_pak = sum(r["size_bytes"] + 16 for r in enc_results.values()) + overhead
                if est_pak <= PAK_SAFE_TARGET_BYTES:
                    break
                cands = sorted(
                    [r for r in enc_results.values() if r["id"] not in CORE_TEXT_IDS and not r["rgb_locked"] and not r["raw_pruned"] and r["used_crf_rgb"] < 63],
                    key=lambda r: r["size_bytes"],
                    reverse=True,
                )[:40]
                if not cands:
                    break
                print(json.dumps({"event": "budget-recompress", "round": round_idx + 1, "estPakBytes": est_pak, "candidates": len(cands)}, ensure_ascii=False), flush=True)
                for r in cands:
                    if sum(x["size_bytes"] + 16 for x in enc_results.values()) + overhead <= PAK_SAFE_TARGET_BYTES:
                        break
                    next_crf = min(63, r["used_crf_rgb"] + 1)
                    out_mp4 = Path(r["out_mp4"])
                    tmp_mp4 = work_dir / f"{r['clip_idx']:03d}.reenc.mp4"
                    raw_rgb_p = Path(r["raw_rgb_path"])
                    raw_alp_p = Path(r["raw_alpha_path"])
                    cmd = build_ffmpeg_dual_cmd(
                        args.ffmpeg, raw_rgb_p, None, out_mp4, tmp_mp4,
                        r["rgb_w"], r["rgb_h"], next_crf, r["used_crf_alpha"], args.preset,
                        copy_alpha=True,
                    )
                    res = subprocess.run(cmd, capture_output=True, text=True, timeout=180)
                    if res.returncode != 0:
                        tmp_mp4.unlink(missing_ok=True)
                        r["rgb_locked"] = True
                        continue
                    rgb_arr = np.frombuffer(raw_rgb_p.read_bytes(), dtype=np.uint8).reshape(r["keyframes"], r["rgb_h"], r["rgb_w"], 3)
                    alp_arr = np.frombuffer(raw_alp_p.read_bytes(), dtype=np.uint8).reshape(r["keyframes"], r["rgb_h"], r["rgb_w"])
                    q = measure_clip_quality(args.ffmpeg, r["id"], tmp_mp4, rgb_arr, alp_arr, r["rgb_w"], r["rgb_h"], r["area_ratio"])
                    del rgb_arr, alp_arr
                    new_bytes = tmp_mp4.read_bytes()
                    if not q["need_rgb"] and not q["need_alp"] and len(new_bytes) < r["size_bytes"]:
                        os.replace(tmp_mp4, out_mp4)
                        r["mp4_bytes"] = new_bytes
                        r["size_bytes"] = len(new_bytes)
                        r["used_crf_rgb"] = next_crf
                        r["used_crf"] = next_crf
                        r["fg_psnr"] = round(q["pm_psnr"], 2)
                        r["fg_ssim"] = round(q["pm_ssim"], 4)
                        r["pm_psnr"] = r["fg_psnr"]
                        r["pm_ssim"] = r["fg_ssim"]
                    else:
                        tmp_mp4.unlink(missing_ok=True)
                        r["rgb_locked"] = True

        # Pack FFPAK001 binary
        string_pool = bytearray()
        def add_str(s: str) -> tuple[int, int]:
            b = s.encode("utf-8")
            off = len(string_pool)
            string_pool.extend(b)
            return off, len(b)

        keyframe_records = bytearray()
        clip_records = bytearray()
        mp4_blobs = bytearray()
        total_kf = 0

        for item in prepared:
            c = item["clip"]
            cid = c["id"]
            enc = enc_results[cid]
            id_off, id_len = add_str(cid)
            cat_off, cat_len = add_str(c.get("category", ""))

            first_kf_idx = total_kf
            kf_idx_list = item["kf_idx"]
            n_kf = len(kf_idx_list)
            for k_pos in range(n_kf):
                src_f = kf_idx_list[k_pos]
                ts_sec = float(src_f) / 24.0
                vb = item["vis_boxes"][k_pos]
                rb = item["rigid_boxes"][k_pos]
                mrad = item["motion_radii"][k_pos]
                flg = item["flow_flags"][k_pos]
                keyframe_records.extend(struct.pack(
                    "<f4H4B2BH",
                    ts_sec,
                    int(vb[0]), int(vb[1]), int(vb[2]), int(vb[3]),
                    int(rb[0]), int(rb[1]), int(rb[2]), int(rb[3]),
                    int(mrad), int(flg), int(src_f),
                ))
            total_kf += n_kf

            mp4_off = len(mp4_blobs)
            mp4_bytes = enc["mp4_bytes"]
            mp4_blobs.extend(mp4_bytes)
            pad = (-len(mp4_blobs)) % 16
            if pad:
                mp4_blobs.extend(b"\x00" * pad)

            rx, ry, rw, rh = item["roi"]
            dur_sec = float(item["n_src"]) / 24.0
            corr_rate = float(c.get("playbackRate", 1.0))

            clip_records.extend(struct.pack(
                "<4I10HI2f2I",
                id_off, id_len, cat_off, cat_len,
                rx, ry, rw, rh,
                item["rgb_w"], item["rgb_h"], item["alpha_w"], item["alpha_h"],
                item["n_src"], n_kf,
                first_kf_idx, dur_sec, corr_rate,
                mp4_off, len(mp4_bytes),
            ))

        header_size = 64
        clip_table_off = header_size
        kf_table_off = clip_table_off + len(clip_records)
        trans_off = kf_table_off + len(keyframe_records)
        str_off = trans_off + len(trans_matrix)
        manifest_off = str_off + len(string_pool)
        mp4_base_off = align_up(manifest_off + len(manifest_bytes), 16)
        pre_pad = mp4_base_off - (manifest_off + len(manifest_bytes))

        header = struct.pack(
            "<8s11I12s",
            PAK_MAGIC, PAK_VERSION, n_clips,
            clip_table_off, kf_table_off, total_kf,
            trans_off, str_off, len(string_pool),
            mp4_base_off, manifest_off, len(manifest_bytes),
            b"\x00" * 12,
        )
        assert len(header) == 64

        with tmp_out.open("wb") as f:
            f.write(header)
            f.write(clip_records)
            f.write(keyframe_records)
            f.write(trans_matrix)
            f.write(string_pool)
            f.write(manifest_bytes)
            if pre_pad:
                f.write(b"\x00" * pre_pad)
            f.write(mp4_blobs)

        pak_bytes = tmp_out.stat().st_size
        if is_full_build:
            in_repo = out_path.is_relative_to(repo_root.resolve())
            repo_net_bytes = None
            if in_repo and args.check_repo_budget:
                skip_dirs = {
                    (repo_root / ".git").resolve(),
                    (repo_root / "build").resolve(),
                    (repo_root / "runtime").resolve(),
                    (repo_root / "__pycache__").resolve(),
                    (repo_root / ".cache").resolve(),
                    work_dir,
                    scratch,
                }
                skip_files = {out_path, tmp_out.resolve()}
                repo_net_bytes = compute_repo_net_bytes(repo_root.resolve(), skip_dirs, skip_files, pak_bytes)
            if pak_bytes > PAK_HARD_LIMIT_BYTES or (repo_net_bytes is not None and repo_net_bytes > REPO_HARD_LIMIT_BYTES):
                top15 = sorted(
                    [(r["id"], r["size_bytes"], r["used_crf_rgb"], r["used_crf_alpha"]) for r in enc_results.values()],
                    key=lambda x: x[1], reverse=True,
                )[:15]
                tmp_out.unlink(missing_ok=True)
                raise RuntimeError(
                    f"Budget hard limit exceeded before replacing pak: pakBytes={pak_bytes}, "
                    f"repoNetBytes={repo_net_bytes}, top15={top15}"
                )

        os.replace(tmp_out, out_path)

        total_bytes = out_path.stat().st_size
        summary = {
            "ok": True,
            "output": str(out_path),
            "totalBytes": total_bytes,
            "totalMB": round(total_bytes / 1_000_000, 3),
            "totalMiB": round(total_bytes / 1_048_576, 3),
            "clips": n_clips,
            "totalKeyframes": total_kf,
            "elapsedSec": round(time.monotonic() - started, 2),
            "minPsnr": min(r["pm_psnr"] for r in enc_results.values()),
            "avgPsnr": round(sum(r["pm_psnr"] for r in enc_results.values()) / n_clips, 2),
            "minSsim": min(r["pm_ssim"] for r in enc_results.values()),
            "avgSsim": round(sum(r["pm_ssim"] for r in enc_results.values()) / n_clips, 4),
            "maxLeak20Ratio": max(r["leak20_ratio"] for r in enc_results.values()),
            "maxShOv": max(r["sh_ov"] for r in enc_results.values()),
            "maxEdgeMae": max(r["edge_mae"] for r in enc_results.values()),
            "perClip": [
                {
                    "id": cid, "bytes": enc_results[cid]["size_bytes"],
                    "fg_psnr": enc_results[cid]["pm_psnr"], "fg_ssim": enc_results[cid]["pm_ssim"],
                    "leak20_ratio": enc_results[cid]["leak20_ratio"], "sh_ov": enc_results[cid]["sh_ov"],
                    "edge_mae": enc_results[cid]["edge_mae"],
                    "crf": enc_results[cid]["used_crf_rgb"],
                    "crf_rgb": enc_results[cid]["used_crf_rgb"],
                    "crf_alpha": enc_results[cid]["used_crf_alpha"],
                    "kf": enc_results[cid]["keyframes"],
                    "rgb": f"{enc_results[cid]['rgb_w']}x{enc_results[cid]['rgb_h']}",
                    "alpha": f"{enc_results[cid]['alpha_w']}x{enc_results[cid]['alpha_h']}",
                }
                for cid in [item["clip"]["id"] for item in prepared]
            ],
        }
        Path(args.report).write_text(json.dumps(summary, ensure_ascii=False, indent=2), encoding="utf-8")
        print(json.dumps({k: v for k, v in summary.items() if k != "perClip"}, ensure_ascii=False), flush=True)
    finally:
        tmp_out.unlink(missing_ok=True)
        if not args.keep_work:
            shutil.rmtree(work_dir, ignore_errors=True)


if __name__ == "__main__":
    main()

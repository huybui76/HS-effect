# HS Saber

FFGL 2.1 effect cho Resolume: lưỡi sáng toả từ tâm — core, glow, halo, flicker, evolution.

- 27 tham số, một pass fragment duy nhất.
- Universal binary arm64 + x86_64, macOS 10.13+ (Intel) / 11+ (Apple Silicon), Resolume 7.21+.

## Build

```bash
./setup.sh      # clone FFGL SDK + patch (lần đầu)
./build.sh      # -> out/HS Saber.bundle
```

## Cài

```bash
rm -rf ~/Documents/"Resolume Arena"/"Extra Effects"/"HS Saber.bundle"
cp -R "out/HS Saber.bundle" ~/Documents/"Resolume Arena"/"Extra Effects"/
```

## Tham số

| Nhóm | Tham số |
|---|---|
| Lưỡi | Blades (1-12), Core Start / Core End (0-360°), Core Width, Core Softness, Core Saturation |
| Méo | Core Distortion, Distortion Speed, Distortion Scale |
| Glow | Enable Glow, Use Glow Color, Glow Color (RGBA), Glow Intensity, Glow Spread, Glow Bias, Glow Saturation |
| Halo | Halo Size, Halo Intensity |
| Sống | Flicker Speed, Flicker Intensity, Evolution Speed (-1..1) |
| Chung | Composite (Over Input / Add / Screen / Mix), Alpha Mode, Opacity |

## Hiệu năng (một pass full-screen)

| Độ phân giải | ms/frame |
|---|---|
| 960x540 | 0.67 |
| 1920x1080 | 0.74 |

## Trạng thái

v1: phần lõi đã chạy (blades + glow + halo + flicker + composite). Chưa khớp hình với bản
tham chiếu — bản đó là Wire patch có watermark nên A/B chỉ thấy được cấu trúc lớn.
Cần thêm: preset, kiểu core (Slice Masks…), mask randomization, start/end size, offset.

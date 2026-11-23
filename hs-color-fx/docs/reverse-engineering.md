# HS Make Color Effect — ghi chú dựng lại

Tham chiếu: `404 Full Color 1.3.0 DEMO macOS/FullColor404_Effect.bundle` (arm64 + x86_64).

## Thông tin plugin

- UID `F4CX`, tên `404 Full Color`, type 0 (effect), FFGL 2.1.
- 131 tham số; bỏ 5 tham số License (`Gmail`, `Key`, `Activate`, `Out Key`, `Status`)
  → HS giữ 126 tham số (0–125).
- Nhóm: Source Color (0–2), Style (3–40), Motion (41–46), Shape (47–59),
  Color (60–76), Tone (77–83), Palette Map (84–125).
- Đã so khớp bằng `paramdump`: tên, thứ tự, kiểu, giá trị mặc định của 0–125 trùng khít
  bản gốc (chỉ khác 5 tham số License bị bỏ).

## Shader

Binary nhúng nguyên văn GLSL (không mã hoá). Đã trích đúng chuỗi từ fat binary:

- Vertex: `layout(location=0) vec4 vPosition`, `location=1 vec2 vTex`.
- Fragment (22.879 byte) gồm common helpers + style dùng chung + effect stage.
- Pipeline màu của effect:
  input (premultiplied → straight) → Invert → Exposure → Contrast → Darken → Gamma →
  Gain RGB → Temp/Tint → Saturation → Hue matrix → Colorize → Color Mix →
  Source Color (Apply Colorize/Multiply/Hue/Fill, Source Mix) → Palette Map →
  Blackout → clamp → premultiply.
- Watermark TRIAL nằm trong `applyTrial()` với `#if FC_TRIAL`; HS biên dịch không có
  nhánh này (không watermark).

## Tham số → uniform (các chỗ suy ra từ hành vi)

- Style block dùng đúng công thức của bản Source (đã kiểm chứng trước đó).
- Source Color: 0 Off, 1 Own Style (Bright/Sat/Hue = 1/1/identity),
  2–5 Follow A–D.
- Gamma: `uGamma = exp2((v-0.5)*4)` (mặc định 0.5 → 1.0; đo bằng median trên nền xám
  tại v = 0.3/0.5/0.7/0.9: ref và HS cho 77/128/172/203 giống hệt).
  Lưu ý: bản demo luôn vẽ watermark TRIAL trong cùng pass, nên trung bình pixel bị lệch;
  các phép đo dùng median/màu phẳng hoặc vùng không có watermark.
- Exposure `exp2((v-0.5)*4)`, Contrast `v*2`, Gain `v*2`, Darken `v`, Temp/Tint `(v-0.5)*2`,
  Blackout `v`; Hue = `(HueRotate + HueRun*fract(phase))*TAU`.
- Palette Map:
  - Map Color Count > 0 → dùng Map Color A–H (custom).
  - Mode 4 (7 Color Run) → bộ `7 Colors`.
  - Mode 5 (Palette Run) → `Palette` (85).
  - Mode 1–3 → `Palette` (85); Palette 0 = Custom (Color + Colorize) 2 stop.
  - `uMapPhase` tích phân riêng theo Map Speed/BPM/Reverse.

## Follow A–D

Bản gốc: Source export `FC404_GetLinkTable`, Effect `dlopen` + `dlsym` để đọc bảng
Link A–D. HS dùng cơ chế tương đương nhưng đơn giản hơn: POSIX shared memory
`/hs_make_color_link` (Source ghi slot Link mỗi frame, Effect đọc slot Follow).
Dữ liệu publish: style, mode, layout, palette (8×RGB), phase/blur, scale/angle/soft/count,
center/dir/ext/split, bands/blend/gap/tail/pixels/strip, Color Out (bright/sat/hueMat),
độ phân giải. Có seqlock (`seq`) để tránh đọc nửa chừng.

## Đối chiếu

Render offline bằng harness effect (input tự sinh gradient + checker), so pixel:

- Đo median trên ảnh phẳng (xám 128, xám 64, màu 200/100/50):
  Exposure 0.3/0.7, Gamma 0.3/0.5/0.7/0.9, Contrast 0.8, Darken 0.3, Temperature 0.7,
  Gain R 0.7, Saturation 0.2, Mix Colorize 0.6, Hue Rotate 0.33, Invert, Color Mix 0.5
  — ref và HS cho **cùng giá trị từng kênh** (sai khác 0–1 do làm tròn).
- Các mode map (Duotone, Gradient Map, Posterize, 7 Color Run, Palette Run, custom)
  so ảnh: bố cục/màu khớp; khác biệt duy nhất là watermark "TRIAL" của bản demo.
- Follow A: Source (solid xanh) → Effect Fill cho cùng màu (6,253,8) vs (6,253,7).

## Hash bản cài (universal)

- `HS Make Color Effect`: `e935b0cb08ca2569720f68d1edb754ca066fc3a669854b879cb43d9fe17afc26`
- `HS Make Color` (Source, có Link publisher): `99c55932509092590d9668e15332a6961bf9dac7083f557b31f39f9eb6ddacb3`

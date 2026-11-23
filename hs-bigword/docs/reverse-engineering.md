# 404 FX BigWords — REA notes (HS W BigWord)

Target: `VJ404FX_BigWords.bundle` (fat, arm64 analysed). UID `X4BW`, FFGL 2.1 effect, 30 params.
arm64 slice SHA-256 `1ed9e0887a78f4cf2751d1d946cd1be5889e2b442aaf4888c5edec383228fdf3`.

## Params (30; drop Status → HS keeps 0–28, plus HS extras 29–30)

| # | Name | Type | Default | Options |
|---|------|------|---------|---------|
| 0 | Words | text | `BABE WHY PLAYING GAMES DONT KEEP THESE FEEL SAME ME TELL YOU` | |
| 1 | Change | option 6 | 0 | Every Beat, Every 2 Beats, Every Bar, Every Half Beat, Timer, Manual (Next Word) |
| 2 | Word Time | float 0.1–4 | 0.6 | |
| 3 | Next Word | event | | |
| 4 | Restart Words | event | | |
| 5 | Order | option 2 | 0 | In Order, Random |
| 6 | Uppercase | bool | 1 | |
| 7 | Layout | option 9 | 0 | Auto Mix, Fill Frame, Center, Lower Third, Top Left, Top Right, Bottom Left, Bottom Right, Random Corners |
| 8 | Size | float 0.2–1.6 | 1.0 | |
| 9 | Font | option 12 | 0 | Anton, Bebas Neue, Oswald Bold, League Gothic, Archivo Black, Bowlby One, Six Caps, Staatliches, Black Ops One, Bungee, Rubik Mono, Monoton Neon |
| 10–12 | Text Color RGB | color | 0.878, 0.078, 0.11 | |
| 13–15 | Text Color 2 RGB | color | 1.0, 0.75, 0.2 | |
| 16 | Look | option 8 | 0 | Solid, Outline, Shadow 3D, Glow, Stretch, Stack Repeat, Glitch, Gradient (+ HS: Stretch 2 → 9 options) |
| 17 | Animation | option 8 | 0 | Cut, Pop, Slam, Slide Up, Slide Left, Typewriter, Flicker, Zoom |
| 18 | Letter Spacing | float -0.1–0.4 | 0 | |
| 19 | Background | option 7 | 2 (Alternate Black/Cream) | Black, Cream, Alternate Black/Cream, Original Background, Transparent, Custom Color, White |
| 20–22 | Background Color RGB | color | 0.1,0.1,0.1 | |
| 23 | Text Layer | option 3 | 0 | In Front, Behind Subject, Inside Subject Only |
| 24 | Subject Key | option 6 | 0 | Input Alpha (keyed), Bright Subject, Dark Subject, Green Screen, Blue Screen, Whole Picture |
| 25 | Key Threshold | float 0–1 | 0.35 | |
| 26 | Key Softness | float 0–0.5 | 0.08 | |
| 27 | Subject Echo | float 0–1 | 0.6 | |
| 28 | Mix | float 0–1 | 1.0 | |
| 29 | Status | int (license) | | dropped in HS |
| 29 | Stack Gap (HS) | float 0–1 | 0.13 | khoảng cách Stack Repeat = `inkH*(1+v)` |
| 30 | Outline Width (HS) | float 0–1 | 0.35 | độ dày Outline = `inkH*(0.004+v*0.012)` |

Groups: Words 0–6, Look 7–18, Background 19–22, Subject 23–27, Output 28.

## Assets (extracted)

12 MSDF atlases (PNG, 1024 wide) + glyph/kern tables in `assets/fonts/`:
BebasNeue 284g/17603k, OswaldBold 283/9173, LeagueGothic 283/155,
ArchivoBlack 287/3038, BowlbyOne 283/1717, SixCaps 283/46, Staatliches 283/25899,
BlackOpsOne 283/59223, Bungee 291/6017, RubikMonoOne 283/0, Monoton 283/2108, Anton 293/428.
Display order is the table above (Anton first), not struct order.

### FontData layout (from `fx::Font::load`)
```
+0x00 name ptr        +0x20 pxRange (f32, 8 or 10)
+0x08 png ptr         +0x28 glyphs ptr
+0x10 png size        +0x30 glyph count
+0x18 atlasW, atlasH  +0x38 kern ptr
                      +0x40 kern count
                      +0x44 f32 (ascent-ish, e.g. 0.9)
                      +0x48 f32 (descent-ish, e.g. -0.3)
                      +0x4c f32 (e.g. 1.2)
                      +0x50 f32 (e.g. 0.7)
```
Glyph record (40 bytes): `i32 codepoint, f32 advance, f32 qx0, f32 qy0, f32 qx1, f32 qy1,
i32 ax0, i32 ay0, i32 ax1, i32 ay1` (atlas pixel rect). Glyphs sorted by codepoint
(fast path cp 32..126, fallback '?' at index 31, space for NBSP).
Kern record (12 bytes): `f32 leftCp, f32 rightCp, f32 value`; binary-searched by (prev,cp).
Layout: penX += advance + letterSpacing; kerning added before the glyph; returns advance.

## Shaders (extracted verbatim)
- `common`: hash/noise/luma/hsv/unpremul/premul/over/matteOf/despill.
- `msdf`: `msdfSample`, `msdfScreenRange`, `msdfCoverage`.
- text fragment: solid/outline (uLook 1), glow (uLook 3 or uGlow), gradient (uLook 7),
  glyph alpha vB.x, colour scale vB.y, mask-inside-subject via `uMask`.
- text vertex: aPosUV.xy = pixel position, .zw = atlas UV; `uViewport`.
- bg fragment: uBg modes 0 black,1 cream,2 original,3 transparent,4 custom,5 white.
- capture fragment: outputs (luma, matte).
- subject fragment: input + despill + echo history (green/red) + matte.
- watermark shader exists; HS will not use it.

## Still to reconstruct / verify
- Exact layout placement for 9 layouts (drawText SIMD; infer by rendering).
- Look layer stacks (shadow 3D offsets, stack repeat, stretch, glitch, gradient mapping).
- 8 animation curves/timings.
- Echo history ring (N frames, green/red offsets).
- Word cycling (beat modes/Timer/Manual, In/Out order, uppercase).

## HS implementation

- `src/Fonts.h` đọc `fonts.bin` (12 font), dựng layout + kerning đúng thuật toán
  `fx::Font::layout`; UV đảo trục Y để atlas PNG hiển thị đúng chiều.
- `src/BigWord.cpp`: 29 param, word cycling theo host time/BPM (beat, 2 beat, bar,
  half beat, timer, manual), Auto Mix chu kỳ xác định, 9 look, 8 animation,
  background 6 chế độ, subject matte + despill + echo, text layer 3 chế độ, Mix.
- Render: scene FBO (bg → subject/text → text/subject) rồi composite với input theo Mix.
- Đã đối chiếu: param 0–28 trùng tên/kiểu/default (chỉ default text là con trỏ khác);
  layout 1–7, 9 look và chữ 12 font render đúng; bản demo chỉ khác watermark TRIAL.

Hash bản cài (universal): `ff48d8fa66444f071a882907fcf2afd3b9532d33c063e083f36b2af8519bd826`

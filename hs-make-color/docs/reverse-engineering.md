# Reverse engineering notes — 404 Full Color Source → HS Make Color

## Target

- `FullColor404_Source.bundle/Contents/MacOS/FullColor404_Source`
- Universal; slice arm64 SHA-256 `81f0c16083463f903b8ba8c9723c13724f42510447fe23ec374a5035f144a1c2`.
- UID `F4CS`, FFGL source, 66 tham số.

## REA

- REA 6.8.0 + Ghidra 12.1.4, analyze snapshot + decompile-all: 554 procedure,
  411 hàm có pseudocode.
- Đọc `FCPlugin::BuildStyle`, `StyleList`, `SyncStyle`, `Phase::Update`, các bảng
  `kRate`, `kRate7`, `kUses`, `kDirAngle`, `kSyncBeats`, `kSwatchDefaults`, `kPalettes`,
  `kColor7Sets`, và shader nhúng trong binary.
- Trích palette bằng cách đọc `fc::kPalettes` (63 record × 0x70: name pointer, count,
  8 RGB) và `fc::kColor7Sets` (10 × 0x60: name pointer, 7 RGB). Đây là dữ liệu màu,
  không phải mã.

## Bề mặt tham số

- Giữ 61 tham số chức năng (0–60), bỏ 5 tham số License (Gmail/Key/Activate/Out Key/Status).
- Tên, thứ tự, kiểu, default, range, option names/values khớp bản gốc; đã diff tự động
  0 sai khác trên 61 tham số.
- Nhóm: Style (0–37), Motion (38–43), Shape (44–56), Color Out (57–59),
  Link (Effect Follow) (60).

## Hành vi đã dựng lại

- 7 style, 63 palette, custom A–H HSV, Color Count Auto/1–8.
- 7 Color: 10 bộ 7 màu, 12 mode, 5 layout; LED pixels, strip pos/size, gap/tail/blend.
- Phase: `SpeedCurve(speed)=pow(1000,min(speed,1))*0.05`, rate theo style
  `[0.5,1,1,1,1,1,1]`; BPM Sync dùng `kSyncBeats=[16,8,4,2,1,.5,.25]`; Reverse đổi dấu;
  Restart reset; Spin quay angle; motion blur lấy mẫu phase cũ.
- Phase chính **không** wrap mỗi 1.0: giữ liên tục để `uSplitDir = angle + phase*TAU/8`
  và Angular quay đủ vòng; chỉ thu gọn khi `|phase| > 840000` theo bội số 840
  (giống `fc::Phase::Update`). Chỉ Spin lấy phần lẻ mỗi vòng.
  Link A-D: bản hiện tại publish trạng thái vào shm `/hs_make_color_link` để HS Make Color Effect follow.
  Hash bản cài hiện tại (slice universal): `99c55932509092590d9668e15332a6961bf9dac7083f557b31f39f9eb6ddacb3`.
- Scale `2^((v-0.5)*4)`, Bands `2^((v-0.5)*6)`, Count theo max
  `[1,16,8,8,12,8,1]`, LED pixels `v²*396+4`, gap `v*0.9`.
- Color Out: Brightness/Saturation `v*2`; Hue Shift `v*360°`; ma trận hue dựng trên CPU.
- Shader viết mới theo đúng công thức/quan sát; sửa các smoothstep ngược chiều của bản
  gốc để mask strip/border/circle/LED ổn định trên OpenGL.

## Đối chiếu

Render ref và HS ở 1280×720, Speed=0 để đóng băng phase, diff pixel:
Combo Split/Gradient/Radial/Angular/60-30-10, custom colors, Color Out, 7 Color
Run/Wave/Chase/Rings, Strip H/V, Border, Circle, LED pixels. Khác biệt còn lại chủ yếu
do watermark TRIAL của bản demo; bố cục/màu khớp. Watermark không có trong HS.

## Giới hạn có chủ ý

- Không license/watermark.
- Link A–D chưa có effect Follow (sẽ là bản Effect riêng).
- Motion blur là xấp xỉ 1–6 mẫu.

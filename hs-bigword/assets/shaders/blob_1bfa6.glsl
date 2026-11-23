
// ---- 404 FX common GLSL ----
const float PI = 3.14159265359;
float hash11(float p) { p = fract(p * 0.1031); p *= p + 33.33; p *= p + p; return fract(p); }
float hash12(vec2 p) { vec3 p3 = fract(vec3(p.xyx) * 0.1031); p3 += dot(p3, p3.yzx + 33.33); return fract((p3.x + p3.y) * p3.z); }
vec2 hash22(vec2 p) { vec3 p3 = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973)); p3 += dot(p3, p3.yzx + 33.33); return fract((p3.xx + p3.yz) * p3.zy); }
vec3 hash32(vec2 p) { vec3 p3 = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973)); p3 += dot(p3, p3.yxz + 33.33); return fract((p3.xxy + p3.yzz) * p3.zyx); }
float hash13(vec3 p3) { p3 = fract(p3 * 0.1031); p3 += dot(p3, p3.zyx + 31.32); return fract((p3.x + p3.y) * p3.z); }
float vnoise(vec2 p)
{
	vec2 i = floor(p), f = fract(p);
	vec2 u = f * f * (3.0 - 2.0 * f);
	return mix(mix(hash12(i), hash12(i + vec2(1, 0)), u.x), mix(hash12(i + vec2(0, 1)), hash12(i + vec2(1, 1)), u.x), u.y);
}
float vnoise3(vec3 p)
{
	vec3 i = floor(p), f = fract(p);
	vec3 u = f * f * (3.0 - 2.0 * f);
	float a = mix(mix(hash13(i), hash13(i + vec3(1, 0, 0)), u.x), mix(hash13(i + vec3(0, 1, 0)), hash13(i + vec3(1, 1, 0)), u.x), u.y);
	float b = mix(mix(hash13(i + vec3(0, 0, 1)), hash13(i + vec3(1, 0, 1)), u.x), mix(hash13(i + vec3(0, 1, 1)), hash13(i + vec3(1, 1, 1)), u.x), u.y);
	return mix(a, b, u.z);
}
// gradient noise in [-1,1]
float gnoise(vec2 p)
{
	vec2 i = floor(p), f = fract(p);
	vec2 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
	vec2 ga = hash22(i) * 2.0 - 1.0, gb = hash22(i + vec2(1, 0)) * 2.0 - 1.0;
	vec2 gc = hash22(i + vec2(0, 1)) * 2.0 - 1.0, gd = hash22(i + vec2(1, 1)) * 2.0 - 1.0;
	float a = dot(ga, f), b = dot(gb, f - vec2(1, 0)), c = dot(gc, f - vec2(0, 1)), d = dot(gd, f - vec2(1, 1));
	return 1.4 * mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}
float fbm(vec2 p, int oct)
{
	float s = 0.0, a = 0.5;
	for (int i = 0; i < 8; i++) { if (i >= oct) break; s += a * gnoise(p); p = p * 2.03 + vec2(17.1, 9.2); a *= 0.5; }
	return s;
}
float fbm3(vec3 p, int oct)
{
	float s = 0.0, a = 0.5;
	for (int i = 0; i < 8; i++) { if (i >= oct) break; s += a * (vnoise3(p) * 2.0 - 1.0); p = p * 2.02 + vec3(11.3, 5.7, 3.1); a *= 0.5; }
	return s;
}
vec2 curl2(vec2 p, float t)
{
	const float e = 0.05;
	float n1 = fbm(p + vec2(0, e) + t, 3), n2 = fbm(p - vec2(0, e) + t, 3);
	float n3 = fbm(p + vec2(e, 0) + t, 3), n4 = fbm(p - vec2(e, 0) + t, 3);
	return vec2(n1 - n2, -(n3 - n4)) / (2.0 * e);
}
float luma(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }
vec3 rgb2hsv(vec3 c)
{
	vec4 K = vec4(0.0, -1.0 / 3.0, 2.0 / 3.0, -1.0);
	vec4 p = mix(vec4(c.bg, K.wz), vec4(c.gb, K.xy), step(c.b, c.g));
	vec4 q = mix(vec4(p.xyw, c.r), vec4(c.r, p.yzx), step(p.x, c.r));
	float d = q.x - min(q.w, q.y);
	return vec3(abs(q.z + (q.w - q.y) / (6.0 * d + 1e-10)), d / (q.x + 1e-10), q.x);
}
vec3 hsv2rgb(vec3 c)
{
	vec3 p = abs(fract(c.xxx + vec3(1.0, 2.0 / 3.0, 1.0 / 3.0)) * 6.0 - 3.0);
	return c.z * mix(vec3(1.0), clamp(p - 1.0, 0.0, 1.0), c.y);
}
vec4 unpremul(vec4 c) { return c.a > 1e-5 ? vec4(c.rgb / c.a, c.a) : vec4(0.0); }
vec4 premul(vec4 c) { return vec4(clamp(c.rgb, 0.0, 1.0) * clamp(c.a, 0.0, 1.0), clamp(c.a, 0.0, 1.0)); }
// premultiplied a over b
vec4 over(vec4 a, vec4 b) { return a + b * (1.0 - a.a); }
float median3(vec3 v) { return max(min(v.r, v.g), min(max(v.r, v.g), v.b)); }
vec3 screenBlend(vec3 a, vec3 b) { return 1.0 - (1.0 - a) * (1.0 - b); }
// Subject matte. mode: 0 input alpha (keyed source), 1 bright subject (luma key), 2 dark subject,
// 3 green screen, 4 blue screen, 5 whole picture
float matteOf(vec4 pm, int mode, float thr, float soft)
{
	vec4 c = unpremul(pm);
	float m = 1.0;
	if (mode == 1) m = smoothstep(thr - soft, thr + soft + 1e-4, luma(c.rgb));
	else if (mode == 2) m = 1.0 - smoothstep(thr - soft, thr + soft + 1e-4, luma(c.rgb));
	else if (mode == 3) m = 1.0 - smoothstep(thr, thr + soft + 1e-4, c.g - max(c.r, c.b));
	else if (mode == 4) m = 1.0 - smoothstep(thr, thr + soft + 1e-4, c.b - max(c.r, c.g));
	return (mode == 5) ? 1.0 : m * c.a;
}
// colour of a keyed pixel with green / blue spill removed
vec3 despill(vec3 c, int mode)
{
	if (mode == 3) c.g = min(c.g, max(c.r, c.b));
	else if (mode == 4) c.b = min(c.b, max(c.r, c.g));
	return c;
}
// ---- end common ----

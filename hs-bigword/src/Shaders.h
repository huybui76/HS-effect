// HS W BigWord - GLSL (text/background/subject stages)
#pragma once

namespace bw
{
static const char* kFullVS = R"(
#version 410 core
layout( location = 0 ) in vec2 aPos;
layout( location = 1 ) in vec2 aUV;
out vec2 vUV;
void main()
{
	vUV = aUV;
	gl_Position = vec4( aPos, 0.0, 1.0 );
}
)";

static const char* kTextVS = R"(
#version 410 core
layout(location = 0) in vec4 aPosUV;
layout(location = 1) in vec4 aA;
layout(location = 2) in vec4 aB;
uniform vec2 uViewport;
out vec2 vAtlas;
out vec2 vScreen;
out vec4 vA;
out vec4 vB;
void main()
{
	vAtlas = aPosUV.zw;
	vScreen = aPosUV.xy / uViewport;
	vA = aA;
	vB = aB;
	gl_Position = vec4(vScreen * 2.0 - 1.0, 0.0, 1.0);
}
)";

static const char* kCommon = R"(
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
float gnoise(vec2 p)
{
	vec2 i = floor(p), f = fract(p);
	vec2 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
	vec2 ga = hash22(i) * 2.0 - 1.0, gb = hash22(i + vec2(1, 0)) * 2.0 - 1.0;
	vec2 gc = hash22(i + vec2(0, 1)) * 2.0 - 1.0, gd = hash22(i + vec2(1, 1)) * 2.0 - 1.0;
	float a = dot(ga, f), b = dot(gb, f - vec2(1, 0)), c = dot(gc, f - vec2(0, 1)), d = dot(gd, f - vec2(1, 1));
	return 1.4 * mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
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
vec4 unpremul(vec4 c) { return c.a > 1e-5 ? vec4(c.rgb / c.a, c.a) : vec4(0.0); }
vec4 premul(vec4 c) { return vec4(clamp(c.rgb, 0.0, 1.0) * clamp(c.a, 0.0, 1.0), clamp(c.a, 0.0, 1.0)); }
vec4 over(vec4 a, vec4 b) { return a + b * (1.0 - a.a); }
float median3(vec3 v) { return max(min(v.r, v.g), min(max(v.r, v.g), v.b)); }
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
vec3 despill(vec3 c, int mode)
{
	if (mode == 3) c.g = min(c.g, max(c.r, c.b));
	else if (mode == 4) c.b = min(c.b, max(c.r, c.g));
	return c;
}
)";

static const char* kMsdf = R"(
uniform sampler2D uAtlas;
uniform vec2 uAtlasSize;
uniform float uPxRange;
float msdfScreenRange(vec2 uv)
{
	vec2 unitRange = vec2(uPxRange) / uAtlasSize;
	vec2 screenTexSize = vec2(1.0) / max(fwidth(uv), vec2(1e-7));
	return max(0.5 * dot(unitRange, screenTexSize), 1.0);
}
void msdfSample(vec2 uv, out float sdPx, out float trueSdPx)
{
	vec4 s = texture(uAtlas, uv);
	float spr = msdfScreenRange(uv);
	sdPx = (median3(s.rgb) - 0.5) * spr;
	trueSdPx = (s.a - 0.5) * spr;
}
float msdfCoverage(vec2 uv, float bias)
{
	float sd, tsd;
	msdfSample(uv, sd, tsd);
	return clamp(sd + bias + 0.5, 0.0, 1.0);
}
)";

static const char* kTextFSBody = R"(
in vec2 vAtlas;
in vec2 vScreen;
in vec4 vA;
in vec4 vB;
out vec4 fragColor;
uniform vec3 uColor;
uniform vec3 uColor2;
uniform int uLook;
uniform float uOutlinePx;
uniform float uGlow;
uniform sampler2D uIn;
uniform vec2 uMaxUV;
uniform int uMask;
uniform int uMatte;
uniform float uThr;
uniform float uSoft;
uniform float uTime;
void main()
{
	float sd, tsd;
	msdfSample(vAtlas, sd, tsd);
	vec3 col = uColor * vB.y;
	if (uLook == 7) col = mix(uColor2, uColor, clamp(vA.w, 0.0, 1.0)) * vB.y;
	float a;
	if (uLook == 1)
	{
		float w = max(uOutlinePx, 1.0);
		a = clamp(w * 0.5 - abs(sd) + 0.5, 0.0, 1.0);
	}
	else
		a = clamp(sd + 0.5, 0.0, 1.0);
	vec4 o = vec4(col, 1.0) * a;
	if (uLook == 3 || uGlow > 0.001)
	{
		float R = 0.48 * msdfScreenRange(vAtlas);
		float g = (1.0 - smoothstep(0.0, R, -tsd)) * (uLook == 3 ? 0.9 : uGlow);
		vec4 gc = vec4(col * 1.2, 1.0) * g * (1.0 - a) * 0.8;
		o = o + gc;
	}
	o *= vB.x;
	if (uMask == 1)
	{
		vec4 c = texture(uIn, vScreen * uMaxUV);
		o *= matteOf(c, uMatte, uThr, uSoft);
	}
	fragColor = o;
}
)";

static const char* kBgFSBody = R"(
in vec2 vUV;
out vec4 fragColor;
uniform sampler2D uIn;
uniform vec2 uMaxUV;
uniform int uBg;
uniform vec3 uBgColor;
void main()
{
	vec4 src = texture(uIn, vUV * uMaxUV);
	if (uBg == 0) fragColor = vec4(0.0, 0.0, 0.0, 1.0);
	else if (uBg == 1) fragColor = vec4(0.902, 0.886, 0.851, 1.0);
	else if (uBg == 2) fragColor = src;
	else if (uBg == 3) fragColor = vec4(0.0);
	else if (uBg == 5) fragColor = vec4(1.0);
	else fragColor = vec4(uBgColor, 1.0);
}
)";

static const char* kSubjectFSBody = R"(
in vec2 vUV;
out vec4 fragColor;
uniform sampler2D uIn;
uniform vec2 uMaxUV;
uniform int uMatte;
uniform float uThr;
uniform float uSoft;
uniform float uEcho;
uniform vec2 uEchoOff;
uniform vec3 uEchoCol;
void main()
{
	vec4 src = texture(uIn, vUV * uMaxUV);
	float m = matteOf(src, uMatte, uThr, uSoft);
	vec3 rgb = despill(unpremul(src).rgb, uMatte);
	vec4 p = vec4(rgb * m, m);
	if (uEcho > 0.001)
	{
		vec4 s2 = texture(uIn, clamp(vUV + uEchoOff, 0.0, 1.0) * uMaxUV);
		float m2 = matteOf(s2, uMatte, uThr, uSoft);
		vec3 rgb2 = despill(unpremul(s2).rgb, uMatte);
		vec4 e = vec4(uEchoCol * rgb2, 1.0) * (m2 * uEcho * 0.55);
		p = p + e * (1.0 - p.a);
	}
	fragColor = p;
}
)";

static const char* kBlitFS = R"(
#version 410 core
in vec2 vUV;
out vec4 fragColor;
uniform sampler2D uIn;
uniform vec2 uMaxUV;
uniform float uAlpha;
void main()
{
	fragColor = texture(uIn, vUV * uMaxUV) * uAlpha;
}
)";
} // namespace bw

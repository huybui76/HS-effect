// HS W Lyric - GLSL stages extracted verbatim from 404 FX LyricCut 1.0.0
#pragma once

namespace ly
{
static const char* kFullVS = R"(
#version 410 core
out vec2 vUV;
void main()
{
	vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
	vUV = p;
	gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)";

static const char* kTextVS = R"(
#version 410 core
layout(location = 0) in vec4 aPosUV;
layout(location = 1) in vec4 aA;
layout(location = 2) in vec4 aB;
uniform vec2 uViewport;
out vec2 vAtlas;
out vec2 vScreen;   // 0..1 screen uv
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
float luma(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }
vec4 unpremul(vec4 c) { return c.a > 1e-5 ? vec4(c.rgb / c.a, c.a) : vec4(0.0); }
vec4 premul(vec4 c) { return vec4(clamp(c.rgb, 0.0, 1.0) * clamp(c.a, 0.0, 1.0), clamp(c.a, 0.0, 1.0)); }
// premultiplied a over b
vec4 over(vec4 a, vec4 b) { return a + b * (1.0 - a.a); }
float median3(vec3 v) { return max(min(v.r, v.g), min(max(v.r, v.g), v.b)); }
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
// signed distance in screen pixels (positive inside); trueDist from alpha channel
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
	// the multi-channel median keeps corners sharp; within the anti-aliasing band it never differs from
	// the true distance by a pixel, so a larger difference is an edge-colouring artefact (thin lines leaking
	// out of junctions along extended edges): trust the true distance there
	if (abs(sd - tsd) > 1.0)
		sd = tsd;
	return clamp(sd + bias + 0.5, 0.0, 1.0);
}
)";

// lc_bg - background flash (pass 0) and floor-shadow projection (pass 1)
static const char* kBgFS = R"(
#version 410 core
//#include common
in vec2 vUV;
out vec4 fragColor;
uniform sampler2D uIn;
uniform vec2 uMaxUV;
uniform vec4 uBg;          // premultiplied background
uniform int uMatte;
uniform float uThr;
uniform float uSoft;
uniform float uShadow;
uniform float uShLen;
uniform float uShSlope;
uniform float uFloorY;
uniform float uAspect;
uniform vec2 uPx;
uniform float uFlash;
uniform vec3 uFlashCol;
uniform int uPass;         // 0: background, 1: floor shadow only (blended over the words)
uniform sampler2D uFeet;
uniform int uAutoFloor;
float am(vec2 uv)
{
	if (uv.x < 0.0 || uv.y < 0.0 || uv.x > 1.0 || uv.y > 1.0) return 0.0;
	return matteOf(texture(uIn, uv * uMaxUV), uMatte, uThr, uSoft);
}
void main()
{
	vec2 uv = vUV;
	if (uPass == 0)
	{
		fragColor = vec4(mix(uBg.rgb, uFlashCol * uBg.a, uFlash), uBg.a);
		return;
	}
	vec4 o = vec4(0.0);
	float floorY = uFloorY;
	if (uAutoFloor == 1)
	{
		vec4 ft = texelFetch(uFeet, ivec2(0, 0), 0);
		if (ft.g > 0.5) floorY = ft.r;
	}
	if (uShadow > 0.0 && uv.y < floorY + 0.02)
	{
		// the silhouette laid down on the floor: a point h above the floor lands h*len to the right, h*slope lower
		float h = (floorY - uv.y) / max(uShSlope, 0.02);
		if (h >= 0.0)
		{
			vec2 s = vec2(uv.x - h * uShLen / uAspect, floorY + h);
			float spread = (1.5 + h * 220.0);
			float a = 0.0;
			a += am(s) * 0.4;
			a += am(s + vec2(uPx.x * spread, 0.0)) * 0.15;
			a += am(s - vec2(uPx.x * spread, 0.0)) * 0.15;
			a += am(s + vec2(0.0, uPx.y * spread)) * 0.15;
			a += am(s - vec2(0.0, uPx.y * spread)) * 0.15;
			a *= uShadow * (1.0 - smoothstep(0.0, 0.9, h)) * smoothstep(-0.004, 0.004, floorY - uv.y + 0.004);
			o = vec4(0.0, 0.0, 0.0, a * 0.85);
		}
	}
	fragColor = o;
}
)";

// lc_person - performer looks
static const char* kPersonFS = R"(
#version 410 core
//#include common
in vec2 vUV;
out vec4 fragColor;
uniform sampler2D uIn;
uniform vec2 uMaxUV;
uniform int uMatte;
uniform float uThr;
uniform float uSoft;
uniform int uLook;
uniform vec3 uAccent;
uniform float uPosterThr;
uniform float uDetail;
uniform float uRim;
uniform vec2 uOffset;
uniform vec2 uPx;
uniform float uMix;
vec4 src(vec2 uv) { return texture(uIn, clamp(uv, 0.0, 1.0) * uMaxUV); }
float am(vec2 uv)
{
	if (uv.x < 0.0 || uv.y < 0.0 || uv.x > 1.0 || uv.y > 1.0) return 0.0;
	return matteOf(src(uv), uMatte, uThr, uSoft);
}
void main()
{
	vec2 uv = vUV;
	vec4 s = src(uv);
	if (uLook < 0) { fragColor = s; return; }
	float m = matteOf(s, uMatte, uThr, uSoft);
	vec3 c = despill(unpremul(s).rgb, uMatte);
	float L = luma(c);
	vec3 col = c;
	vec4 o = vec4(0.0);
	if (uLook == 0)
		col = clamp((c - 0.5) * 1.12 + 0.5, 0.0, 1.0);
	else if (uLook == 1)
	{
		// white poster: local contrast threshold -> white body, black detail lines
		float r = 6.0;
		float lb = 0.0;
		lb += luma(src(uv + vec2(uPx.x * r, 0.0)).rgb);
		lb += luma(src(uv - vec2(uPx.x * r, 0.0)).rgb);
		lb += luma(src(uv + vec2(0.0, uPx.y * r)).rgb);
		lb += luma(src(uv - vec2(0.0, uPx.y * r)).rgb);
		lb *= 0.25;
		float v = L * 0.7 + (L - lb / max(s.a, 0.05)) * (1.5 + 5.0 * uDetail) + 0.18;
		float w = smoothstep(uPosterThr - 0.03, uPosterThr + 0.03, v);
		col = mix(vec3(0.02), vec3(0.98), w);
	}
	else if (uLook == 2) col = vec3(0.015);
	else if (uLook == 3) col = uAccent;
	else if (uLook == 4)
	{
		// dark performer with an accent rim on the left edge
		float e = 0.0;
		vec2 d = vec2(uPx.x, uPx.y * 0.5) * (2.0 + 10.0 * uRim);
		e = clamp(m - am(uv + d), 0.0, 1.0);
		float e2 = clamp(m - am(uv - d * 0.6), 0.0, 1.0) * 0.35;
		col = mix(c * 0.28, uAccent, clamp(e * 1.6 + e2, 0.0, 1.0));
	}
	else if (uLook == 5) col = clamp((c - 0.5) * 1.12 + 0.5, 0.0, 1.0);
	else if (uLook == 6) col = 1.0 - c;
	else if (uLook == 7)
	{
		// tri-tone poster: white lights, accent mid-tones, black shadows
		float v = L * 1.15;
		col = v > uPosterThr + 0.08 ? vec3(0.98) : (v > uPosterThr - 0.12 ? uAccent : vec3(0.02));
	}
	o = vec4(col * m, m);
	if (uLook == 5)
	{
		// accent copy offset behind the performer
		float mo = am(uv - uOffset);
		vec4 g = vec4(uAccent * mo, mo);
		o = o + g * (1.0 - o.a);
	}
	fragColor = o * uMix;
}
)";

// lc_word - MSDF lyric word
static const char* kWordFS = R"(
#version 410 core
//#include common
//#include msdf
in vec2 vAtlas;
in vec2 vScreen;
in vec4 vA;
in vec4 vB;
out vec4 fragColor;
uniform vec3 uColor;
uniform float uWipe;
void main()
{
	if (vScreen.x > uWipe) discard;
	float c = msdfCoverage(vAtlas, 0.0) * vB.x;
	fragColor = vec4(uColor * c, c);
}
)";

// lc_cols - floor height per screen column
static const char* kColsFS = R"(
#version 410 core
//#include common
out vec4 fragColor;
uniform sampler2D uIn;
uniform vec2 uMaxUV;
uniform int uMatte;
uniform float uThr;
uniform float uSoft;
float am(vec2 uv) { return matteOf(texture(uIn, uv * uMaxUV), uMatte, uThr, uSoft); }
void main()
{
	float x = (floor(gl_FragCoord.x) + 0.5) / 96.0;
	float found = 9.0;
	float prev = 0.0;
	for (int j = 0; j < 160; j++)
	{
		float y = (float(j) + 0.5) / 160.0 * 0.85;
		float m = am(vec2(x, y));
		if (m > 0.5 && prev > 0.5) { found = y - 0.85 / 160.0; break; }
		prev = m;
	}
	fragColor = vec4(found, 0.0, 0.0, 1.0);
}
)";

// lc_feet - reduce 96 column heights to one smoothed floor line
static const char* kFeetFS = R"(
#version 410 core
out vec4 fragColor;
uniform sampler2D uCols;
uniform sampler2D uPrev;
uniform float uEase;
void main()
{
	float lo = 9.0;
	for (int i = 0; i < 96; i++)
		lo = min(lo, texelFetch(uCols, ivec2(i, 0), 0).r);
	vec4 p = texelFetch(uPrev, ivec2(0, 0), 0);
	if (lo > 2.0) { fragColor = vec4(p.r, max(0.0, p.g - 0.1), 0.0, 1.0); return; }
	float y = (p.g > 0.5 && abs(p.r - lo) < 0.15) ? mix(p.r, lo, uEase) : lo;
	fragColor = vec4(y, min(1.0, p.g + 0.5), 0.0, 1.0);
}
)";
} // namespace ly

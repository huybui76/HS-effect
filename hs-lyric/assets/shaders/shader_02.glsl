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

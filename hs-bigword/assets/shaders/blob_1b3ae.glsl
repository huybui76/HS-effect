#version 410 core
//#include common
//#include msdf
in vec2 vAtlas;
in vec2 vScreen;
in vec4 vA;
in vec4 vB;     // x: glyph alpha, y: colour scale (shadow layers), z: hue shift, w: glitch slice id
out vec4 fragColor;
uniform vec3 uColor;
uniform vec3 uColor2;
uniform int uLook;
uniform float uOutlinePx;
uniform float uGlow;
uniform sampler2D uIn;
uniform vec2 uMaxUV;
uniform int uMask;        // 0 none, 1 only inside subject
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

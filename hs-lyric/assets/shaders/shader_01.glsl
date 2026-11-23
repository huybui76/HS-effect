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

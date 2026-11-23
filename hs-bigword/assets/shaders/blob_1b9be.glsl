#version 410 core
//#include common
in vec2 vUV;
out vec4 fragColor;
uniform sampler2D uIn;
uniform sampler2DArray uHist;
uniform vec2 uMaxUV;
uniform int uMatte;
uniform float uThr;
uniform float uSoft;
uniform float uEcho;
uniform float uLayerA;
uniform float uLayerB;
uniform int uBgIsOriginal;
void main()
{
	vec4 src = texture(uIn, vUV * uMaxUV);
	float m = matteOf(src, uMatte, uThr, uSoft);
	vec3 rgb = despill(unpremul(src).rgb, uMatte);
	vec4 o = vec4(0.0);
	if (uEcho > 0.001)
	{
		vec2 b = texture(uHist, vec3(vUV, uLayerB)).rg;
		vec2 a = texture(uHist, vec3(vUV, uLayerA)).rg;
		vec4 gB = vec4(vec3(0.05, 0.75, 0.45) * (0.5 + 0.6 * b.r), 1.0) * b.g * uEcho * 0.9;
		vec4 gA = vec4(vec3(0.95, 0.12, 0.10) * (0.5 + 0.6 * a.r), 1.0) * a.g * uEcho * 0.9;
		o = gA + gB * (1.0 - gA.a);
	}
	vec4 p = vec4(rgb * m, m);
	fragColor = p + o * (1.0 - p.a);
}

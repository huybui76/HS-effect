#version 410 core
//#include common
in vec2 vUV;
out vec4 fragColor;
uniform sampler2D uIn;
uniform vec2 uMaxUV;
uniform int uMatte;
uniform float uThr;
uniform float uSoft;
void main()
{
	vec4 c = texture(uIn, vUV * uMaxUV);
	float m = matteOf(c, uMatte, uThr, uSoft);
	fragColor = vec4(luma(unpremul(c).rgb), m, 0.0, 1.0);
}

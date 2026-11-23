#version 410 core
//#include common
in vec2 vUV;
out vec4 fragColor;
uniform sampler2D uIn;
uniform vec2 uMaxUV;
uniform int uBg;          // 0 black 1 cream 2 original 3 transparent 4 custom 5 white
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

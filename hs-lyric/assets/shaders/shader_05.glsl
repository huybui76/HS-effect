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

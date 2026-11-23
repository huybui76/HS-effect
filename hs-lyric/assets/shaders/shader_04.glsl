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

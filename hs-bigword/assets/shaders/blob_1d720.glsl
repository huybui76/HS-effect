#version 410 core
//#include common
//#include msdf
in vec2 vAtlas;
in vec2 vScreen;
in vec4 vA;
in vec4 vB;
out vec4 fragColor;
void main()
{
	float sd, tsd;
	msdfSample(vAtlas, sd, tsd);
	float fill = clamp(sd + 0.5, 0.0, 1.0);
	float R = 0.45 * msdfScreenRange(vAtlas);
	float edge = 1.0 - smoothstep(0.0, R, -tsd);
	// premultiplied: white fill over a soft black edge
	vec4 e = vec4(0.0, 0.0, 0.0, 1.0) * edge * vB.y;
	vec4 f = vec4(1.0) * fill * vB.x;
	fragColor = f + e * (1.0 - f.a);
}

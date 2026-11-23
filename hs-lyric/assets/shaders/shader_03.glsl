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

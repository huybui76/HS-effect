#version 410 core
layout(location = 0) in vec4 aPosUV;
layout(location = 1) in vec4 aA;
layout(location = 2) in vec4 aB;
uniform vec2 uViewport;
out vec2 vAtlas;
out vec2 vScreen;   // 0..1 screen uv
out vec4 vA;
out vec4 vB;
void main()
{
	vAtlas = aPosUV.zw;
	vScreen = aPosUV.xy / uViewport;
	vA = aA;
	vB = aB;
	gl_Position = vec4(vScreen * 2.0 - 1.0, 0.0, 1.0);
}

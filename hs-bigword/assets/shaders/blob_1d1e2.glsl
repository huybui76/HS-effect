
uniform sampler2D uAtlas;
uniform vec2 uAtlasSize;
uniform float uPxRange;
float msdfScreenRange(vec2 uv)
{
	vec2 unitRange = vec2(uPxRange) / uAtlasSize;
	vec2 screenTexSize = vec2(1.0) / max(fwidth(uv), vec2(1e-7));
	return max(0.5 * dot(unitRange, screenTexSize), 1.0);
}
// signed distance in screen pixels (positive inside); trueDist from alpha channel
void msdfSample(vec2 uv, out float sdPx, out float trueSdPx)
{
	vec4 s = texture(uAtlas, uv);
	float spr = msdfScreenRange(uv);
	sdPx = (median3(s.rgb) - 0.5) * spr;
	trueSdPx = (s.a - 0.5) * spr;
}
float msdfCoverage(vec2 uv, float bias)
{
	float sd, tsd;
	msdfSample(uv, sd, tsd);
	return clamp(sd + bias + 0.5, 0.0, 1.0);
}

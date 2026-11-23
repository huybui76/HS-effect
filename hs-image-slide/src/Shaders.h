// HS Image Slide - GLSL shaders (original code)
#pragma once

namespace hs
{
static const char* kQuadVS = R"(
#version 410 core
layout(location = 0) in vec2 aCorner;
uniform vec4 uP[4];
uniform vec2 uUV[4];
out vec2 vUV;
void main()
{
	int i = int(aCorner.x + 0.5) + 2 * int(aCorner.y + 0.5);
	gl_Position = uP[i];
	vUV = uUV[i];
}
)";

static const char* kPageFS = R"(
#version 410 core
in vec2 vUV;
out vec4 fragColor;
uniform sampler2D uTex;
uniform vec2  uSize;
uniform float uRadius;
uniform float uAlpha;
uniform float uBlur;
uniform int   uMode;
uniform vec4  uWipe;
uniform vec2  uOut;
uniform int   uCurl;
uniform vec4  uCurlBox;
uniform vec4  uCurlP;
uniform int   uAxis;
uniform int   uDir;

vec4 texAt(vec2 uv)
{
	if (uBlur <= 0.0)
		return texture(uTex, clamp(uv, 0.0, 1.0));
	vec4 s = vec4(0.0);
	float tot = 0.0;
	float r = uBlur * 0.010;
	for (int y = -1; y <= 1; ++y)
		for (int x = -1; x <= 1; ++x)
		{
			float w = exp(-0.7 * float(x * x + y * y));
			s += texture(uTex, clamp(uv + vec2(x, y) * r, 0.0, 1.0)) * w;
			tot += w;
		}
	return s / tot;
}

float roundMask(vec2 d)
{
	if (uRadius <= 0.5)
		return 1.0;
	vec2 p = (d - 0.5) * uSize;
	vec2 b = uSize * 0.5 - vec2(uRadius);
	vec2 q = abs(p) - b;
	float dist = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - uRadius;
	return clamp(0.5 - dist, 0.0, 1.0);
}

// page coordinate (pixels, y down) -> texture uv
vec2 pageUV(vec2 px)
{
	return vec2(px.x / uCurlBox.z, 1.0 - px.y / uCurlBox.w);
}

vec2 srcPx(vec2 sp, float dist)
{
	float W = uCurlBox.z, H = uCurlBox.w;
	if (uAxis == 0)
		return vec2((uDir > 0) ? (W - dist) : dist, sp.y);
	return vec2(sp.x, (uDir > 0) ? (H - dist) : dist);
}

vec4 curlPage()
{
	vec2 sp = vec2(gl_FragCoord.x, uOut.y - gl_FragCoord.y) - uCurlBox.xy;
	float W = uCurlBox.z, H = uCurlBox.w;
	float X = (uAxis == 0) ? ((uDir > 0) ? (W - sp.x) : sp.x)
	                       : ((uDir > 0) ? (H - sp.y) : sp.y);
	float F = uCurlP.x;
	float r = max(uCurlP.y, 1.0);

	if (X >= F)
		return texAt(pageUV(srcPx(sp, X)));

	float a = (F - X) / r;
	if (a < 3.14159265)
	{
		float dist = F - r * sin(a);
		if (dist >= 0.0 && dist <= ((uAxis == 0) ? W : H))
		{
			vec4 c = texAt(pageUV(srcPx(sp, dist)));
			if (a > 1.5707963)
			{
				// back of the paper
				float sh = 0.80 + 0.20 * sin(a);
				c.rgb = mix(vec3(0.94), c.rgb, 0.10) * sh;
				c.a = max(c.a, 0.85);
			}
			else
			{
				c.rgb *= 0.72 + 0.28 * cos(a);
			}
			return c;
		}
	}

	// revealed area: transparent, with the shadow the fold casts on the page below
	float shadow = 1.0 - smoothstep(0.0, r * 1.7, F - X);
	return vec4(0.0, 0.0, 0.0, 0.40 * shadow);
}

void main()
{
	vec4 c;
	if (uCurl == 1)
	{
		c = curlPage();
		if (c.a <= 0.0)
		{
			fragColor = vec4(0.0);
			return;
		}
	}
	else
	{
		c = texAt(vUV);
		float m = roundMask(vUV);
		if (m <= 0.0)
		{
			fragColor = vec4(0.0);
			return;
		}
		c *= m;
	}

	// straight -> premultiplied
	c.rgb *= c.a;
	float w = uAlpha;
	if (uMode != 0)
	{
		vec2 sp = vec2(gl_FragCoord.x, uOut.y - gl_FragCoord.y);
		float m = smoothstep(uWipe.z - uWipe.w, uWipe.z + uWipe.w, dot(sp, uWipe.xy));
		w *= (uMode == 1) ? (1.0 - m) : m;
	}
	fragColor = c * w;
}
)";

static const char* kRectFS = R"(
#version 410 core
in vec2 vUV;
out vec4 fragColor;
uniform vec4  uColor;
uniform vec2  uSize;
uniform float uRadius;
uniform float uSoft;
void main()
{
	vec2 p = (vUV - 0.5) * uSize;
	float r = min(uRadius, 0.5 * min(uSize.x, uSize.y));
	vec2 b = uSize * 0.5 - vec2(r);
	vec2 q = abs(p) - b;
	float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
	float a = (uSoft > 0.5) ? (1.0 - smoothstep(-uSoft, uSoft, d)) : clamp(0.5 - d, 0.0, 1.0);
	fragColor = uColor * a;
}
)";

static const char* kBlurFillFS = R"(
#version 410 core
in vec2 vUV;
out vec4 fragColor;
uniform sampler2D uTex;
uniform float uDim;
void main()
{
	vec4 c = texture(uTex, vUV);
	c.rgb *= c.a * uDim;
	c.a = 1.0;
	fragColor = c;
}
)";

static const char* kTextFS = R"(
#version 410 core
in vec2 vUV;
out vec4 fragColor;
uniform sampler2D uTex;
uniform vec4 uColor;
void main()
{
	vec4 t = texture(uTex, vUV);
	fragColor = t * uColor;
}
)";
} // namespace hs

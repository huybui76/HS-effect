// HS Make Color Effect - GLSL (colour stage implementation)
#pragma once

namespace hs
{
static const char* kFullVS = R"(
#version 410 core
layout( location = 0 ) in vec2 aPos;
layout( location = 1 ) in vec2 aUV;
out vec2 vUV;
void main()
{
	vUV = aUV;
	gl_Position = vec4( aPos, 0.0, 1.0 );
}
)";

static const char* kEffectFS = R"(
#version 410 core
in vec2 vUV;
out vec4 fragColor;

uniform sampler2D InputTexture;
uniform vec2  uMaxUV;
uniform vec2  uRes;

uniform vec3  uPal[ 8 ];
uniform int   uPalN;
uniform vec2  uSRes;
uniform float uT;
uniform float uBlurT;
uniform int   uBlurN;
uniform int   uStyle;
uniform float uScale;
uniform float uAngle;
uniform float uSoft;
uniform float uCount;
uniform vec2  uCenter;
uniform vec2  uDir;
uniform float uExt;
uniform vec2  uSplitDir;
uniform int   uMode;
uniform int   uLayout;
uniform float uBands;
uniform float uBlend;
uniform float uGap;
uniform float uTail;
uniform float uPixels;
uniform float uStripPos;
uniform float uStripSize;

uniform int   uSrcOn;
uniform int   uApply;
uniform float uSrcMix;
uniform float uSrcBright;
uniform float uSrcSat;
uniform mat3  uSrcHueMat;

uniform float uColorMix;
uniform vec3  uColor;
uniform float uSat;
uniform float uInvert;
uniform float uColorizeMix;
uniform vec3  uColorize;
uniform float uHue;
uniform mat3  uHueM;
uniform vec3  uGain;
uniform float uExposure;
uniform float uContrast;
uniform float uGamma;
uniform float uDarken;
uniform float uTemp;
uniform float uTint;
uniform float uBlackout;

uniform int   uMapMode;
uniform float uMapMix;
uniform float uMapPhase;
uniform vec2  uMapDir;
uniform float uMapSoft;
uniform vec3  uMapPal[ 8 ];
uniform int   uMapPalN;

const float PI  = 3.14159265359;
const float TAU = 6.28318530718;

float h12( vec2 p )
{
	vec3 q = fract( vec3( p.xyx ) * 0.1031 );
	q += dot( q, q.yzx + 33.33 );
	return fract( ( q.x + q.y ) * q.z );
}

float lum( vec3 c ) { return dot( c, vec3( 0.2126, 0.7152, 0.0722 ) ); }
float blendLum( vec3 c ) { return dot( c, vec3( 0.3, 0.59, 0.11 ) ); }

float stopBlend( float f, float soft )
{
	soft = clamp( soft, 0.0, 1.0 );
	if( soft <= 0.5 )
	{
		float w = max( soft * 2.0, 0.002 );
		return clamp( ( f - 0.5 ) / w + 0.5, 0.0, 1.0 );
	}
	float e = f * f * ( 3.0 - 2.0 * f );
	return mix( f, e, ( soft - 0.5 ) * 2.0 );
}

vec3 palClamp( float t, float soft )
{
	if( uPalN <= 1 )
		return uPal[ 0 ];
	float n  = float( uPalN - 1 );
	float x  = clamp( t, 0.0, 1.0 ) * n;
	float fi = min( floor( x ), n - 1.0 );
	int i    = int( fi );
	return mix( uPal[ i ], uPal[ i + 1 ], stopBlend( x - fi, soft ) );
}

vec3 palMirror( float t, float soft )
{
	return palClamp( 1.0 - abs( fract( t * 0.5 ) * 2.0 - 1.0 ), soft );
}

vec3 palWrap( float t, float soft )
{
	if( uPalN <= 1 )
		return uPal[ 0 ];
	float n  = float( uPalN );
	float x  = fract( t ) * n;
	float fi = min( floor( x ), n - 1.0 );
	int i    = int( fi );
	int j    = i + 1;
	if( j >= uPalN )
		j = 0;
	return mix( uPal[ i ], uPal[ j ], stopBlend( x - fi, soft ) );
}

vec3 palIndex( float k )
{
	float n = float( max( uPalN, 1 ) );
	int i   = int( mod( floor( k ), n ) );
	return uPal[ i ];
}

float gPhase;
float sAspect() { return uSRes.x / max( uSRes.y, 1.0 ); }

vec3 solidColor()
{
	float k = floor( gPhase );
	float f = gPhase - k;
	float s = clamp( uSoft, 0.0, 1.0 );
	float e;
	if( s <= 0.5 )
		e = clamp( ( f - ( 1.0 - 2.0 * s ) ) / max( 2.0 * s, 0.001 ), 0.0, 1.0 );
	else
		e = mix( f, f * f * ( 3.0 - 2.0 * f ), ( s - 0.5 ) * 2.0 );
	return mix( palIndex( k ), palIndex( k + 1.0 ), e );
}

vec3 splitColor( vec2 p )
{
	vec3 a = uPal[ 0 ];
	vec3 b = uPal[ min( 1, uPalN - 1 ) ];
	float w = 0.0015 + pow( uSoft, 3.0 ) * 0.35;
	float n = max( floor( uCount + 0.5 ), 1.0 );
	if( n <= 1.0 )
	{
		float d = dot( p, uSplitDir ) / max( uScale, 0.05 );
		return mix( a, b, smoothstep( -w, w, d ) );
	}
	float d   = dot( p, uDir ) / ( uExt * 2.0 ) / max( uScale, 0.05 );
	float x   = d * n - gPhase * 0.5;
	float tri = abs( fract( x * 0.5 ) * 2.0 - 1.0 );
	return mix( a, b, smoothstep( 0.5 - w, 0.5 + w, tri ) );
}

vec3 linearColor( vec2 p )
{
	float d = dot( p, uDir ) / ( uExt * 2.0 );
	float t = d / max( uScale, 0.05 ) * max( uCount, 1.0 ) + 0.5 + gPhase * 0.25;
	return palMirror( t, uSoft );
}

vec3 radialColor( vec2 p )
{
	vec2 q    = p - uCenter;
	float maxd = length( vec2( sAspect(), 1.0 ) * 0.5 );
	float t    = length( q ) / maxd / max( uScale, 0.05 ) * max( uCount, 1.0 ) - gPhase * 0.25;
	return palMirror( t, uSoft );
}

vec3 angularColor( vec2 p )
{
	vec2 q = p - uCenter;
	float t = ( atan( q.y, q.x ) - uAngle ) / TAU + gPhase * 0.125;
	return palWrap( t * max( floor( uCount + 0.5 ), 1.0 ), uSoft );
}

vec3 bands603010( float x )
{
	float f = fract( x );
	return f < 0.6 ? uPal[ 0 ] : ( f < 0.9 ? uPal[ min( 1, uPalN - 1 ) ] : uPal[ min( 2, uPalN - 1 ) ] );
}

vec3 split603010( vec2 p )
{
	float d = dot( p, uDir ) / ( uExt * 2.0 ) + 0.5;
	float x = d / max( uScale, 0.05 ) * max( floor( uCount + 0.5 ), 1.0 ) - gPhase * 0.25;
	float w = pow( uSoft, 3.0 ) * 0.1 + 0.0004;
	return ( bands603010( x - w ) + bands603010( x - w * 0.5 ) + bands603010( x ) +
	         bands603010( x + w * 0.5 ) + bands603010( x + w ) ) * 0.2;
}

float n7() { return float( clamp( uPalN, 1, 8 ) ); }
vec3 col7( float k )
{
	int i = int( mod( floor( k ), n7() ) );
	return uPal[ i ];
}
vec3 col7s( float x, float soft )
{
	return mix( col7( floor( x ) ), col7( floor( x ) + 1.0 ), stopBlend( fract( x ), soft ) );
}

float gapMask( float f, float gap, float aaf )
{
	if( gap <= 0.001 )
		return 1.0;
	return 1.0 - smoothstep( 1.0 - gap - aaf, 1.0 - gap + aaf, f );
}

vec3 color7( vec2 uv, vec2 p )
{
	float asp  = sAspect();
	float px   = 1.0 / max( uSRes.y, 1.0 );
	float s    = 0.0;
	float a    = 0.0;
	float mask = 1.0;
	float slen = 1.0;

	if( uLayout == 0 )
	{
		vec2 pc = p - uCenter;
		s       = dot( pc, uDir ) / ( 2.0 * uExt ) + 0.5;
		a       = dot( pc, vec2( -uDir.y, uDir.x ) );
		slen    = 2.0 * uExt;
	}
	else if( uLayout == 1 || uLayout == 2 )
	{
		bool h    = uLayout == 1;
		s         = h ? uv.x : uv.y;
		float hw  = max( uStripSize, 0.002 ) * 0.5;
		float d   = h ? abs( uv.y - uStripPos ) : abs( uv.x - uStripPos );
		float aau = h ? 1.0 / max( uSRes.y, 1.0 ) : 1.0 / max( uSRes.x, 1.0 );
		mask      = 1.0 - smoothstep( hw - aau, hw + aau, d );
		a         = ( h ? ( uv.y - uStripPos ) : ( uv.x - uStripPos ) ) / ( hw * 2.0 );
		slen      = h ? asp : 1.0;
	}
	else if( uLayout == 3 )
	{
		float t = max( uStripSize, 0.002 ) * 0.25;
		vec2 q  = vec2( uv.x * asp, uv.y );
		float dl = q.x, dr = asp - q.x, db = q.y, dt = 1.0 - q.y;
		float dmin = min( min( dl, dr ), min( db, dt ) );
		mask = 1.0 - smoothstep( t - px, t + px, dmin );
		float per = 2.0 * ( asp + 1.0 );
		float pos;
		if( dmin == dt ) pos = q.x;
		else if( dmin == dr ) pos = asp + ( 1.0 - q.y );
		else if( dmin == db ) pos = asp + 1.0 + ( asp - q.x );
		else pos = 2.0 * asp + 1.0 + q.y;
		s    = pos / per;
		a    = dmin / t - 0.5;
		slen = per;
	}
	else
	{
		vec2 q = p - uCenter;
		float r = 0.05 + uStripPos * 0.45;
		float t = max( uStripSize, 0.002 ) * 0.25;
		float d = abs( length( q ) - r );
		mask = 1.0 - smoothstep( t * 0.5 - px, t * 0.5 + px, d );
		s    = atan( q.y, q.x ) / TAU + 0.5;
		a    = ( length( q ) - r ) / t;
		slen = TAU * r;
	}

	float led = 1.0;
	if( uPixels >= 1.0 )
	{
		float n  = floor( uPixels );
		float fs = fract( s * n );
		s        = ( floor( s * n ) + 0.5 ) / n;
		if( uLayout != 0 )
		{
			float cellLen = slen / n;
			float across  = ( uLayout == 3 || uLayout == 4 )
			                    ? max( uStripSize, 0.002 ) * 0.25
			                    : max( uStripSize, 0.002 ) * ( uLayout == 1 ? 1.0 : asp );
			vec2 lp   = vec2( ( fs - 0.5 ) * cellLen, a * across );
			float rad = 0.42 * min( cellLen, across );
			led       = 1.0 - smoothstep( rad - px, rad + px, length( lp ) );
		}
		else
			led = 1.0 - smoothstep( 0.38, 0.5, abs( fs - 0.5 ) );
	}

	float bands = max( uBands, 0.05 );
	vec3 c = vec3( 0.0 );
	float k = 1.0;
	float N = n7();
	float aaf = 1.5 * px / max( slen, 0.001 ) * N * bands;

	if( uMode == 0 )
	{
		float x = s * N * bands - gPhase;
		c = col7s( x, uBlend );
		k = gapMask( fract( x ), uGap, aaf );
	}
	else if( uMode == 1 )
	{
		float x = s * N * bands + 0.9 * sin( a * TAU * 1.3 + gPhase * 0.6 ) - gPhase;
		c = col7s( x, uBlend );
		k = gapMask( fract( x ), uGap, aaf );
	}
	else if( uMode == 2 )
	{
		c = col7( gPhase );
		k = 1.0 - step( 1.0 - uGap, fract( gPhase ) );
	}
	else if( uMode == 3 )
		c = col7s( gPhase, 1.0 );
	else if( uMode == 4 )
	{
		float duty = 0.08 + uTail * 0.6;
		c = col7( gPhase );
		k = step( fract( gPhase ), duty );
	}
	else if( uMode == 5 )
	{
		float x = s * bands - gPhase / N;
		float u = fract( x );
		float tail = 0.04 + uTail * 0.9;
		k = pow( smoothstep( 1.0 - tail, 1.0, u ), 1.6 );
		c = mix( col7( floor( x ) * 3.0 + floor( gPhase / N ) ), vec3( 1.0 ),
		         smoothstep( 0.97, 1.0, u ) * 0.6 );
	}
	else if( uMode == 6 )
	{
		float x = length( p - uCenter ) * N * bands - gPhase;
		c = col7s( x, uBlend );
		k = gapMask( fract( x ), uGap, 1.5 * px * N * bands );
	}
	else if( uMode == 7 )
	{
		vec2 q = p - uCenter;
		float x = ( atan( q.y, q.x ) / TAU + 0.5 ) *
		              N * max( floor( bands + 0.5 ), 1.0 ) + gPhase;
		c = col7s( x, uBlend );
		k = gapMask( fract( x ), uGap, 0.01 );
	}
	else if( uMode == 8 )
	{
		c = col7( gPhase );
		float b = sin( fract( gPhase ) * PI );
		k = b * b;
	}
	else if( uMode == 9 )
	{
		float nseg = max( floor( N * bands + 0.5 ), 1.0 );
		float x    = s * nseg;
		c = col7( floor( x ) + floor( gPhase ) );
		k = gapMask( fract( x ), max( uGap, 0.0 ), aaf / N / bands * nseg );
	}
	else if( uMode == 10 )
	{
		float cells = max( 4.0 * N * bands, 2.0 );
		vec2 id = floor( vec2( s * cells,
		                       ( a + 0.5 ) * ( uLayout == 0 ? cells / max( slen, 0.01 ) : 1.0 ) ) );
		float h  = h12( id );
		float ph = fract( h * 7.31 + gPhase * ( 0.15 + 0.35 * h12( id + 3.7 ) ) );
		k        = pow( 1.0 - ph, 1.5 + ( 1.0 - uTail ) * 5.0 );
		c        = col7( h * N + floor( gPhase * 0.5 + h * 13.0 ) );
	}
	else
	{
		c = ( s < fract( gPhase ) ) ? col7( floor( gPhase ) ) : col7( floor( gPhase ) - 1.0 );
		k = 1.0;
	}

	return c * ( k * mask * led );
}

vec3 styleAt( vec2 uv )
{
	vec2 p = ( uv - 0.5 ) * vec2( sAspect(), 1.0 );
	vec2 q = p - uCenter;
	if( uStyle == 0 ) return solidColor();
	if( uStyle == 1 ) return splitColor( q );
	if( uStyle == 2 ) return linearColor( q );
	if( uStyle == 3 ) return radialColor( p );
	if( uStyle == 4 ) return angularColor( p );
	if( uStyle == 5 ) return split603010( q );
	return color7( uv, p );
}

vec3 styleColor( vec2 uv )
{
	if( uBlurN <= 1 )
	{
		gPhase = uT;
		return styleAt( uv );
	}
	vec3 acc = vec3( 0.0 );
	float n  = float( uBlurN );
	for( int i = 0; i < 6; ++i )
	{
		if( i >= uBlurN )
			break;
		gPhase = uT - uBlurT * ( ( float( i ) + 0.5 ) / n - 0.5 );
		acc += styleAt( uv );
	}
	return acc / n;
}

vec3 mapWrap( float t, float soft )
{
	if( uMapPalN <= 1 )
		return uMapPal[ 0 ];
	float n  = float( uMapPalN );
	float x  = fract( t ) * n;
	float fi = min( floor( x ), n - 1.0 );
	int i    = int( fi );
	int j    = i + 1;
	if( j >= uMapPalN )
		j = 0;
	return mix( uMapPal[ i ], uMapPal[ j ], stopBlend( x - fi, soft ) );
}

vec3 mapClamp( float t, float soft )
{
	if( uMapPalN <= 1 )
		return uMapPal[ 0 ];
	float n  = float( uMapPalN - 1 );
	float x  = clamp( t, 0.0, 1.0 ) * n;
	float fi = min( floor( x ), n - 1.0 );
	int i    = int( fi );
	return mix( uMapPal[ i ], uMapPal[ i + 1 ], stopBlend( x - fi, soft ) );
}

float mapN() { return float( clamp( uMapPalN, 1, 8 ) ); }
vec3 mapCol7( float k ) { return uMapPal[ int( mod( floor( k ), mapN() ) ) ]; }

vec3 clipColor( vec3 c )
{
	float l = blendLum( c );
	float n = min( c.r, min( c.g, c.b ) ), x = max( c.r, max( c.g, c.b ) );
	if( n < 0.0 ) c = l + ( c - l ) * l / max( l - n, 1e-5 );
	if( x > 1.0 ) c = l + ( c - l ) * ( 1.0 - l ) / max( x - l, 1e-5 );
	return c;
}
vec3 setLum( vec3 c, float l ) { return clipColor( c + ( l - blendLum( c ) ) ); }

vec4 tex( vec2 uv ) { return texture( InputTexture, clamp( uv, 0.0, 1.0 ) * uMaxUV ); }

void main()
{
	vec4 src = tex( vUV );
	float a  = src.a;
	vec3 c   = a > 0.0 ? src.rgb / a : vec3( 0.0 );

	if( uInvert > 0.5 ) c = 1.0 - c;
	c *= uExposure;
	c = ( c - 0.5 ) * uContrast + 0.5;
	c = max( c, 0.0 );
	if( uDarken > 0.0 )
	{
		float d = uDarken * 0.6;
		c = max( c - d, 0.0 ) / ( 1.0 - d );
	}
	if( uGamma != 1.0 )
		c = pow( c, vec3( 1.0 / uGamma ) );
	c *= uGain;
	c *= vec3( 1.0 + 0.3 * uTemp, 1.0, 1.0 - 0.3 * uTemp );
	c *= vec3( 1.0 + 0.15 * uTint, 1.0 - 0.3 * uTint, 1.0 + 0.15 * uTint );
	float l = lum( c );
	c = max( mix( vec3( l ), c, uSat ), 0.0 );
	if( uHue != 0.0 ) c = max( uHueM * c, 0.0 );

	if( uColorizeMix > 0.0 )
	{
		float lc = clamp( lum( c ), 0.0, 1.0 );
		vec3 ramp = lc < 0.5 ? mix( vec3( 0.0 ), uColorize, lc * 2.0 )
		                     : mix( uColorize, vec3( 1.0 ), ( lc - 0.5 ) * 2.0 );
		c = mix( c, ramp, uColorizeMix );
	}
	if( uColorMix > 0.0 ) c = mix( c, c * uColor, uColorMix );

	if( uSrcOn > 0 && uSrcMix > 0.0 )
	{
		vec3 s = uSrcHueMat * styleColor( vUV );
		s = clamp( mix( vec3( lum( s ) ), s, uSrcSat ) * uSrcBright, 0.0, 1.0 );
		vec3 r;
		if( uApply == 0 )
		{
			float lc = clamp( lum( c ), 0.0, 1.0 );
			r = lc < 0.5 ? s * ( lc * 2.0 ) : mix( s, vec3( 1.0 ), ( lc - 0.5 ) * 2.0 );
		}
		else if( uApply == 1 ) r = c * s;
		else if( uApply == 2 ) r = setLum( s, clamp( blendLum( c ), 0.0, 1.0 ) );
		else r = s;
		c = mix( c, r, uSrcMix );
	}

	if( uMapMode > 0 && uMapMix > 0.0 )
	{
		float lm = clamp( lum( c ), 0.0, 1.0 );
		vec3 m;
		if( uMapMode == 1 )
			m = mix( uMapPal[ 0 ], uMapPal[ max( uMapPalN - 1, 0 ) ], smoothstep( 0.0, 1.0, lm ) );
		else if( uMapMode == 2 )
			m = mapClamp( lm, uMapSoft );
		else if( uMapMode == 3 )
			m = uMapPal[ int( min( floor( lm * float( uMapPalN ) ), float( uMapPalN - 1 ) ) ) ];
		else
		{
			vec2 p = ( vUV - 0.5 ) * vec2( uRes.x / max( uRes.y, 1.0 ), 1.0 );
			if( uMapMode == 4 )
			{
				float x = dot( p, uMapDir ) * mapN() - uMapPhase;
				m = mix( mapCol7( floor( x ) ), mapCol7( floor( x ) + 1.0 ),
				         stopBlend( fract( x ), uMapSoft ) ) * lm;
			}
			else
			{
				float x = dot( p, uMapDir ) * 7.0 - uMapPhase;
				m = mapWrap( x / 7.0, uMapSoft ) * lm;
			}
		}
		c = mix( c, m, uMapMix );
	}

	c *= 1.0 - uBlackout;
	c = clamp( c, 0.0, 1.0 );
	fragColor = vec4( c * a, a );
}
)";
} // namespace hs

#include <FFGLSDK.h>
#include <cmath>
#include <string>

using namespace ffglqs;

namespace
{
PluginInfo MakeInfo()
{
	PluginInfo info( "HSSB1", "HS Saber" );
	info.description = "Radial saber blades with core, glow, halo, flicker and evolution.";
	info.about       = "HS Saber - FFGL 2.1 effect.";
	info.majorVersion = 1;
	info.minorVersion = 0;
	return info;
}
}// namespace

class Saber : public Effect
{
public:
	Saber();

private:
	void AddHueColor( const std::string& name, float hue, float sat, float alphaDefault );
};

static const char _fragmentShader[] = R"(
uniform vec2 maxUV;

#define PI 3.14159265359
#define TAU 6.28318530718

float hash11( float p ){ p = fract( p * 0.1031 ); p *= p + 33.33; p *= p + p; return fract( p ); }
float hash21( vec2 p ){ vec3 p3 = fract( vec3( p.xyx ) * 0.1031 ); p3 += dot( p3, p3.yzx + 33.33 ); return fract( ( p3.x + p3.y ) * p3.z ); }
float vnoise( vec2 p )
{
	vec2 i = floor( p ), f = fract( p );
	f = f * f * ( 3.0 - 2.0 * f );
	float a = hash21( i ), b = hash21( i + vec2( 1, 0 ) ), c = hash21( i + vec2( 0, 1 ) ), d = hash21( i + vec2( 1, 1 ) );
	return mix( mix( a, b, f.x ), mix( c, d, f.x ), f.y );
}
float angDist( float a, float b )
{
	return abs( atan( sin( a - b ), cos( a - b ) ) );
}

void main()
{
	vec2 uv      = i_uv / maxUV;
	float aspect = resolution.x / max( resolution.y, 1.0 );
	vec4 src     = texture( inputTexture, i_uv );

	vec2 p = vec2( ( uv.x - 0.5 ) * aspect, uv.y - 0.5 );
	float r = length( p );
	float a = atan( p.y, p.x );

	float evo = time * EvolutionSpeed * 0.25;
	float flick = 1.0 + FlickerIntensity * 0.5 * ( vnoise( vec2( time * FlickerSpeed * 4.0, 7.3 ) ) - 0.5 );

	float n    = max( floor( Blades ), 1.0 );
	float best = 1e9;
	for( int i = 0; i < 12; i++ )
	{
		if( float( i ) >= n )
			break;
		float t  = n > 1.0 ? float( i ) / ( n - 1.0 ) : 0.0;
		float th = radians( mix( CoreStart, CoreEnd, t ) ) + evo;
		best     = min( best, angDist( a, th ) );
	}

	float wobble = ( vnoise( vec2( r * DistortionScale * 3.0, time * DistortionSpeed + a * 2.0 ) ) - 0.5 ) * CoreDistortion * 0.35;
	float ang    = max( best + wobble * min( r * 2.0, 1.0 ), 0.0 );

	float w     = max( CoreWidth, 1e-3 );
	float soft  = clamp( CoreSoftness, 0.0, 0.99 );
	float core  = 1.0 - smoothstep( w * ( 1.0 - soft ), w, ang );
	core *= smoothstep( 1.15, 0.25, r );

	vec4 baseCol = UseGlowColor ? GlowColor : vec4( texture( inputTexture, i_uv ).rgb, 1.0 );
	vec3 c       = baseCol.rgb;
	float lum    = dot( c, vec3( 0.299, 0.587, 0.114 ) );
	c            = mix( vec3( lum ), c, CoreSaturation );
	c            = mix( vec3( lum ), c, GlowSaturation * 0.5 + 0.5 );

	float glow = exp( -pow( ang * ( 6.0 + 30.0 * max( GlowSpread, 0.0 ) ), 2.0 ) ) * ( 1.0 + GlowBias * 0.5 );
	glow *= ( EnableGlow ? 1.0 : 0.0 );
	float halo = exp( -pow( ( r - 0.32 ) / max( HaloSize, 0.02 ), 2.0 ) );

	float amt = clamp( core + glow * GlowIntensity + halo * HaloIntensity, 0.0, 1.6 ) * flick * Opacity;

	vec3 fx = c * amt;
	vec3 outc;
	int mode = int( Composite + 0.5 );
	if( mode == 1 ) outc = src.rgb + fx;
	else if( mode == 2 ) outc = 1.0 - ( 1.0 - src.rgb ) * ( 1.0 - clamp( fx, 0.0, 1.0 ) );
	else if( mode == 3 ) outc = src.rgb * ( 1.0 - clamp( amt, 0.0, 1.0 ) ) + fx;
	else outc = fx + src.rgb * ( 1.0 - clamp( amt, 0.0, 1.0 ) );

	float alpha = AlphaMode ? clamp( amt, 0.0, 1.0 ) : src.a;
	fragColor   = vec4( outc, max( src.a, alpha ) );
}
)";

void Saber::AddHueColor( const std::string& name, float hue, float sat, float alphaDefault )
{
	AddParam( Param::Create( name, FF_TYPE_HUE, hue ) );
	AddParam( Param::Create( name + " Sat", FF_TYPE_SATURATION, sat ) );
	AddParam( Param::Create( name + " Bri", FF_TYPE_BRIGHTNESS, 1.0f ) );
	AddParam( Param::Create( name + " Alpha", FF_TYPE_ALPHA, alphaDefault ) );
}

Saber::Saber()
{
	AddParam( ParamOption::Create( "Composite", { { "Over Input", 0.0f }, { "Add", 1.0f }, { "Screen", 2.0f }, { "Mix", 3.0f } },
		1 ) );

	AddParam( ParamRange::Create( "Blades", 3.0f, ParamRange::Range( 1.0f, 12.0f ) ) );
	AddParam( ParamRange::Create( "Core Start", 0.0f, ParamRange::Range( 0.0f, 360.0f ) ) );
	AddParam( ParamRange::Create( "Core End", 180.0f, ParamRange::Range( 0.0f, 360.0f ) ) );
	AddParam( ParamRange::Create( "Core Width", 0.05f, ParamRange::Range( 0.0f, 1.0f ) ) );
	AddParam( ParamRange::Create( "Core Softness", 0.6f, ParamRange::Range( 0.0f, 1.0f ) ) );
	AddParam( ParamRange::Create( "Core Saturation", 1.0f, ParamRange::Range( 0.0f, 2.0f ) ) );
	AddParam( ParamRange::Create( "Core Distortion", 1.0f, ParamRange::Range( 0.0f, 4.0f ) ) );
	AddParam( ParamRange::Create( "Distortion Speed", 1.0f, ParamRange::Range( 0.0f, 4.0f ) ) );
	AddParam( ParamRange::Create( "Distortion Scale", 1.0f, ParamRange::Range( 0.0f, 4.0f ) ) );

	AddParam( Param::Create( "Enable Glow", FF_TYPE_BOOLEAN, 1.0f ) );
	AddParam( Param::Create( "Use Glow Color", FF_TYPE_BOOLEAN, 1.0f ) );
	AddHueColor( "Glow Color", 0.02f, 1.0f, 1.0f );
	AddParam( ParamRange::Create( "Glow Intensity", 0.8f, ParamRange::Range( 0.0f, 4.0f ) ) );
	AddParam( ParamRange::Create( "Glow Spread", 0.6f, ParamRange::Range( 0.0f, 4.0f ) ) );
	AddParam( ParamRange::Create( "Glow Bias", 0.5f, ParamRange::Range( 0.0f, 4.0f ) ) );
	AddParam( ParamRange::Create( "Glow Saturation", 1.0f, ParamRange::Range( 0.0f, 2.0f ) ) );

	AddParam( ParamRange::Create( "Halo Size", 0.2f, ParamRange::Range( 0.0f, 4.0f ) ) );
	AddParam( ParamRange::Create( "Halo Intensity", 0.25f, ParamRange::Range( 0.0f, 4.0f ) ) );
	AddParam( ParamRange::Create( "Flicker Speed", 1.0f, ParamRange::Range( 0.0f, 4.0f ) ) );
	AddParam( ParamRange::Create( "Flicker Intensity", 0.15f, ParamRange::Range( 0.0f, 4.0f ) ) );
	AddParam( ParamRange::Create( "Evolution Speed", 0.0f, ParamRange::Range( -1.0f, 1.0f ) ) );

	AddParam( Param::Create( "Alpha Mode", FF_TYPE_BOOLEAN, 0.0f ) );
	AddParam( ParamRange::Create( "Opacity", 1.0f, ParamRange::Range( 0.0f, 1.0f ) ) );

	SetFragmentShader( _fragmentShader );

	FFGLLog::LogToHost( "HS Saber created" );
}

static CFFGLPluginInfo PluginInfo = Effect::CreatePlugin< Saber >( MakeInfo() );

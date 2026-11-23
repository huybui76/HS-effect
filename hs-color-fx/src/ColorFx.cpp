// HS Make Color Effect - FFGL effect plugin (colour stage for an input picture)
// Original implementation based on the documented colour pipeline.
#include <FFGLSDK.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#include "OptionNames.h"
#include "Palettes.h"
#include "Shaders.h"
#include "LinkState.h"
#include "ThumbnailPng.h"

namespace
{
using Clock = std::chrono::steady_clock;
double monoSeconds()
{
	static const auto t0 = Clock::now();
	return std::chrono::duration< double >( Clock::now() - t0 ).count();
}

enum Param : unsigned
{
	P_SourceColor = 0,
	P_Apply,
	P_SourceMix,

	P_Style = 3,
	P_StylePalette,
	P_Colors,
	P_ColorCount,
	P_ColorA, // 7..10
	P_ColorB = P_ColorA + 4,
	P_ColorC = P_ColorA + 8,
	P_ColorD = P_ColorA + 12,
	P_ColorE = P_ColorA + 16,
	P_ColorF = P_ColorA + 20,
	P_ColorG = P_ColorA + 24,
	P_ColorH = P_ColorA + 28,
	P_Mode   = 39,
	P_Layout,
	P_Speed,
	P_Direction,
	P_BpmSync,
	P_Spin,
	P_Reverse,
	P_Restart,
	P_Scale,
	P_Angle,
	P_Softness,
	P_Count,
	P_Bands,
	P_Blend,
	P_Gap,
	P_Tail,
	P_Pixels,
	P_StripPos,
	P_StripSize,
	P_CenterX,
	P_CenterY,

	P_ColorMix = 60,
	P_Color,
	P_ColorSat,
	P_ColorBri,
	P_ColorAlpha,
	P_InvertRGB,
	P_Saturation,
	P_MixColorize,
	P_Colorize,
	P_ColorizeSat,
	P_ColorizeBri,
	P_ColorizeAlpha,
	P_HueRotate,
	P_HueRun,
	P_R,
	P_G,
	P_B,

	P_Exposure = 77,
	P_Contrast,
	P_Gamma,
	P_Darken,
	P_Temp,
	P_Tint,
	P_Blackout,

	P_MapMode = 84,
	P_MapPalette,
	P_Map7Colors,
	P_MapColorCount,
	P_MapColorA, // 88..91
	P_MapColorB = P_MapColorA + 4,
	P_MapColorC = P_MapColorA + 8,
	P_MapColorD = P_MapColorA + 12,
	P_MapColorE = P_MapColorA + 16,
	P_MapColorF = P_MapColorA + 20,
	P_MapColorG = P_MapColorA + 24,
	P_MapColorH = P_MapColorA + 28,
	P_MapMix = 120,
	P_MapSpeed,
	P_MapBpmSync,
	P_MapAngle,
	P_MapSoftness,
	P_MapReverse,

	kParamCount
};

const float kStyleRate[ 7 ]  = { 0.5f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };
const float kStyleMax[ 7 ]   = { 1.0f, 16.0f, 8.0f, 8.0f, 12.0f, 8.0f, 1.0f };
const float kDirAngle[ 5 ]   = { 0.0f, 0.0f, 3.14159265f, -1.5707963f, 1.5707963f };
const double kSyncBeats[ 8 ] = { 0.0, 16.0, 8.0, 4.0, 2.0, 1.0, 0.5, 0.25 };

hs::Col hsvToRgb( float h, float s, float v )
{
	h = h - std::floor( h );
	float i = std::floor( h * 6.0f );
	float f = h * 6.0f - i;
	float p = v * ( 1.0f - s );
	float q = v * ( 1.0f - f * s );
	float t = v * ( 1.0f - ( 1.0f - f ) * s );
	switch( (int)i % 6 )
	{
	case 0: return { v, t, p };
	case 1: return { q, v, p };
	case 2: return { p, v, t };
	case 3: return { p, q, v };
	case 4: return { t, p, v };
	default: return { v, p, q };
	}
}

int roundi( float v ) { return (int)std::lround( v ); }

struct ThumbData
{
	int w = 2;
	int h = 2;
	std::vector< CFFGLColor > px;
};

ThumbData loadThumb()
{
	ThumbData d;
	int w = 0, h = 0, n = 0;
	unsigned char* p = stbi_load_from_memory( kThumbPng, (int)kThumbPngSize, &w, &h, &n, 4 );
	if( p && w > 0 && h > 0 )
	{
		d.w = w;
		d.h = h;
		d.px.reserve( (size_t)w * h );
		for( int i = 0; i < w * h; ++i )
			d.px.emplace_back( p[ i * 4 + 0 ], p[ i * 4 + 1 ], p[ i * 4 + 2 ], p[ i * 4 + 3 ] );
		stbi_image_free( p );
		return d;
	}
	if( p )
		stbi_image_free( p );
	d.px = { CFFGLColor( 13, 17, 23, 255 ), CFFGLColor( 13, 17, 23, 255 ),
	         CFFGLColor( 13, 17, 23, 255 ), CFFGLColor( 13, 17, 23, 255 ) };
	return d;
}

ThumbData gThumbData = loadThumb();
CFFGLThumbnailInfo gThumbInfo( (FFUInt32)gThumbData.w, (FFUInt32)gThumbData.h, gThumbData.px );

GLuint compile( GLenum type, const char* src )
{
	GLuint s = glCreateShader( type );
	glShaderSource( s, 1, &src, nullptr );
	glCompileShader( s );
	GLint ok = 0;
	glGetShaderiv( s, GL_COMPILE_STATUS, &ok );
	if( !ok )
	{
		char log[ 4096 ];
		glGetShaderInfoLog( s, sizeof( log ), nullptr, log );
		std::fprintf( stderr, "HS Make Color Effect shader error: %s\n", log );
		glDeleteShader( s );
		return 0;
	}
	return s;
}

GLuint program()
{
	GLuint v = compile( GL_VERTEX_SHADER, hs::kFullVS );
	GLuint f = compile( GL_FRAGMENT_SHADER, hs::kEffectFS );
	if( !v || !f )
		return 0;
	GLuint p = glCreateProgram();
	glAttachShader( p, v );
	glAttachShader( p, f );
	glLinkProgram( p );
	glDeleteShader( v );
	glDeleteShader( f );
	GLint ok = 0;
	glGetProgramiv( p, GL_LINK_STATUS, &ok );
	if( !ok )
	{
		char log[ 4096 ];
		glGetProgramInfoLog( p, sizeof( log ), nullptr, log );
		std::fprintf( stderr, "HS Make Color Effect link error: %s\n", log );
		glDeleteProgram( p );
		return 0;
	}
	return p;
}

class ColorFxPlugin : public CFFGLPlugin
{
public:
	ColorFxPlugin() :
		CFFGLPlugin( false )
	{
		SetMinInputs( 1 );
		SetMaxInputs( 1 );
		SetTimeSupported( true );
		registerParams();
	}

	FFResult InitGL( const FFGLViewportStruct* vp ) override;
	FFResult DeInitGL() override;
	FFResult ProcessOpenGL( ProcessOpenGLStruct* pgl ) override;
	FFResult SetFloatParameter( unsigned int index, float value ) override;
	float GetFloatParameter( unsigned int index ) override;
	char* GetParameterDisplay( unsigned int index ) override;
	FFResult SetTime( double time ) override;
	void SetBeatInfo( float newBpm, float barPhase ) override;
	unsigned int Resize( const FFGLViewportStruct* vp ) override;

private:
	void registerParams();
	void stylePalette();
	void mapPalette();
	void drawFrame( double t );

	float value[ kParamCount ];
	float bpm       = 120.0f;
	double lastTime = 0;
	double hostTime = 0;
	bool haveHost   = false;
	bool restartReq = false;

	double phase     = 0;
	double prevPhase = 0;
	double spinPhase = 0;
	double mapPhase  = 0;

	int palN = 3;
	hs::Col pal[ 8 ];
	int mpalN = 2;
	hs::Col mpal[ 8 ];

	GLuint prog = 0;
	GLuint vao = 0, vbo = 0;
	bool glReady = false;
	int outW = 0, outH = 0;

	struct Loc
	{
		GLint pal, palN, sres, t, blurT, blurN, style, scale, angle, soft, count, center, dir, ext,
			splitDir, mode, layout, bands, blend, gap, tail, pixels, stripPos, stripSize;
		GLint srcOn, apply, srcMix, srcBright, srcSat, srcHueMat;
		GLint colorMix, color, sat, invert, colorizeMix, colorize, hue, hueM, gain, exposure,
			contrast, gamma, darken, temp, tint, blackout;
		GLint mapMode, mapMix, mapPhase, mapDir, mapSoft, mapPal, mapPalN;
		GLint inputTex, maxUV, res;
	} loc{};

	char displayBuf[ 128 ];
};

// ------------------------------------------------------------------ params

void ColorFxPlugin::registerParams()
{
	auto option = [ & ]( unsigned index, const char* name, const char* const* names, int count,
	                     float def ) {
		SetOptionParamInfo( index, name, count, def );
		for( int i = 0; i < count; ++i )
			SetParamElementInfo( index, i, names[ i ], (float)i );
	};
	auto standard = [ & ]( unsigned index, const char* name, float def ) {
		SetParamInfo( index, name, FF_TYPE_STANDARD, def );
		SetParamRange( index, 0.0f, 1.0f );
	};

	option( P_SourceColor, "Source Color", hs::kSourceColorNames, 6, 0.0f );
	option( P_Apply, "Apply", hs::kApplyNames, 4, 0.0f );
	standard( P_SourceMix, "Source Mix", 1.0f );

	option( P_Style, "Style", hs::kStyleNames, 7, 1.0f );
	option( P_StylePalette, "Style Palette", hs::kPaletteNames, 63, 1.0f );
	option( P_Colors, "Colors", hs::kColorSetNames, 10, 0.0f );
	option( P_ColorCount, "Color Count", hs::kCountNames, 9, 0.0f );

	const float defs[ 8 ][ 4 ] = {
		{ 0.95f, 0.85f, 1.0f, 1.0f }, { 0.55f, 0.85f, 1.0f, 1.0f },
		{ 0.12f, 0.90f, 1.0f, 1.0f }, { 0.33f, 0.85f, 1.0f, 1.0f },
		{ 0.75f, 0.80f, 1.0f, 1.0f }, { 0.05f, 0.90f, 1.0f, 1.0f },
		{ 0.48f, 0.90f, 1.0f, 1.0f }, { 0.86f, 0.75f, 1.0f, 1.0f },
	};
	const char* letters[ 8 ] = { "A", "B", "C", "D", "E", "F", "G", "H" };
	const char* suffix[ 4 ]  = { "", "_Sat", "_Bri", "_Alpha" };
	const FFUInt32 types[ 4 ] = { FF_TYPE_HUE, FF_TYPE_SATURATION, FF_TYPE_BRIGHTNESS, FF_TYPE_ALPHA };
	for( int c = 0; c < 8; ++c )
	{
		for( int k = 0; k < 4; ++k )
		{
			char name[ 32 ];
			std::snprintf( name, sizeof( name ), "Color %s%s", letters[ c ], suffix[ k ] );
			SetParamInfo( P_ColorA + c * 4 + k, name, types[ k ], defs[ c ][ k ] );
			value[ P_ColorA + c * 4 + k ] = defs[ c ][ k ];
		}
	}

	option( P_Mode, "Mode", hs::kModeNames, 12, 0.0f );
	option( P_Layout, "Layout", hs::kLayoutNames, 5, 0.0f );

	standard( P_Speed, "Speed", 0.5f );
	option( P_Direction, "Direction", hs::kDirNames, 5, 0.0f );
	option( P_BpmSync, "BPM Sync", hs::kSyncNames, 8, 0.0f );
	standard( P_Spin, "Spin", 0.5f );
	SetParamInfo( P_Reverse, "Reverse", FF_TYPE_BOOLEAN, false );
	SetParamInfo( P_Restart, "Restart", FF_TYPE_EVENT, false );

	const char* shape[ 13 ] = { "Scale", "Angle", "Softness", "Count", "Bands", "Blend", "Gap",
		                        "Tail", "LED Pixels", "Strip Pos", "Strip Size", "Center X",
		                        "Center Y" };
	const float shapeDef[ 13 ] = { 0.5f, 0.0f, 0.5f, 0.5f, 0.5f, 0.0f, 0.0f,
		                           0.5f, 0.0f, 0.5f, 0.12f, 0.5f, 0.5f };
	for( int i = 0; i < 13; ++i )
	{
		SetParamInfo( P_Scale + i, shape[ i ], FF_TYPE_STANDARD, shapeDef[ i ] );
		SetParamRange( P_Scale + i, 0.0f, 1.0f );
		value[ P_Scale + i ] = shapeDef[ i ];
	}

	standard( P_ColorMix, "Color Mix", 0.0f );
	SetParamInfo( P_Color, "Color", FF_TYPE_HUE, 0.0f );
	SetParamInfo( P_ColorSat, "Color_Sat", FF_TYPE_SATURATION, 0.0f );
	SetParamInfo( P_ColorBri, "Color_Bri", FF_TYPE_BRIGHTNESS, 1.0f );
	SetParamInfo( P_ColorAlpha, "Color_Alpha", FF_TYPE_ALPHA, 1.0f );
	SetParamInfo( P_InvertRGB, "Invert RGB", FF_TYPE_BOOLEAN, false );
	standard( P_Saturation, "Saturation", 0.5f );
	standard( P_MixColorize, "Mix Colorize", 0.0f );
	SetParamInfo( P_Colorize, "Colorize", FF_TYPE_HUE, 0.0f );
	SetParamInfo( P_ColorizeSat, "Colorize_Sat", FF_TYPE_SATURATION, 1.0f );
	SetParamInfo( P_ColorizeBri, "Colorize_Bri", FF_TYPE_BRIGHTNESS, 1.0f );
	SetParamInfo( P_ColorizeAlpha, "Colorize_Alpha", FF_TYPE_ALPHA, 1.0f );
	standard( P_HueRotate, "Hue Rotate", 0.0f );
	standard( P_HueRun, "Hue Run", 0.0f );
	standard( P_R, "R", 0.5f );
	standard( P_G, "G", 0.5f );
	standard( P_B, "B", 0.5f );

	standard( P_Exposure, "Exposure", 0.5f );
	standard( P_Contrast, "Contrast", 0.5f );
	standard( P_Gamma, "Gamma", 0.5f );
	standard( P_Darken, "Darken", 0.0f );
	standard( P_Temp, "Temperature", 0.5f );
	standard( P_Tint, "Tint", 0.5f );
	standard( P_Blackout, "Blackout", 0.0f );

	option( P_MapMode, "Map Mode", hs::kMapModeNames, 6, 0.0f );
	option( P_MapPalette, "Palette", hs::kMapPaletteNames, 63, 4.0f );
	option( P_Map7Colors, "7 Colors", hs::kColorSetNames, 10, 0.0f );
	option( P_MapColorCount, "Map Color Count", hs::kCountNames, 9, 0.0f );

	const float mapDefs[ 8 ][ 4 ] = {
		{ 0.62f, 0.90f, 0.35f, 1.0f }, { 0.08f, 0.85f, 1.0f, 1.0f },
		{ 0.95f, 0.80f, 1.0f, 1.0f }, { 0.50f, 0.85f, 1.0f, 1.0f },
		{ 0.75f, 0.80f, 1.0f, 1.0f }, { 0.30f, 0.85f, 1.0f, 1.0f },
		{ 0.15f, 0.90f, 1.0f, 1.0f }, { 0.00f, 0.00f, 1.0f, 1.0f },
	};
	for( int c = 0; c < 8; ++c )
	{
		for( int k = 0; k < 4; ++k )
		{
			char name[ 40 ];
			std::snprintf( name, sizeof( name ), "Map Color %s%s", letters[ c ], suffix[ k ] );
			SetParamInfo( P_MapColorA + c * 4 + k, name, types[ k ], mapDefs[ c ][ k ] );
			value[ P_MapColorA + c * 4 + k ] = mapDefs[ c ][ k ];
		}
	}

	standard( P_MapMix, "Map Mix", 1.0f );
	standard( P_MapSpeed, "Map Speed", 0.5f );
	option( P_MapBpmSync, "Map BPM Sync", hs::kSyncNames, 8, 0.0f );
	standard( P_MapAngle, "Map Angle", 0.0f );
	standard( P_MapSoftness, "Map Softness", 0.5f );
	SetParamInfo( P_MapReverse, "Map Reverse", FF_TYPE_BOOLEAN, false );

	value[ P_SourceColor ] = 0.0f;
	value[ P_Apply ]       = 0.0f;
	value[ P_SourceMix ]   = 1.0f;
	value[ P_Style ]       = 1.0f;
	value[ P_StylePalette ] = 1.0f;
	value[ P_Colors ]      = 0.0f;
	value[ P_ColorCount ]  = 0.0f;
	value[ P_Mode ]        = 0.0f;
	value[ P_Layout ]      = 0.0f;
	value[ P_Speed ]       = 0.5f;
	value[ P_Direction ]   = 0.0f;
	value[ P_BpmSync ]     = 0.0f;
	value[ P_Spin ]        = 0.5f;
	value[ P_Reverse ]     = 0.0f;
	value[ P_Scale ]       = 0.5f;
	value[ P_Angle ]       = 0.0f;
	value[ P_Softness ]    = 0.5f;
	value[ P_Count ]       = 0.5f;
	value[ P_Bands ]       = 0.5f;
	value[ P_Blend ]       = 0.0f;
	value[ P_Gap ]         = 0.0f;
	value[ P_Tail ]        = 0.5f;
	value[ P_Pixels ]      = 0.0f;
	value[ P_StripPos ]    = 0.5f;
	value[ P_StripSize ]   = 0.12f;
	value[ P_CenterX ]     = 0.5f;
	value[ P_CenterY ]     = 0.5f;
	value[ P_ColorMix ]    = 0.0f;
	value[ P_Color ]       = 0.0f;
	value[ P_ColorSat ]    = 0.0f;
	value[ P_ColorBri ]    = 1.0f;
	value[ P_ColorAlpha ]  = 1.0f;
	value[ P_InvertRGB ]   = 0.0f;
	value[ P_Saturation ]  = 0.5f;
	value[ P_MixColorize ] = 0.0f;
	value[ P_Colorize ]    = 0.0f;
	value[ P_ColorizeSat ] = 1.0f;
	value[ P_ColorizeBri ] = 1.0f;
	value[ P_ColorizeAlpha ] = 1.0f;
	value[ P_HueRotate ]   = 0.0f;
	value[ P_HueRun ]      = 0.0f;
	value[ P_R ]           = 0.5f;
	value[ P_G ]           = 0.5f;
	value[ P_B ]           = 0.5f;
	value[ P_Exposure ]    = 0.5f;
	value[ P_Contrast ]    = 0.5f;
	value[ P_Gamma ]       = 0.5f;
	value[ P_Darken ]      = 0.0f;
	value[ P_Temp ]        = 0.5f;
	value[ P_Tint ]        = 0.5f;
	value[ P_Blackout ]    = 0.0f;
	value[ P_MapMode ]     = 0.0f;
	value[ P_MapPalette ]  = 4.0f;
	value[ P_Map7Colors ]  = 0.0f;
	value[ P_MapColorCount ] = 0.0f;
	value[ P_MapMix ]      = 1.0f;
	value[ P_MapSpeed ]    = 0.5f;
	value[ P_MapBpmSync ]  = 0.0f;
	value[ P_MapAngle ]    = 0.0f;
	value[ P_MapSoftness ] = 0.5f;
	value[ P_MapReverse ]  = 0.0f;

	for( unsigned i = P_SourceColor; i <= P_SourceMix; ++i )
		SetParamGroup( i, "Source Color" );
	for( unsigned i = P_Style; i <= P_Layout; ++i )
		SetParamGroup( i, "Style" );
	for( unsigned i = P_Speed; i <= P_Restart; ++i )
		SetParamGroup( i, "Motion" );
	for( unsigned i = P_Scale; i <= P_CenterY; ++i )
		SetParamGroup( i, "Shape" );
	for( unsigned i = P_ColorMix; i <= P_B; ++i )
		SetParamGroup( i, "Color" );
	for( unsigned i = P_Exposure; i <= P_Blackout; ++i )
		SetParamGroup( i, "Tone" );
	for( unsigned i = P_MapMode; i <= P_MapReverse; ++i )
		SetParamGroup( i, "Palette Map" );
}

// ------------------------------------------------------------------ state

FFResult ColorFxPlugin::SetFloatParameter( unsigned int index, float v )
{
	if( index >= kParamCount )
		return FF_FAIL;
	if( index == P_Restart )
	{
		if( v != 0.0f )
			restartReq = true;
		return FF_SUCCESS;
	}
	value[ index ] = v;
	return FF_SUCCESS;
}

float ColorFxPlugin::GetFloatParameter( unsigned int index )
{
	return index < kParamCount ? value[ index ] : 0.0f;
}

FFResult ColorFxPlugin::SetTime( double t )
{
	hostTime = t;
	haveHost = true;
	return FF_SUCCESS;
}

void ColorFxPlugin::SetBeatInfo( float newBpm, float barPhase )
{
	if( newBpm > 0.0f )
		bpm = std::min( std::max( newBpm, 20.0f ), 500.0f );
}

char* ColorFxPlugin::GetParameterDisplay( unsigned int index )
{
	auto optionName = [ & ]( const char* const* names, int count ) -> char* {
		int i = roundi( value[ index ] );
		i     = std::min( std::max( i, 0 ), count - 1 );
		std::snprintf( displayBuf, sizeof( displayBuf ), "%s", names[ i ] );
		return displayBuf;
	};
	switch( index )
	{
	case P_SourceColor: return optionName( hs::kSourceColorNames, 6 );
	case P_Apply: return optionName( hs::kApplyNames, 4 );
	case P_Style: return optionName( hs::kStyleNames, 7 );
	case P_StylePalette: return optionName( hs::kPaletteNames, 63 );
	case P_Colors: return optionName( hs::kColorSetNames, 10 );
	case P_ColorCount: return optionName( hs::kCountNames, 9 );
	case P_Mode: return optionName( hs::kModeNames, 12 );
	case P_Layout: return optionName( hs::kLayoutNames, 5 );
	case P_Direction: return optionName( hs::kDirNames, 5 );
	case P_BpmSync: return optionName( hs::kSyncNames, 8 );
	case P_MapMode: return optionName( hs::kMapModeNames, 6 );
	case P_MapPalette: return optionName( hs::kMapPaletteNames, 63 );
	case P_Map7Colors: return optionName( hs::kColorSetNames, 10 );
	case P_MapColorCount: return optionName( hs::kCountNames, 9 );
	case P_MapBpmSync: return optionName( hs::kSyncNames, 8 );
	default: break;
	}
	if( ( index >= P_ColorA && index < P_Mode ) || ( index >= P_MapColorA && index < P_MapMix ) )
	{
		int base = index >= P_MapColorA ? P_MapColorA : P_ColorA;
		int rel  = (int)index - base;
		int k    = rel % 4;
		if( k == 0 )
			std::snprintf( displayBuf, sizeof( displayBuf ), "%.0f deg", value[ index ] * 360.0f );
		else
			std::snprintf( displayBuf, sizeof( displayBuf ), "%.0f%%", value[ index ] * 100.0f );
		return displayBuf;
	}
	if( index == P_Color || index == P_Colorize )
	{
		std::snprintf( displayBuf, sizeof( displayBuf ), "%.0f deg", value[ index ] * 360.0f );
		return displayBuf;
	}
	std::snprintf( displayBuf, sizeof( displayBuf ), "%.2f", value[ index ] );
	return displayBuf;
}

void ColorFxPlugin::stylePalette()
{
	int style    = std::min( std::max( roundi( value[ P_Style ] ), 0 ), 6 );
	int set      = std::min( std::max( roundi( value[ P_Colors ] ), 0 ), 9 );
	int countOpt = std::min( std::max( roundi( value[ P_ColorCount ] ), 0 ), 8 );

	hs::Col custom[ 8 ];
	for( int i = 0; i < 8; ++i )
		custom[ i ] = hsvToRgb( value[ P_ColorA + i * 4 ], value[ P_ColorA + i * 4 + 1 ],
		                         value[ P_ColorA + i * 4 + 2 ] );

	palN = 1;
	if( style == 6 )
	{
		if( countOpt > 0 )
		{
			palN = countOpt;
			for( int i = 0; i < palN; ++i )
				pal[ i ] = custom[ i ];
		}
		else
		{
			palN = 7;
			for( int i = 0; i < 7; ++i )
				pal[ i ] = hs::kColor7Sets[ set ][ i ];
		}
	}
	else
	{
		int p = std::min( std::max( roundi( value[ P_StylePalette ] ), 0 ), 62 );
		if( p == 0 )
		{
			palN = countOpt == 0 ? 3 : countOpt;
			for( int i = 0; i < palN; ++i )
				pal[ i ] = custom[ i ];
		}
		else
		{
			palN = hs::kPaletteCounts[ p ];
			if( countOpt > 0 )
				palN = std::min( palN, countOpt );
			for( int i = 0; i < palN; ++i )
				pal[ i ] = hs::kPalettes[ p ][ i ];
		}
	}
	palN = std::min( std::max( palN, 1 ), 8 );
	for( int i = palN; i < 8; ++i )
		pal[ i ] = pal[ palN - 1 ];
}

void ColorFxPlugin::mapPalette()
{
	int mode     = std::min( std::max( roundi( value[ P_MapMode ] ), 0 ), 5 );
	int countOpt = std::min( std::max( roundi( value[ P_MapColorCount ] ), 0 ), 8 );

	hs::Col custom[ 8 ];
	for( int i = 0; i < 8; ++i )
		custom[ i ] = hsvToRgb( value[ P_MapColorA + i * 4 ], value[ P_MapColorA + i * 4 + 1 ],
		                         value[ P_MapColorA + i * 4 + 2 ] );

	if( countOpt > 0 )
	{
		mpalN = countOpt;
		for( int i = 0; i < mpalN; ++i )
			mpal[ i ] = custom[ i ];
	}
	else if( mode == 4 )
	{
		int set = std::min( std::max( roundi( value[ P_Map7Colors ] ), 0 ), 9 );
		mpalN   = 7;
		for( int i = 0; i < 7; ++i )
			mpal[ i ] = hs::kColor7Sets[ set ][ i ];
	}
	else
	{
		int p = std::min( std::max( roundi( value[ P_MapPalette ] ), 0 ), 62 );
		if( p == 0 )
		{
			mpalN    = 2;
			mpal[ 0 ] = hsvToRgb( value[ P_Color ], value[ P_ColorSat ], value[ P_ColorBri ] );
			mpal[ 1 ] = hsvToRgb( value[ P_Colorize ], value[ P_ColorizeSat ], value[ P_ColorizeBri ] );
		}
		else
		{
			mpalN = hs::kPaletteCounts[ p ];
			for( int i = 0; i < mpalN; ++i )
				mpal[ i ] = hs::kPalettes[ p ][ i ];
		}
	}
	mpalN = std::min( std::max( mpalN, 1 ), 8 );
	for( int i = mpalN; i < 8; ++i )
		mpal[ i ] = mpal[ mpalN - 1 ];
}

// ------------------------------------------------------------------ GL

FFResult ColorFxPlugin::InitGL( const FFGLViewportStruct* vp )
{
	outW = (int)vp->width;
	outH = (int)vp->height;
	prog = program();
	if( !prog )
		return FF_FAIL;

	glGenVertexArrays( 1, &vao );
	glGenBuffers( 1, &vbo );
	glBindVertexArray( vao );
	glBindBuffer( GL_ARRAY_BUFFER, vbo );
	const float verts[ 16 ] = { -1, -1, 0, 0, 1, -1, 1, 0, -1, 1, 0, 1, 1, 1, 1, 1 };
	glBufferData( GL_ARRAY_BUFFER, sizeof( verts ), verts, GL_STATIC_DRAW );
	glEnableVertexAttribArray( 0 );
	glVertexAttribPointer( 0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof( float ), nullptr );
	glEnableVertexAttribArray( 1 );
	glVertexAttribPointer( 1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof( float ),
	                       (void*)( 2 * sizeof( float ) ) );
	glBindVertexArray( 0 );

#define L( field, name ) loc.field = glGetUniformLocation( prog, name )
	L( pal, "uPal" );
	L( palN, "uPalN" );
	L( sres, "uSRes" );
	L( t, "uT" );
	L( blurT, "uBlurT" );
	L( blurN, "uBlurN" );
	L( style, "uStyle" );
	L( scale, "uScale" );
	L( angle, "uAngle" );
	L( soft, "uSoft" );
	L( count, "uCount" );
	L( center, "uCenter" );
	L( dir, "uDir" );
	L( ext, "uExt" );
	L( splitDir, "uSplitDir" );
	L( mode, "uMode" );
	L( layout, "uLayout" );
	L( bands, "uBands" );
	L( blend, "uBlend" );
	L( gap, "uGap" );
	L( tail, "uTail" );
	L( pixels, "uPixels" );
	L( stripPos, "uStripPos" );
	L( stripSize, "uStripSize" );
	L( srcOn, "uSrcOn" );
	L( apply, "uApply" );
	L( srcMix, "uSrcMix" );
	L( srcBright, "uSrcBright" );
	L( srcSat, "uSrcSat" );
	L( srcHueMat, "uSrcHueMat" );
	L( colorMix, "uColorMix" );
	L( color, "uColor" );
	L( sat, "uSat" );
	L( invert, "uInvert" );
	L( colorizeMix, "uColorizeMix" );
	L( colorize, "uColorize" );
	L( hue, "uHue" );
	L( hueM, "uHueM" );
	L( gain, "uGain" );
	L( exposure, "uExposure" );
	L( contrast, "uContrast" );
	L( gamma, "uGamma" );
	L( darken, "uDarken" );
	L( temp, "uTemp" );
	L( tint, "uTint" );
	L( blackout, "uBlackout" );
	L( mapMode, "uMapMode" );
	L( mapMix, "uMapMix" );
	L( mapPhase, "uMapPhase" );
	L( mapDir, "uMapDir" );
	L( mapSoft, "uMapSoft" );
	L( mapPal, "uMapPal" );
	L( mapPalN, "uMapPalN" );
	L( inputTex, "InputTexture" );
	L( maxUV, "uMaxUV" );
	L( res, "uRes" );
#undef L

	lastTime = monoSeconds();
	glReady  = true;
	return FF_SUCCESS;
}

FFResult ColorFxPlugin::DeInitGL()
{
	if( vao )
		glDeleteVertexArrays( 1, &vao );
	if( vbo )
		glDeleteBuffers( 1, &vbo );
	if( prog )
		glDeleteProgram( prog );
	vao = vbo = prog = 0;
	glReady = false;
	return FF_SUCCESS;
}

unsigned int ColorFxPlugin::Resize( const FFGLViewportStruct* vp )
{
	CFFGLPlugin::Resize( vp );
	outW = (int)vp->width;
	outH = (int)vp->height;
	return FF_SUCCESS;
}

void ColorFxPlugin::drawFrame( double t )
{
	double now = monoSeconds();
	double dt  = std::min( std::max( now - lastTime, 0.0 ), 0.1 );
	lastTime   = now;

	int style   = std::min( std::max( roundi( value[ P_Style ] ), 0 ), 6 );
	float speed = value[ P_Speed ];
	float curve = 0.0f;
	if( speed > 0.002f )
		curve = std::pow( 1000.0f, std::min( speed, 1.0f ) ) * 0.05f;

	bool reverse = value[ P_Reverse ] > 0.5f;
	double sign  = reverse ? -1.0 : 1.0;
	if( restartReq )
	{
		restartReq = false;
		phase      = 0.0;
		prevPhase  = 0.0;
		spinPhase  = 0.0;
	}

	int sync = std::min( std::max( roundi( value[ P_BpmSync ] ), 0 ), 7 );
	if( sync > 0 )
		phase += dt * ( (double)bpm / 60.0 ) / kSyncBeats[ sync ] * sign;
	else
		phase += dt * (double)curve * kStyleRate[ style ] * sign;

	float spinCur  = value[ P_Spin ] * 2.0f - 1.0f;
	float spinRate = std::fabs( spinCur ) < 0.01f ? 0.0f : spinCur * spinCur * spinCur * 2.0f;
	spinPhase += dt * spinRate * sign;
	spinPhase -= std::floor( spinPhase );

	if( std::fabs( phase ) > 840000.0 )
	{
		double k = std::trunc( phase / 840.0 ) * 840.0;
		phase -= k;
		prevPhase -= k;
	}

	double delta = phase - prevPhase;
	if( std::fabs( delta ) >= 1.0 )
		delta = 0.0;
	double blurT = ( std::fabs( delta ) > 0.002 ) ? delta : 0.0;
	int blurN    = 1;
	if( std::fabs( delta ) > 0.002 )
		blurN = std::min( 6, 2 + (int)( std::fabs( delta ) * 140.0 ) );
	prevPhase = phase;

	float mapSpeed = value[ P_MapSpeed ];
	float mapCurve = 0.0f;
	if( mapSpeed > 0.002f )
		mapCurve = std::pow( 1000.0f, std::min( mapSpeed, 1.0f ) ) * 0.05f;
	double mapSign = value[ P_MapReverse ] > 0.5f ? -1.0 : 1.0;
	int mapSync    = std::min( std::max( roundi( value[ P_MapBpmSync ] ), 0 ), 7 );
	if( mapSync > 0 )
		mapPhase += dt * ( (double)bpm / 60.0 ) / kSyncBeats[ mapSync ] * mapSign;
	else
		mapPhase += dt * (double)mapCurve * mapSign;
	if( std::fabs( mapPhase ) > 840000.0 )
		mapPhase -= std::trunc( mapPhase / 840.0 ) * 840.0;

	stylePalette();
	mapPalette();

	int dir         = std::min( std::max( roundi( value[ P_Direction ] ), 0 ), 4 );
	float baseAngle = ( dir == 0 ) ? value[ P_Angle ] * 6.2831853f : kDirAngle[ dir ];
	float angleBase = baseAngle + (float)spinPhase * 6.2831853f;
	float aspect    = (float)outW / std::max( (float)outH, 1.0f );
	float ext       = 0.5f * ( std::fabs( std::cos( angleBase ) ) * aspect +
	                           std::fabs( std::sin( angleBase ) ) );
	float splitAngle = angleBase + (float)phase * 0.78539816f;

	float maxCount = kStyleMax[ style ];
	float c        = value[ P_Count ];
	int count      = c <= 0.5f ? 1 : (int)std::lround( 1.0f + ( c - 0.5f ) * 2.0f * ( maxCount - 1.0f ) );
	count          = std::min( std::max( count, 1 ), (int)maxCount );

	float hueAngle = value[ P_HueRotate ] * 6.2831853f +
	                 value[ P_HueRun ] * 6.2831853f * (float)std::fmod( phase, 1.0 );
	float ca = std::cos( hueAngle ), sa = std::sin( hueAngle );
	const float kk = 0.57735027f;
	float t1 = 1.0f - ca;
	float hueMat[ 9 ] = { ca + t1 * kk * kk,     -sa * kk + t1 * kk * kk,  sa * kk + t1 * kk * kk,
	                      sa * kk + t1 * kk * kk,  ca + t1 * kk * kk,     -sa * kk + t1 * kk * kk,
	                     -sa * kk + t1 * kk * kk,  sa * kk + t1 * kk * kk,  ca + t1 * kk * kk };

	auto flat = []( hs::Col* src, float* out ) {
		for( int i = 0; i < 8; ++i )
		{
			out[ i * 3 + 0 ] = src[ i ].r;
			out[ i * 3 + 1 ] = src[ i ].g;
			out[ i * 3 + 2 ] = src[ i ].b;
		}
	};
	float palFlat[ 24 ];
	float mapFlat[ 24 ];
	flat( pal, palFlat );
	flat( mpal, mapFlat );

	hs::Col color    = hsvToRgb( value[ P_Color ], value[ P_ColorSat ], value[ P_ColorBri ] );
	hs::Col colorize = hsvToRgb( value[ P_Colorize ], value[ P_ColorizeSat ], value[ P_ColorizeBri ] );

	float pixels = 0.0f;
	if( value[ P_Pixels ] >= 0.005f )
		pixels = std::floor( value[ P_Pixels ] * value[ P_Pixels ] * 396.0f + 4.0f );

	int srcSel = std::min( std::max( roundi( value[ P_SourceColor ] ), 0 ), 5 );

	// style state: own style, or the live state of an HS Make Color source (Follow A-D)
	int   sStyle = style, sMode = std::min( std::max( roundi( value[ P_Mode ] ), 0 ), 11 );
	int   sLayout = std::min( std::max( roundi( value[ P_Layout ] ), 0 ), 4 );
	int   sBlurN = blurN, sPalN = palN;
	float sPal[ 24 ];
	std::memcpy( sPal, palFlat, sizeof( sPal ) );
	float sPhase = (float)phase, sBlurT = (float)blurT;
	float sScale = std::exp2( ( value[ P_Scale ] - 0.5f ) * 4.0f );
	float sAngle = angleBase, sSoft = value[ P_Softness ], sCount = (float)count;
	float sCx = value[ P_CenterX ] - 0.5f, sCy = value[ P_CenterY ] - 0.5f;
	float sDirX = std::cos( angleBase ), sDirY = std::sin( angleBase ), sExt = ext;
	float sSplitX = std::cos( splitAngle ), sSplitY = std::sin( splitAngle );
	float sBands = std::exp2( ( value[ P_Bands ] - 0.5f ) * 6.0f );
	float sBlend = value[ P_Blend ], sGap = value[ P_Gap ] * 0.9f, sTail = value[ P_Tail ];
	float sPixels = pixels, sStripPos = value[ P_StripPos ], sStripSize = value[ P_StripSize ];
	float sResX = (float)outW, sResY = (float)outH;
	float srcBright = 1.0f, srcSat = 1.0f;
	float srcHue[ 9 ] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };

	if( srcSel >= 2 )
	{
		if( auto* lt = hs::linkTable() )
		{
			hs::LinkSlot v{};
			if( hs::linkRead( v, lt->slot[ srcSel - 2 ] ) )
			{
				sStyle  = v.style;
				sMode   = v.mode;
				sLayout = v.layout;
				sBlurN  = v.blurN;
				sPalN   = v.palN;
				std::memcpy( sPal, v.pal, sizeof( sPal ) );
				sPhase  = v.phase;
				sBlurT  = v.blurT;
				sScale  = v.scale;
				sAngle  = v.angle;
				sSoft   = v.soft;
				sCount  = v.count;
				sCx     = v.centerX;
				sCy     = v.centerY;
				sDirX   = v.dirX;
				sDirY   = v.dirY;
				sExt    = v.ext;
				sSplitX = v.splitX;
				sSplitY = v.splitY;
				sBands  = v.bands;
				sBlend  = v.blend;
				sGap    = v.gap;
				sTail   = v.tail;
				sPixels = v.pixels;
				sStripPos = v.stripPos;
				sStripSize = v.stripSize;
				sResX   = v.resX;
				sResY   = v.resY;
				srcBright = v.bright;
				srcSat    = v.sat;
				std::memcpy( srcHue, v.hueMat, sizeof( srcHue ) );
			}
		}
	}

	glUseProgram( prog );
	glUniform3fv( loc.pal, 8, sPal );
	glUniform1i( loc.palN, sPalN );
	glUniform2f( loc.sres, sResX, sResY );
	glUniform1f( loc.t, sPhase );
	glUniform1f( loc.blurT, sBlurT );
	glUniform1i( loc.blurN, sBlurN );
	glUniform1i( loc.style, sStyle );
	glUniform1f( loc.scale, sScale );
	glUniform1f( loc.angle, sAngle );
	glUniform1f( loc.soft, sSoft );
	glUniform1f( loc.count, sCount );
	glUniform2f( loc.center, sCx, sCy );
	glUniform2f( loc.dir, sDirX, sDirY );
	glUniform1f( loc.ext, sExt );
	glUniform2f( loc.splitDir, sSplitX, sSplitY );
	glUniform1i( loc.mode, sMode );
	glUniform1i( loc.layout, sLayout );
	glUniform1f( loc.bands, sBands );
	glUniform1f( loc.blend, sBlend );
	glUniform1f( loc.gap, sGap );
	glUniform1f( loc.tail, sTail );
	glUniform1f( loc.pixels, sPixels );
	glUniform1f( loc.stripPos, sStripPos );
	glUniform1f( loc.stripSize, sStripSize );

	glUniform1i( loc.srcOn, srcSel != 0 ? 1 : 0 );
	glUniform1i( loc.apply, std::min( std::max( roundi( value[ P_Apply ] ), 0 ), 3 ) );
	glUniform1f( loc.srcMix, value[ P_SourceMix ] );
	glUniform1f( loc.srcBright, srcBright );
	glUniform1f( loc.srcSat, srcSat );
	glUniformMatrix3fv( loc.srcHueMat, 1, GL_TRUE, srcHue );

	glUniform1f( loc.colorMix, value[ P_ColorMix ] );
	glUniform3f( loc.color, color.r, color.g, color.b );
	glUniform1f( loc.sat, value[ P_Saturation ] * 2.0f );
	glUniform1f( loc.invert, value[ P_InvertRGB ] > 0.5f ? 1.0f : 0.0f );
	glUniform1f( loc.colorizeMix, value[ P_MixColorize ] );
	glUniform3f( loc.colorize, colorize.r, colorize.g, colorize.b );
	glUniform1f( loc.hue, hueAngle );
	glUniformMatrix3fv( loc.hueM, 1, GL_TRUE, hueMat );
	glUniform3f( loc.gain, value[ P_R ] * 2.0f, value[ P_G ] * 2.0f, value[ P_B ] * 2.0f );
	glUniform1f( loc.exposure, std::exp2( ( value[ P_Exposure ] - 0.5f ) * 4.0f ) );
	glUniform1f( loc.contrast, value[ P_Contrast ] * 2.0f );
	glUniform1f( loc.gamma, std::exp2( ( value[ P_Gamma ] - 0.5f ) * 4.0f ) );
	glUniform1f( loc.darken, value[ P_Darken ] );
	glUniform1f( loc.temp, ( value[ P_Temp ] - 0.5f ) * 2.0f );
	glUniform1f( loc.tint, ( value[ P_Tint ] - 0.5f ) * 2.0f );
	glUniform1f( loc.blackout, value[ P_Blackout ] );

	glUniform1i( loc.mapMode, std::min( std::max( roundi( value[ P_MapMode ] ), 0 ), 5 ) );
	glUniform1f( loc.mapMix, value[ P_MapMix ] );
	glUniform1f( loc.mapPhase, (float)mapPhase );
	float mapAngle = value[ P_MapAngle ] * 6.2831853f;
	glUniform2f( loc.mapDir, std::cos( mapAngle ), std::sin( mapAngle ) );
	glUniform1f( loc.mapSoft, value[ P_MapSoftness ] );
	glUniform3fv( loc.mapPal, 8, mapFlat );
	glUniform1i( loc.mapPalN, mpalN );

	glUniform2f( loc.res, (float)outW, (float)outH );

	glBindVertexArray( vao );
	glDrawArrays( GL_TRIANGLE_STRIP, 0, 4 );
	glBindVertexArray( 0 );
	glUseProgram( 0 );
}

FFResult ColorFxPlugin::ProcessOpenGL( ProcessOpenGLStruct* pgl )
{
	if( !glReady )
		return FF_SUCCESS;

	GLint vp[ 4 ] = { 0, 0, outW, outH };
	glGetIntegerv( GL_VIEWPORT, vp );
	outW = std::max( 1, (int)vp[ 2 ] );
	outH = std::max( 1, (int)vp[ 3 ] );
	glDisable( GL_DEPTH_TEST );
	glDisable( GL_CULL_FACE );
	glDisable( GL_SCISSOR_TEST );
	glDisable( GL_BLEND );
	glViewport( 0, 0, outW, outH );

	if( !pgl || pgl->numInputTextures < 1 || !pgl->inputTextures || !pgl->inputTextures[ 0 ] )
	{
		glClearColor( 0.0f, 0.0f, 0.0f, 0.0f );
		glClear( GL_COLOR_BUFFER_BIT );
		return FF_SUCCESS;
	}

	FFGLTextureStruct* tex = pgl->inputTextures[ 0 ];
	glActiveTexture( GL_TEXTURE0 );
	glBindTexture( GL_TEXTURE_2D, tex->Handle );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE );

	float maxU = tex->HardwareWidth > 0 ? (float)tex->Width / tex->HardwareWidth : 1.0f;
	float maxV = tex->HardwareHeight > 0 ? (float)tex->Height / tex->HardwareHeight : 1.0f;
	glUseProgram( prog );
	glUniform1i( loc.inputTex, 0 );
	glUniform2f( loc.maxUV, maxU, maxV );
	glUseProgram( 0 );

	drawFrame( haveHost ? hostTime : monoSeconds() );
	glBindTexture( GL_TEXTURE_2D, 0 );
	return FF_SUCCESS;
}

} // namespace

static CFFGLPluginInfo PluginInfo( PluginFactory< ColorFxPlugin >, "HSCX", "HS Make Color Effect",
                                   2, 3, 1, 0, FF_EFFECT,
                                   "Colour stage: own style or follow a HS Make Color source on Link A-D, "
                                   "apply, colour, tone and palette map.",
                                   "HS Make Color Effect - original FFGL effect plugin." );

// HS Make Color - FFGL source plugin (colour generator)
// Original implementation based on observed behaviour of the reference plugin.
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
	P_Style = 0,
	P_Palette,
	P_Colors,
	P_ColorCount,
	P_ColorA, // 4..7
	P_ColorB = P_ColorA + 4,
	P_ColorC = P_ColorA + 8,
	P_ColorD = P_ColorA + 12,
	P_ColorE = P_ColorA + 16,
	P_ColorF = P_ColorA + 20,
	P_ColorG = P_ColorA + 24,
	P_ColorH = P_ColorA + 28,
	P_Mode   = 36,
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
	P_Brightness,
	P_Saturation,
	P_HueShift,
	P_Link,
	kParamCount
};

const float kStyleRate[ 7 ]  = { 0.5f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };
const float kStyleMax[ 7 ]   = { 1.0f, 16.0f, 8.0f, 8.0f, 12.0f, 8.0f, 1.0f };
const float kDirAngle[ 5 ]   = { 0.0f, 0.0f, 3.14159265f, -1.5707963f, 1.5707963f };
const double kSyncBeats[ 8 ] = { 0.0, 16.0, 8.0, 4.0, 2.0, 1.0, 0.5, 0.25 };

struct HSV
{
	float h, s, v;
};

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
		std::fprintf( stderr, "HS Make Color shader error: %s\n", log );
		glDeleteShader( s );
		return 0;
	}
	return s;
}

GLuint program()
{
	GLuint v = compile( GL_VERTEX_SHADER, hs::kFullVS );
	GLuint f = compile( GL_FRAGMENT_SHADER, hs::kColorFS );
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
		std::fprintf( stderr, "HS Make Color link error: %s\n", log );
		glDeleteProgram( p );
		return 0;
	}
	return p;
}

class MakeColorPlugin : public CFFGLPlugin
{
public:
	MakeColorPlugin() :
		CFFGLPlugin( false )
	{
		SetMinInputs( 0 );
		SetMaxInputs( 0 );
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
	void updatePalette();
	void drawFrame( double t );

	float value[ kParamCount ];
	float bpm        = 120.0f;
	double lastTime  = 0;
	double hostTime  = 0;
	bool haveHost    = false;
	bool restartReq  = false;

	double phase      = 0;
	double prevPhase  = 0;
	double spinPhase  = 0;

	int palN = 3;
	hs::Col pal[ 8 ];

	GLuint prog = 0;
	GLuint vao = 0, vbo = 0;
	bool glReady = false;
	int outW = 0, outH = 0;

	struct Loc
	{
		GLint pal, palN, bright, sat, hueMat, res, t, blurT, blurN, style, scale, angle, soft, count,
			center, dir, ext, splitDir, mode, layout, bands, blend, gap, tail, pixels, stripPos,
			stripSize;
	} loc{};

	char displayBuf[ 128 ];
};

// ------------------------------------------------------------------ params

void MakeColorPlugin::registerParams()
{
	auto option = [ & ]( unsigned index, const char* name, const char* const* names, int count,
	                     float def ) {
		SetOptionParamInfo( index, name, count, def );
		for( int i = 0; i < count; ++i )
			SetParamElementInfo( index, i, names[ i ], (float)i );
	};

	option( P_Style, "Style", hs::kStyleNames, 7, 1.0f );
	option( P_Palette, "Palette", hs::kPaletteNames, 63, 1.0f );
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

	SetParamInfo( P_Speed, "Speed", FF_TYPE_STANDARD, 0.5f );
	SetParamRange( P_Speed, 0.0f, 1.0f );
	option( P_Direction, "Direction", hs::kDirNames, 5, 0.0f );
	option( P_BpmSync, "BPM Sync", hs::kSyncNames, 8, 0.0f );
	SetParamInfo( P_Spin, "Spin", FF_TYPE_STANDARD, 0.5f );
	SetParamRange( P_Spin, 0.0f, 1.0f );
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

	SetParamInfo( P_Brightness, "Brightness", FF_TYPE_STANDARD, 0.5f );
	SetParamRange( P_Brightness, 0.0f, 1.0f );
	SetParamInfo( P_Saturation, "Saturation", FF_TYPE_STANDARD, 0.5f );
	SetParamRange( P_Saturation, 0.0f, 1.0f );
	SetParamInfo( P_HueShift, "Hue Shift", FF_TYPE_STANDARD, 0.0f );
	SetParamRange( P_HueShift, 0.0f, 1.0f );

	option( P_Link, "Link", hs::kLinkNames, 4, 0.0f );

	value[ P_Style ]      = 1.0f;
	value[ P_Palette ]    = 1.0f;
	value[ P_Colors ]     = 0.0f;
	value[ P_ColorCount ] = 0.0f;
	value[ P_Mode ]       = 0.0f;
	value[ P_Layout ]     = 0.0f;
	value[ P_Speed ]      = 0.5f;
	value[ P_Direction ]  = 0.0f;
	value[ P_BpmSync ]    = 0.0f;
	value[ P_Spin ]       = 0.5f;
	value[ P_Reverse ]    = 0.0f;
	value[ P_Scale ]      = 0.5f;
	value[ P_Angle ]      = 0.0f;
	value[ P_Softness ]   = 0.5f;
	value[ P_Count ]      = 0.5f;
	value[ P_Bands ]      = 0.5f;
	value[ P_Blend ]      = 0.0f;
	value[ P_Gap ]        = 0.0f;
	value[ P_Tail ]       = 0.5f;
	value[ P_Pixels ]     = 0.0f;
	value[ P_StripPos ]   = 0.5f;
	value[ P_StripSize ]  = 0.12f;
	value[ P_CenterX ]    = 0.5f;
	value[ P_CenterY ]    = 0.5f;
	value[ P_Brightness ] = 0.5f;
	value[ P_Saturation ] = 0.5f;
	value[ P_HueShift ]   = 0.0f;
	value[ P_Link ]       = 0.0f;

	for( unsigned i = 0; i <= 37; ++i )
		SetParamGroup( i, "Style" );
	for( unsigned i = 38; i <= 43; ++i )
		SetParamGroup( i, "Motion" );
	for( unsigned i = 44; i <= 56; ++i )
		SetParamGroup( i, "Shape" );
	for( unsigned i = 57; i <= 59; ++i )
		SetParamGroup( i, "Color Out" );
	SetParamGroup( P_Link, "Link (Effect Follow)" );
}

FFResult MakeColorPlugin::SetFloatParameter( unsigned int index, float v )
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

float MakeColorPlugin::GetFloatParameter( unsigned int index )
{
	return index < kParamCount ? value[ index ] : 0.0f;
}

FFResult MakeColorPlugin::SetTime( double t )
{
	hostTime = t;
	haveHost = true;
	return FF_SUCCESS;
}

void MakeColorPlugin::SetBeatInfo( float newBpm, float barPhase )
{
	if( newBpm > 0.0f )
		bpm = std::min( std::max( newBpm, 20.0f ), 500.0f );
}

char* MakeColorPlugin::GetParameterDisplay( unsigned int index )
{
	auto optionName = [ & ]( const char* const* names, int count ) -> char* {
		int i = roundi( value[ index ] );
		i     = std::min( std::max( i, 0 ), count - 1 );
		std::snprintf( displayBuf, sizeof( displayBuf ), "%s", names[ i ] );
		return displayBuf;
	};
	switch( index )
	{
	case P_Style: return optionName( hs::kStyleNames, 7 );
	case P_Palette: return optionName( hs::kPaletteNames, 63 );
	case P_Colors: return optionName( hs::kColorSetNames, 10 );
	case P_ColorCount: return optionName( hs::kCountNames, 9 );
	case P_Mode: return optionName( hs::kModeNames, 12 );
	case P_Layout: return optionName( hs::kLayoutNames, 5 );
	case P_Direction: return optionName( hs::kDirNames, 5 );
	case P_BpmSync: return optionName( hs::kSyncNames, 8 );
	case P_Link: return optionName( hs::kLinkNames, 4 );
	case P_Speed:
	case P_Spin:
		std::snprintf( displayBuf, sizeof( displayBuf ), "%.2f", value[ index ] );
		return displayBuf;
	case P_Scale:
		std::snprintf( displayBuf, sizeof( displayBuf ), "%.2fx",
		               std::exp2( ( value[ index ] - 0.5f ) * 4.0f ) );
		return displayBuf;
	case P_HueShift:
		std::snprintf( displayBuf, sizeof( displayBuf ), "%.0f deg", value[ index ] * 360.0f );
		return displayBuf;
	default: break;
	}
	if( index >= P_ColorA && index < P_Mode )
	{
		int rel = (int)index - P_ColorA;
		int k   = rel % 4;
		if( k == 0 )
			std::snprintf( displayBuf, sizeof( displayBuf ), "%.0f deg", value[ index ] * 360.0f );
		else
			std::snprintf( displayBuf, sizeof( displayBuf ), "%.0f%%", value[ index ] * 100.0f );
		return displayBuf;
	}
	std::snprintf( displayBuf, sizeof( displayBuf ), "%.2f", value[ index ] );
	return displayBuf;
}

// ------------------------------------------------------------------ palette / state

void MakeColorPlugin::updatePalette()
{
	int style = roundi( value[ P_Style ] );
	int set   = std::min( std::max( roundi( value[ P_Colors ] ), 0 ), 9 );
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
		int p = std::min( std::max( roundi( value[ P_Palette ] ), 0 ), 62 );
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

// ------------------------------------------------------------------ GL

FFResult MakeColorPlugin::InitGL( const FFGLViewportStruct* vp )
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

	loc.pal       = glGetUniformLocation( prog, "uPal" );
	loc.palN      = glGetUniformLocation( prog, "uPalN" );
	loc.bright    = glGetUniformLocation( prog, "uBright" );
	loc.sat       = glGetUniformLocation( prog, "uSat" );
	loc.hueMat    = glGetUniformLocation( prog, "uHueMat" );
	loc.res       = glGetUniformLocation( prog, "uRes" );
	loc.t         = glGetUniformLocation( prog, "uT" );
	loc.blurT     = glGetUniformLocation( prog, "uBlurT" );
	loc.blurN     = glGetUniformLocation( prog, "uBlurN" );
	loc.style     = glGetUniformLocation( prog, "uStyle" );
	loc.scale     = glGetUniformLocation( prog, "uScale" );
	loc.angle     = glGetUniformLocation( prog, "uAngle" );
	loc.soft      = glGetUniformLocation( prog, "uSoft" );
	loc.count     = glGetUniformLocation( prog, "uCount" );
	loc.center    = glGetUniformLocation( prog, "uCenter" );
	loc.dir       = glGetUniformLocation( prog, "uDir" );
	loc.ext       = glGetUniformLocation( prog, "uExt" );
	loc.splitDir  = glGetUniformLocation( prog, "uSplitDir" );
	loc.mode      = glGetUniformLocation( prog, "uMode" );
	loc.layout    = glGetUniformLocation( prog, "uLayout" );
	loc.bands     = glGetUniformLocation( prog, "uBands" );
	loc.blend     = glGetUniformLocation( prog, "uBlend" );
	loc.gap       = glGetUniformLocation( prog, "uGap" );
	loc.tail      = glGetUniformLocation( prog, "uTail" );
	loc.pixels    = glGetUniformLocation( prog, "uPixels" );
	loc.stripPos  = glGetUniformLocation( prog, "uStripPos" );
	loc.stripSize = glGetUniformLocation( prog, "uStripSize" );

	lastTime = monoSeconds();
	glReady  = true;
	return FF_SUCCESS;
}

FFResult MakeColorPlugin::DeInitGL()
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

unsigned int MakeColorPlugin::Resize( const FFGLViewportStruct* vp )
{
	CFFGLPlugin::Resize( vp );
	outW = (int)vp->width;
	outH = (int)vp->height;
	return FF_SUCCESS;
}

void MakeColorPlugin::drawFrame( double t )
{
	double now = monoSeconds();
	double dt  = std::min( std::max( now - lastTime, 0.0 ), 0.1 );
	lastTime   = now;

	int style = std::min( std::max( roundi( value[ P_Style ] ), 0 ), 6 );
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

	float spinCur = value[ P_Spin ] * 2.0f - 1.0f;
	float spinRate = std::fabs( spinCur ) < 0.01f ? 0.0f : spinCur * spinCur * spinCur * 2.0f;
	spinPhase += dt * spinRate * sign;

	// Spin is a rotation only, so its fractional part is all that matters.
	spinPhase -= std::floor( spinPhase );

	// Keep the main phase continuous so the split/angular rotation runs a full
	// turn instead of snapping every 1/8 cycle. Only reduce it once it drifts
	// very far, matching the reference wrap (multiples of 840 at +/-840000).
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

	updatePalette();

	int dir = std::min( std::max( roundi( value[ P_Direction ] ), 0 ), 4 );
	float baseAngle = ( dir == 0 ) ? value[ P_Angle ] * 6.2831853f : kDirAngle[ dir ];
	float angleBase = baseAngle + (float)spinPhase * 6.2831853f;
	float aspect    = (float)outW / std::max( (float)outH, 1.0f );
	float ext       = 0.5f * ( std::fabs( std::cos( angleBase ) ) * aspect +
	                           std::fabs( std::sin( angleBase ) ) );
	float splitAngle = angleBase + (float)phase * 0.78539816f; // TAU / 8

	float maxCount = kStyleMax[ style ];
	float c        = value[ P_Count ];
	int count      = c <= 0.5f ? 1 : (int)std::lround( 1.0f + ( c - 0.5f ) * 2.0f * ( maxCount - 1.0f ) );
	count          = std::min( std::max( count, 1 ), (int)maxCount );

	float hueAngle = value[ P_HueShift ] * 6.2831853f;
	float ca = std::cos( hueAngle ), sa = std::sin( hueAngle );
	const float k = 0.57735027f;
	float t1 = 1.0f - ca;
	float hueMat[ 9 ] = { ca + t1 * k * k,     -sa * k + t1 * k * k,  sa * k + t1 * k * k,
	                      sa * k + t1 * k * k,  ca + t1 * k * k,     -sa * k + t1 * k * k,
	                     -sa * k + t1 * k * k,  sa * k + t1 * k * k,  ca + t1 * k * k };

	float palFlat[ 24 ];
	for( int i = 0; i < 8; ++i )
	{
		palFlat[ i * 3 + 0 ] = pal[ i ].r;
		palFlat[ i * 3 + 1 ] = pal[ i ].g;
		palFlat[ i * 3 + 2 ] = pal[ i ].b;
	}

	float pixels = 0.0f;
	if( value[ P_Pixels ] >= 0.005f )
		pixels = std::floor( value[ P_Pixels ] * value[ P_Pixels ] * 396.0f + 4.0f );

	if( auto* lt = hs::linkTable() )
	{
		int slot = std::min( std::max( roundi( value[ P_Link ] ), 0 ), 3 );
		hs::LinkSlot v{};
		v.style    = style;
		v.mode     = std::min( std::max( roundi( value[ P_Mode ] ), 0 ), 11 );
		v.layout   = std::min( std::max( roundi( value[ P_Layout ] ), 0 ), 4 );
		v.blurN    = blurN;
		v.palN     = palN;
		std::memcpy( v.pal, palFlat, sizeof( v.pal ) );
		v.phase    = (float)phase;
		v.blurT    = (float)blurT;
		v.scale    = std::exp2( ( value[ P_Scale ] - 0.5f ) * 4.0f );
		v.angle    = angleBase;
		v.soft     = value[ P_Softness ];
		v.count    = (float)count;
		v.centerX  = value[ P_CenterX ] - 0.5f;
		v.centerY  = value[ P_CenterY ] - 0.5f;
		v.dirX     = std::cos( angleBase );
		v.dirY     = std::sin( angleBase );
		v.ext      = ext;
		v.splitX   = std::cos( splitAngle );
		v.splitY   = std::sin( splitAngle );
		v.bands    = std::exp2( ( value[ P_Bands ] - 0.5f ) * 6.0f );
		v.blend    = value[ P_Blend ];
		v.gap      = value[ P_Gap ] * 0.9f;
		v.tail     = value[ P_Tail ];
		v.pixels   = pixels;
		v.stripPos = value[ P_StripPos ];
		v.stripSize = value[ P_StripSize ];
		v.bright   = value[ P_Brightness ] * 2.0f;
		v.sat      = value[ P_Saturation ] * 2.0f;
		std::memcpy( v.hueMat, hueMat, sizeof( v.hueMat ) );
		v.resX     = (float)outW;
		v.resY     = (float)outH;
		hs::linkPublish( lt->slot[ slot ], v );
	}

	glUseProgram( prog );
	glUniform3fv( loc.pal, 8, palFlat );
	glUniform1i( loc.palN, palN );
	glUniform1f( loc.bright, value[ P_Brightness ] * 2.0f );
	glUniform1f( loc.sat, value[ P_Saturation ] * 2.0f );
	glUniformMatrix3fv( loc.hueMat, 1, GL_TRUE, hueMat );
	glUniform2f( loc.res, (float)outW, (float)outH );
	glUniform1f( loc.t, (float)phase );
	glUniform1f( loc.blurT, (float)blurT );
	glUniform1i( loc.blurN, blurN );
	glUniform1i( loc.style, style );
	glUniform1f( loc.scale, std::exp2( ( value[ P_Scale ] - 0.5f ) * 4.0f ) );
	glUniform1f( loc.angle, angleBase );
	glUniform1f( loc.soft, value[ P_Softness ] );
	glUniform1f( loc.count, (float)count );
	glUniform2f( loc.center, value[ P_CenterX ] - 0.5f, value[ P_CenterY ] - 0.5f );
	glUniform2f( loc.dir, std::cos( angleBase ), std::sin( angleBase ) );
	glUniform1f( loc.ext, ext );
	glUniform2f( loc.splitDir, std::cos( splitAngle ), std::sin( splitAngle ) );
	glUniform1i( loc.mode, std::min( std::max( roundi( value[ P_Mode ] ), 0 ), 11 ) );
	glUniform1i( loc.layout, std::min( std::max( roundi( value[ P_Layout ] ), 0 ), 4 ) );
	glUniform1f( loc.bands, std::exp2( ( value[ P_Bands ] - 0.5f ) * 6.0f ) );
	glUniform1f( loc.blend, value[ P_Blend ] );
	glUniform1f( loc.gap, value[ P_Gap ] * 0.9f );
	glUniform1f( loc.tail, value[ P_Tail ] );
	glUniform1f( loc.pixels, pixels );
	glUniform1f( loc.stripPos, value[ P_StripPos ] );
	glUniform1f( loc.stripSize, value[ P_StripSize ] );

	glBindVertexArray( vao );
	glDrawArrays( GL_TRIANGLE_STRIP, 0, 4 );
	glBindVertexArray( 0 );
	glUseProgram( 0 );
	(void)t;
}

FFResult MakeColorPlugin::ProcessOpenGL( ProcessOpenGLStruct* pgl )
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
	drawFrame( haveHost ? hostTime : monoSeconds() );
	return FF_SUCCESS;
}

} // namespace

static CFFGLPluginInfo PluginInfo( PluginFactory< MakeColorPlugin >, "HSMC", "HS Make Color", 2, 3, 1, 0,
                                   FF_SOURCE,
                                   "Colour generator: Solid, Combo Split, Gradient, Radial, Angular, "
                                   "60-30-10, 7 Colour strip, 63 palettes, free colours A-H.",
                                   "HS Make Color - original FFGL source plugin." );

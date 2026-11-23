// HS W BigWord - FFGL effect plugin (giant beat-synced words)
// Original implementation based on the observed 404 FX BigWords behaviour.
#include <FFGLSDK.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "Fonts.h"
#include "Shaders.h"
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
	P_Words = 0,
	P_Change,
	P_WordTime,
	P_NextWord,
	P_Restart,
	P_Order,
	P_Uppercase,

	P_Layout = 7,
	P_Size,
	P_Font,
	P_TextColor, // 10,11,12
	P_TextColor2 = 13,
	P_Look = 16,
	P_Animation,
	P_LetterSpacing,

	P_Background = 19,
	P_BgColor, // 20,21,22

	P_TextLayer = 23,
	P_SubjectKey,
	P_KeyThreshold,
	P_KeySoftness,
	P_SubjectEcho,
	P_Mix,
	P_StackGap,
	P_OutlineWidth,

	kParamCount
};

const char* kChangeNames[ 6 ] = { "Every Beat", "Every 2 Beats", "Every Bar", "Every Half Beat",
	                              "Timer", "Manual (Next Word)" };
const char* kOrderNames[ 2 ]  = { "In Order", "Random" };
const char* kLayoutNames[ 9 ] = { "Auto Mix", "Fill Frame", "Center", "Lower Third", "Top Left",
	                              "Top Right", "Bottom Left", "Bottom Right", "Random Corners" };
const char* kFontNames[ 12 ]  = { "Anton", "Bebas Neue", "Oswald Bold", "League Gothic",
	                              "Archivo Black", "Bowlby One", "Six Caps", "Staatliches",
	                              "Black Ops One", "Bungee", "Rubik Mono", "Monoton Neon" };
const char* kLookNames[ 9 ]   = { "Solid", "Outline", "Shadow 3D", "Glow", "Stretch",
	                              "Stack Repeat", "Glitch", "Gradient", "Stretch 2" };
const char* kAnimNames[ 8 ]   = { "Cut", "Pop", "Slam", "Slide Up", "Slide Left", "Typewriter",
	                              "Flicker", "Zoom" };
const char* kBgNames[ 7 ]     = { "Black", "Cream", "Alternate Black/Cream", "Original Background",
	                              "Transparent", "Custom Color", "White" };
const char* kLayerNames[ 3 ]  = { "Behind Subject", "In Front", "Inside Subject Only" };
const char* kSubjectNames[ 6 ] = { "Input Alpha (keyed)", "Bright Subject", "Dark Subject",
	                               "Green Screen", "Blue Screen", "Whole Picture" };

struct ThumbData
{
	int w = 2, h = 2;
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

int roundi( float v ) { return (int)std::lround( v ); }
float clamp01( float v ) { return std::min( std::max( v, 0.0f ), 1.0f ); }
float easeOut( float t ) { t = clamp01( t ); return 1.0f - ( 1.0f - t ) * ( 1.0f - t ); }
float easeOutBack( float t )
{
	t = clamp01( t );
	const float c1 = 1.70158f, c3 = c1 + 1.0f;
	float x = t - 1.0f;
	return 1.0f + c3 * x * x * x + c1 * x * x;
}
float hashf( float x )
{
	x = std::fmod( x * 0.1031f, 1.0f );
	x *= x + 33.33f;
	x *= x + x;
	return std::fmod( x, 1.0f );
}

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
		std::fprintf( stderr, "HS W BigWord shader error: %s\n", log );
		glDeleteShader( s );
		return 0;
	}
	return s;
}

GLuint linkProgram( const char* vs, const char* fs )
{
	GLuint v = compile( GL_VERTEX_SHADER, vs );
	GLuint f = compile( GL_FRAGMENT_SHADER, fs );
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
		std::fprintf( stderr, "HS W BigWord link error: %s\n", log );
		glDeleteProgram( p );
		return 0;
	}
	return p;
}

GLuint linkWithCommon( const char* vs, const char* body, bool msdf )
{
	std::string fs = "#version 410 core\n";
	fs += bw::kCommon;
	if( msdf )
		fs += bw::kMsdf;
	fs += body;
	return linkProgram( vs, fs.c_str() );
}

struct Vtx
{
	float x, y, u, v;
	float ax, ay, az, aw;
	float bx, by, bz, bw;
};

struct Word
{
	std::u32string text;
};

class BigWordPlugin : public CFFGLPlugin
{
public:
	BigWordPlugin() :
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
	unsigned int Resize( const FFGLViewportStruct* vp ) override;
	FFResult SetFloatParameter( unsigned int index, float value ) override;
	float GetFloatParameter( unsigned int index ) override;
	FFResult SetTextParameter( unsigned int index, const char* value ) override;
	char* GetTextParameter( unsigned int index ) override;
	char* GetParameterDisplay( unsigned int index ) override;
	FFResult SetTime( double t ) override;
	void SetBeatInfo( float newBpm, float barPhase ) override;

private:
	void registerParams();
	void parseWords();
	void updateWords( double now, double dt );
	void drawBackground( GLuint inputTex, float maxU, float maxV, int wordSerial );
	void drawSubject( GLuint inputTex, float maxU, float maxV, float time );
	void drawText( GLuint inputTex, float maxU, float maxV, float time, float animT );
	void composite( GLuint hostFbo, GLuint inputTex, float maxU, float maxV );
	void ensureFbo( int w, int h );
	void pushQuad( std::vector< Vtx >& verts, const bw::Quad& q, float dx, float dy, float sx,
	               float sy, float cx, float cy, float alpha, float colScale, float gx0, float gx1 );

	float value[ kParamCount ];
	std::string wordsText;
	std::vector< Word > words;
	int wordIndex  = 0;
	int wordSerial = 0;
	double wordStart = 0;
	double lastTime  = 0;
	double hostTime  = 0;
	bool haveHost    = false;
	bool hostInit    = false;
	bool nextReq     = false;
	bool restartReq  = false;
	float bpm        = 120.0f;
	double beatAccum = 0;

	std::vector< bw::Font > fonts;

	GLuint textProg = 0, bgProg = 0, subjectProg = 0, blitProg = 0;
	GLuint fullVao = 0, fullVbo = 0, textVao = 0, textVbo = 0;
	GLuint sceneFbo = 0, sceneTex = 0;
	int outW = 0, outH = 0;
	int fboW = 0, fboH = 0;
	bool glReady = false;

	struct TextLoc
	{
		GLint color, color2, look, outline, glow, in, maxUV, mask, matte, thr, soft, time,
			atlas, atlasSize, pxRange, viewport;
	} tl{};
	struct BgLoc
	{
		GLint in, maxUV, bg, bgColor;
	} bl{};
	struct SubjectLoc
	{
		GLint in, maxUV, matte, thr, soft, echo, echoOff, echoCol;
	} sl{};
	struct BlitLoc
	{
		GLint in, maxUV, alpha;
	} pl{};

	char displayBuf[ 128 ];
};

// ------------------------------------------------------------------ params

void BigWordPlugin::registerParams()
{
	auto option = [ & ]( unsigned index, const char* name, const char* const* names, int count,
	                     float def ) {
		SetOptionParamInfo( index, name, count, def );
		for( int i = 0; i < count; ++i )
			SetParamElementInfo( index, i, names[ i ], (float)i );
		value[ index ] = def;
	};
	auto standard = [ & ]( unsigned index, const char* name, float def, float lo = 0.0f,
	                       float hi = 1.0f ) {
		SetParamInfo( index, name, FF_TYPE_STANDARD, def );
		SetParamRange( index, lo, hi );
		value[ index ] = def;
	};

	SetParamInfo( P_Words, "Words", FF_TYPE_TEXT,
	              "BABE WHY PLAYING GAMES DONT KEEP THESE FEEL SAME ME TELL YOU" );
	wordsText = "BABE WHY PLAYING GAMES DONT KEEP THESE FEEL SAME ME TELL YOU";
	option( P_Change, "Change", kChangeNames, 6, 0.0f );
	standard( P_WordTime, "Word Time", 0.6f, 0.1f, 5.0f );
	SetParamInfo( P_NextWord, "Next Word", FF_TYPE_EVENT, false );
	SetParamInfo( P_Restart, "Restart Words", FF_TYPE_EVENT, false );
	option( P_Order, "Order", kOrderNames, 2, 0.0f );
	SetParamInfo( P_Uppercase, "Uppercase", FF_TYPE_BOOLEAN, true );
	value[ P_Uppercase ] = 1.0f;

	option( P_Layout, "Layout", kLayoutNames, 9, 0.0f );
	standard( P_Size, "Size", 1.0f, 0.2f, 1.6f );
	option( P_Font, "Font", kFontNames, 12, 0.0f );
	struct ColDef
	{
		const char* nm;
		float r, g, b;
	};
	const ColDef cols[ 3 ] = { { "Text Color", 0.878f, 0.078f, 0.11f },
	                           { "Text Color 2", 1.0f, 0.75f, 0.2f },
	                           { "Background Color", 0.1f, 0.1f, 0.1f } };
	const unsigned colBase[ 3 ] = { P_TextColor, P_TextColor2, P_BgColor };
	const FFUInt32 colType[ 3 ] = { FF_TYPE_RED, FF_TYPE_GREEN, FF_TYPE_BLUE };
	for( int c = 0; c < 3; ++c )
	{
		const char* suffix[ 3 ] = { "", "_green", "_blue" };
		const float v[ 3 ] = { cols[ c ].r, cols[ c ].g, cols[ c ].b };
		for( int k = 0; k < 3; ++k )
		{
			char nm[ 64 ];
			std::snprintf( nm, sizeof( nm ), "%s%s", cols[ c ].nm, suffix[ k ] );
			SetParamInfo( colBase[ c ] + k, nm, colType[ k ], v[ k ] );
			value[ colBase[ c ] + k ] = v[ k ];
		}
	}
	option( P_Look, "Look", kLookNames, 9, 0.0f );
	option( P_Animation, "Animation", kAnimNames, 8, 0.0f );
	standard( P_LetterSpacing, "Letter Spacing", 0.0f, -0.1f, 0.4f );

	option( P_Background, "Background", kBgNames, 7, 2.0f );
	option( P_TextLayer, "Text Layer", kLayerNames, 3, 0.0f );
	option( P_SubjectKey, "Subject Key", kSubjectNames, 6, 0.0f );
	standard( P_KeyThreshold, "Key Threshold", 0.35f, 0.0f, 1.0f );
	standard( P_KeySoftness, "Key Softness", 0.08f, 0.0f, 0.5f );
	standard( P_SubjectEcho, "Subject Echo", 0.6f, 0.0f, 1.0f );
	standard( P_Mix, "Mix", 1.0f, 0.0f, 1.0f );
	standard( P_StackGap, "Stack Gap", 0.13f, 0.0f, 1.0f );
	standard( P_OutlineWidth, "Outline Width", 0.35f, 0.0f, 1.0f );

	for( unsigned i = P_Words; i <= P_Uppercase; ++i )
		SetParamGroup( i, "Words" );
	for( unsigned i = P_Layout; i <= P_LetterSpacing; ++i )
		SetParamGroup( i, "Look" );
	for( unsigned i = P_Background; i <= P_BgColor + 2; ++i )
		SetParamGroup( i, "Background" );
	for( unsigned i = P_TextLayer; i <= P_SubjectEcho; ++i )
		SetParamGroup( i, "Subject" );
	SetParamGroup( P_Mix, "Output" );
	SetParamGroup( P_StackGap, "Look" );
	SetParamGroup( P_OutlineWidth, "Look" );
}

FFResult BigWordPlugin::SetFloatParameter( unsigned int index, float v )
{
	if( index >= kParamCount )
		return FF_FAIL;
	if( index == P_NextWord )
	{
		if( v != 0.0f )
			nextReq = true;
		return FF_SUCCESS;
	}
	if( index == P_Restart )
	{
		if( v != 0.0f )
			restartReq = true;
		return FF_SUCCESS;
	}
	value[ index ] = v;
	if( index == P_Uppercase )
		parseWords();
	return FF_SUCCESS;
}

float BigWordPlugin::GetFloatParameter( unsigned int index )
{
	return index < kParamCount ? value[ index ] : 0.0f;
}

FFResult BigWordPlugin::SetTextParameter( unsigned int index, const char* v )
{
	if( index == P_Words )
	{
		wordsText = v ? v : "";
		parseWords();
		wordIndex  = 0;
		wordSerial = 0;
		wordStart  = monoSeconds();
		return FF_SUCCESS;
	}
	return FF_FAIL;
}

char* BigWordPlugin::GetTextParameter( unsigned int index )
{
	if( index == P_Words )
		return const_cast< char* >( wordsText.c_str() );
	return (char*)FF_FAIL;
}

char* BigWordPlugin::GetParameterDisplay( unsigned int index )
{
	auto opt = [ & ]( const char* const* names, int count ) -> char* {
		int i = std::min( std::max( roundi( value[ index ] ), 0 ), count - 1 );
		std::snprintf( displayBuf, sizeof( displayBuf ), "%s", names[ i ] );
		return displayBuf;
	};
	switch( index )
	{
	case P_Change: return opt( kChangeNames, 6 );
	case P_Order: return opt( kOrderNames, 2 );
	case P_Layout: return opt( kLayoutNames, 9 );
	case P_Font: return opt( kFontNames, 12 );
	case P_Look: return opt( kLookNames, 9 );
	case P_Animation: return opt( kAnimNames, 8 );
	case P_Background: return opt( kBgNames, 7 );
	case P_TextLayer: return opt( kLayerNames, 3 );
	case P_SubjectKey: return opt( kSubjectNames, 6 );
	default: break;
	}
	std::snprintf( displayBuf, sizeof( displayBuf ), "%.2f", value[ index ] );
	return displayBuf;
}

FFResult BigWordPlugin::SetTime( double t )
{
	hostTime = t;
	haveHost = true;
	return FF_SUCCESS;
}

void BigWordPlugin::SetBeatInfo( float newBpm, float barPhase )
{
	if( newBpm > 0.0f )
		bpm = std::min( std::max( newBpm, 20.0f ), 500.0f );
}

void BigWordPlugin::parseWords()
{
	auto upperCp = []( char32_t c ) -> char32_t {
		if( c >= 'a' && c <= 'z' ) return c - 32;
		if( c >= 0xE0 && c <= 0xFE && c != 0xF7 ) return c - 0x20;
		if( c == 0xFF ) return 0x178;
		if( c == 0x131 ) return 0x49; // dotless i
		if( c == 0x17F ) return 0x53; // long s
		if( c == 0x1B0 ) return 0x1AF; // ư
		if( c == 0x1A1 ) return 0x1A0; // ơ
		if( c >= 0x0100 && c <= 0x017F && ( c & 1 ) ) return c - 1;
		if( c >= 0x1EA1 && c <= 0x1EF9 && ( c & 1 ) ) return c - 1;
		return c;
	};

	words.clear();
	std::u32string cur;
	const std::string& t = wordsText;
	for( size_t i = 0; i < t.size(); )
	{
		unsigned char b = (unsigned char)t[ i ];
		char32_t cp      = 0;
		size_t adv       = 1;
		if( b < 0x80 )
			cp = b;
		else if( ( b >> 5 ) == 0x6 && i + 1 < t.size() )
		{
			cp  = ( ( b & 0x1F ) << 6 ) | ( (unsigned char)t[ i + 1 ] & 0x3F );
			adv = 2;
		}
		else if( ( b >> 4 ) == 0xE && i + 2 < t.size() )
		{
			cp  = ( ( b & 0x0F ) << 12 ) | ( ( (unsigned char)t[ i + 1 ] & 0x3F ) << 6 ) |
			     ( (unsigned char)t[ i + 2 ] & 0x3F );
			adv = 3;
		}
		else if( ( b >> 3 ) == 0x1E && i + 3 < t.size() )
		{
			cp  = ( ( b & 0x07 ) << 18 ) | ( ( (unsigned char)t[ i + 1 ] & 0x3F ) << 12 ) |
			     ( ( (unsigned char)t[ i + 2 ] & 0x3F ) << 6 ) |
			     ( (unsigned char)t[ i + 3 ] & 0x3F );
			adv = 4;
		}
		else
		{
			i++;
			continue;
		}
		i += adv;
		if( cp == 0x20 || cp == 0x09 || cp == 0x0A || cp == 0x0D )
		{
			if( !cur.empty() )
			{
				words.push_back( { cur } );
				cur.clear();
			}
			continue;
		}
		if( value[ P_Uppercase ] > 0.5f )
			cp = upperCp( cp );
		cur.push_back( cp );
	}
	if( !cur.empty() )
		words.push_back( { cur } );
	if( words.empty() )
		words.push_back( { U"" } );
}

void BigWordPlugin::updateWords( double now, double dt )
{
	if( !haveHost )
		hostTime = now;
	if( restartReq )
	{
		restartReq = false;
		wordIndex  = 0;
		wordSerial = 0;
		wordStart  = now;
		beatAccum  = 0;
	}
	auto stepWord = [ & ]() {
		wordSerial++;
		wordStart = now;
		beatAccum = 0;
		int n = (int)words.size();
		if( n > 1 )
		{
			if( value[ P_Order ] > 0.5f )
			{
				int ni = wordIndex;
				for( int k = 0; k < 6 && ni == wordIndex; ++k )
					ni = (int)( hashf( (float)( wordSerial + k * 17 ) ) * n );
				wordIndex = ni % n;
			}
			else
				wordIndex = ( wordIndex + 1 ) % n;
		}
	};
	int change = std::min( std::max( roundi( value[ P_Change ] ), 0 ), 5 );
	if( nextReq )
	{
		nextReq = false;
		stepWord();
	}
	beatAccum += dt * (double)bpm / 60.0;
	float beats = 0.0f;
	switch( change )
	{
	case 0: beats = 1.0f; break;
	case 1: beats = 2.0f; break;
	case 2: beats = 4.0f; break;
	case 3: beats = 0.5f; break;
	default: break;
	}
	bool advance = false;
	if( change <= 3 && beats > 0.0f )
	{
		if( beatAccum >= beats )
		{
			beatAccum = std::fmod( beatAccum, beats );
			advance   = true;
		}
	}
	else if( change == 4 )
	{
		if( now - wordStart >= std::max( 0.1, (double)value[ P_WordTime ] ) )
			advance = true;
	}
	if( advance )
		stepWord();
	if( wordIndex < 0 || wordIndex >= (int)words.size() )
		wordIndex = 0;
}

// ------------------------------------------------------------------ GL

FFResult BigWordPlugin::InitGL( const FFGLViewportStruct* vp )
{
	outW = std::max( 1, (int)vp->width );
	outH = std::max( 1, (int)vp->height );
	if( !bw::loadFonts( fonts ) )
		return FF_FAIL;

	textProg    = linkWithCommon( bw::kTextVS, bw::kTextFSBody, true );
	bgProg      = linkWithCommon( bw::kFullVS, bw::kBgFSBody, false );
	subjectProg = linkWithCommon( bw::kFullVS, bw::kSubjectFSBody, false );
	blitProg    = linkProgram( bw::kFullVS, bw::kBlitFS );
	if( !textProg || !bgProg || !subjectProg || !blitProg )
		return FF_FAIL;

	glGenVertexArrays( 1, &fullVao );
	glGenBuffers( 1, &fullVbo );
	glBindVertexArray( fullVao );
	glBindBuffer( GL_ARRAY_BUFFER, fullVbo );
	const float quad[ 16 ] = { -1, -1, 0, 0, 1, -1, 1, 0, -1, 1, 0, 1, 1, 1, 1, 1 };
	glBufferData( GL_ARRAY_BUFFER, sizeof( quad ), quad, GL_STATIC_DRAW );
	glEnableVertexAttribArray( 0 );
	glVertexAttribPointer( 0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof( float ), nullptr );
	glEnableVertexAttribArray( 1 );
	glVertexAttribPointer( 1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof( float ),
	                       (void*)( 2 * sizeof( float ) ) );

	glGenVertexArrays( 1, &textVao );
	glGenBuffers( 1, &textVbo );
	glBindVertexArray( textVao );
	glBindBuffer( GL_ARRAY_BUFFER, textVbo );
	glBufferData( GL_ARRAY_BUFFER, 6 * 12 * sizeof( float ) * 512, nullptr, GL_DYNAMIC_DRAW );
	glEnableVertexAttribArray( 0 );
	glVertexAttribPointer( 0, 4, GL_FLOAT, GL_FALSE, 12 * sizeof( float ), nullptr );
	glEnableVertexAttribArray( 1 );
	glVertexAttribPointer( 1, 4, GL_FLOAT, GL_FALSE, 12 * sizeof( float ),
	                       (void*)( 4 * sizeof( float ) ) );
	glEnableVertexAttribArray( 2 );
	glVertexAttribPointer( 2, 4, GL_FLOAT, GL_FALSE, 12 * sizeof( float ),
	                       (void*)( 8 * sizeof( float ) ) );
	glBindVertexArray( 0 );

#define L( loc, prog, name ) loc = glGetUniformLocation( prog, name )
	L( tl.color, textProg, "uColor" );
	L( tl.color2, textProg, "uColor2" );
	L( tl.look, textProg, "uLook" );
	L( tl.outline, textProg, "uOutlinePx" );
	L( tl.glow, textProg, "uGlow" );
	L( tl.in, textProg, "uIn" );
	L( tl.maxUV, textProg, "uMaxUV" );
	L( tl.mask, textProg, "uMask" );
	L( tl.matte, textProg, "uMatte" );
	L( tl.thr, textProg, "uThr" );
	L( tl.soft, textProg, "uSoft" );
	L( tl.time, textProg, "uTime" );
	L( tl.atlas, textProg, "uAtlas" );
	L( tl.atlasSize, textProg, "uAtlasSize" );
	L( tl.pxRange, textProg, "uPxRange" );
	L( tl.viewport, textProg, "uViewport" );
	L( bl.in, bgProg, "uIn" );
	L( bl.maxUV, bgProg, "uMaxUV" );
	L( bl.bg, bgProg, "uBg" );
	L( bl.bgColor, bgProg, "uBgColor" );
	L( sl.in, subjectProg, "uIn" );
	L( sl.maxUV, subjectProg, "uMaxUV" );
	L( sl.matte, subjectProg, "uMatte" );
	L( sl.thr, subjectProg, "uThr" );
	L( sl.soft, subjectProg, "uSoft" );
	L( sl.echo, subjectProg, "uEcho" );
	L( sl.echoOff, subjectProg, "uEchoOff" );
	L( sl.echoCol, subjectProg, "uEchoCol" );
	L( pl.in, blitProg, "uIn" );
	L( pl.maxUV, blitProg, "uMaxUV" );
	L( pl.alpha, blitProg, "uAlpha" );
#undef L

	ensureFbo( outW, outH );
	parseWords();
	lastTime  = monoSeconds();
	wordStart = lastTime;
	glReady   = true;
	return FF_SUCCESS;
}

FFResult BigWordPlugin::DeInitGL()
{
	for( auto& f : fonts )
		if( f.tex )
			glDeleteTextures( 1, &f.tex );
	fonts.clear();
	if( sceneFbo )
		glDeleteFramebuffers( 1, &sceneFbo );
	if( sceneTex )
		glDeleteTextures( 1, &sceneTex );
	if( fullVao )
		glDeleteVertexArrays( 1, &fullVao );
	if( fullVbo )
		glDeleteBuffers( 1, &fullVbo );
	if( textVao )
		glDeleteVertexArrays( 1, &textVao );
	if( textVbo )
		glDeleteBuffers( 1, &textVbo );
	if( textProg )
		glDeleteProgram( textProg );
	if( bgProg )
		glDeleteProgram( bgProg );
	if( subjectProg )
		glDeleteProgram( subjectProg );
	if( blitProg )
		glDeleteProgram( blitProg );
	sceneFbo = sceneTex = fullVao = fullVbo = textVao = textVbo = 0;
	textProg = bgProg = subjectProg = blitProg = 0;
	glReady = false;
	return FF_SUCCESS;
}

unsigned int BigWordPlugin::Resize( const FFGLViewportStruct* vp )
{
	CFFGLPlugin::Resize( vp );
	outW = std::max( 1, (int)vp->width );
	outH = std::max( 1, (int)vp->height );
	if( glReady )
		ensureFbo( outW, outH );
	return FF_SUCCESS;
}

void BigWordPlugin::ensureFbo( int w, int h )
{
	w = std::max( 1, w );
	h = std::max( 1, h );
	if( sceneFbo && sceneTex && w == fboW && h == fboH )
		return;
	fboW = w;
	fboH = h;
	if( sceneFbo )
		glDeleteFramebuffers( 1, &sceneFbo );
	if( sceneTex )
		glDeleteTextures( 1, &sceneTex );
	sceneFbo = sceneTex = 0;
	glGenTextures( 1, &sceneTex );
	glBindTexture( GL_TEXTURE_2D, sceneTex );
	glTexImage2D( GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE );
	glGenFramebuffers( 1, &sceneFbo );
	glBindFramebuffer( GL_FRAMEBUFFER, sceneFbo );
	glFramebufferTexture2D( GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, sceneTex, 0 );
	glBindFramebuffer( GL_FRAMEBUFFER, 0 );
	glBindTexture( GL_TEXTURE_2D, 0 );
}

// ------------------------------------------------------------------ drawing

void BigWordPlugin::drawBackground( GLuint inputTex, float maxU, float maxV, int serial )
{
	int bgOpt = std::min( std::max( roundi( value[ P_Background ] ), 0 ), 6 );
	if( bgOpt == 4 )
	{
		glClearColor( 0, 0, 0, 0 );
		glClear( GL_COLOR_BUFFER_BIT );
		return;
	}
	int bg = 0;
	if( bgOpt == 0 ) bg = 0;
	else if( bgOpt == 1 ) bg = 1;
	else if( bgOpt == 2 ) bg = ( ( serial / 2 ) & 1 ) ? 1 : 0;
	else if( bgOpt == 3 ) bg = 2;
	else if( bgOpt == 5 ) bg = 4;
	else bg = 5;

	glUseProgram( bgProg );
	glActiveTexture( GL_TEXTURE0 );
	glBindTexture( GL_TEXTURE_2D, inputTex );
	glUniform1i( bl.in, 0 );
	glUniform2f( bl.maxUV, maxU, maxV );
	glUniform1i( bl.bg, bg );
	glUniform3f( bl.bgColor, value[ P_BgColor ], value[ P_BgColor + 1 ], value[ P_BgColor + 2 ] );
	glDisable( GL_BLEND );
	glBindVertexArray( fullVao );
	glDrawArrays( GL_TRIANGLE_STRIP, 0, 4 );
	glBindVertexArray( 0 );
	glUseProgram( 0 );
}

void BigWordPlugin::drawSubject( GLuint inputTex, float maxU, float maxV, float time )
{
	int matte = std::min( std::max( roundi( value[ P_SubjectKey ] ), 0 ), 5 );
	glUseProgram( subjectProg );
	glActiveTexture( GL_TEXTURE0 );
	glBindTexture( GL_TEXTURE_2D, inputTex );
	glUniform1i( sl.in, 0 );
	glUniform2f( sl.maxUV, maxU, maxV );
	glUniform1i( sl.matte, matte );
	glUniform1f( sl.thr, value[ P_KeyThreshold ] );
	glUniform1f( sl.soft, value[ P_KeySoftness ] );
	float echo = value[ P_SubjectEcho ];
	glUniform1f( sl.echo, echo );
	glUniform2f( sl.echoOff, 0.012f + 0.003f * std::sin( time * 1.7f ), 0.006f );
	glUniform3f( sl.echoCol, 0.05f, 0.75f, 0.45f );
	glEnable( GL_BLEND );
	glBlendFunc( GL_ONE, GL_ONE_MINUS_SRC_ALPHA );
	glBindVertexArray( fullVao );
	glDrawArrays( GL_TRIANGLE_STRIP, 0, 4 );
	glBindVertexArray( 0 );
	glUseProgram( 0 );
}

void BigWordPlugin::pushQuad( std::vector< Vtx >& verts, const bw::Quad& q, float dx, float dy,
                              float sx, float sy, float cx, float cy, float alpha,
                              float colScale, float gx0, float gx1 )
{
	auto tr = [ & ]( float x, float y ) {
		x = ( x - cx ) * sx + cx + dx;
		y = ( y - cy ) * sy + cy + dy;
		return std::pair< float, float >( x, y );
	};
	auto p00 = tr( q.x0, q.y0 );
	auto p10 = tr( q.x1, q.y0 );
	auto p11 = tr( q.x1, q.y1 );
	auto p01 = tr( q.x0, q.y1 );
	Vtx v;
	v.ax = v.ay = v.az = 0.0f;
	v.bz     = 0.0f;
	v.bw     = 0.0f;
	v.bx     = alpha;
	v.by     = colScale;
	auto emit = [ & ]( float x, float y, float u, float vv, float gx ) {
		v.x  = x;
		v.y  = y;
		v.u  = u;
		v.v  = vv;
		v.aw = gx;
		verts.push_back( v );
	};
	emit( p00.first, p00.second, q.u0, q.v0, gx0 );
	emit( p10.first, p10.second, q.u1, q.v0, gx0 );
	emit( p11.first, p11.second, q.u1, q.v1, gx1 );
	emit( p00.first, p00.second, q.u0, q.v0, gx0 );
	emit( p11.first, p11.second, q.u1, q.v1, gx1 );
	emit( p01.first, p01.second, q.u0, q.v1, gx1 );
}

void BigWordPlugin::drawText( GLuint inputTex, float maxU, float maxV, float time, float animT )
{
	if( words.empty() )
		return;
	const Word& word = words[ std::min( std::max( wordIndex, 0 ), (int)words.size() - 1 ) ];
	if( word.text.empty() )
		return;
	int fi = std::min( std::max( roundi( value[ P_Font ] ), 0 ), (int)fonts.size() - 1 );
	const bw::Font& font = fonts[ fi ];
	float W = (float)outW, H = (float)outH;
	float size = value[ P_Size ];
	float spacing = value[ P_LetterSpacing ] * H * size;

	int look   = std::min( std::max( roundi( value[ P_Look ] ), 0 ), 8 );
	int layout = std::min( std::max( roundi( value[ P_Layout ] ), 0 ), 8 );
	// 404 Auto Mix order measured with Next Word: Fill, Bottom Left, Top Right,
	// Top Left, Center, Bottom Right, Lower Third (period 7).
	if( layout == 0 )
	{
		static const int kAuto[ 7 ] = { 1, 6, 5, 4, 2, 7, 3 };
		layout = kAuto[ wordSerial % 7 ];
	}
	bool autoMix = false; // Auto Mix now reuses the explicit layout rules
	int autoVar  = 0;

	std::vector< bw::Quad > quads;
	float em = H * 0.45f * size;
	auto relayout = [ & ]( float scale ) {
		em *= scale;
		quads.clear();
		bw::layoutLine( font, word.text, quads, 0.0f, 0.0f, em, spacing );
	};
	auto ink = [ & ]( float& x0, float& y0, float& x1, float& y1 ) {
		bw::inkBoundsInk( quads, font, x0, y0, x1, y1 );
	};
	relayout( 1.0f );
	float ix0, iy0, ix1, iy1;
	ink( ix0, iy0, ix1, iy1 );
	float inkW = std::max( ix1 - ix0, 1e-3f ), inkH = std::max( iy1 - iy0, 1e-3f );
	float dx = 0, dy = 0;

	auto stretch = [ & ]( float tx, float ty ) {
		float ccx = ( ix0 + ix1 ) * 0.5f, ccy = ( iy0 + iy1 ) * 0.5f;
		for( auto& q : quads )
		{
			q.x0 = ccx + ( q.x0 - ccx ) * tx;
			q.x1 = ccx + ( q.x1 - ccx ) * tx;
			q.y0 = ccy + ( q.y0 - ccy ) * ty;
			q.y1 = ccy + ( q.y1 - ccy ) * ty;
		}
		ink( ix0, iy0, ix1, iy1 );
		inkW = std::max( ix1 - ix0, 1e-3f );
		inkH = std::max( iy1 - iy0, 1e-3f );
	};
	auto centerX = [ & ]() { dx = ( W - inkW ) * 0.5f - ix0; };

	if( layout == 8 )
		layout = 4 + (int)( hashf( (float)wordSerial * 3.7f ) * 4.0f );

	if( layout == 1 ) // Fill Frame: uniform fit, targets capped at the frame
	{
		float tw = std::min( W * 0.95f * size, W * 0.98f );
		float th = std::min( H * 0.90f * size, H * 0.98f );
		float sc = std::min( tw / inkW, th / inkH );
		relayout( sc );
		ink( ix0, iy0, ix1, iy1 );
		inkW = ix1 - ix0;
		inkH = iy1 - iy0;
		centerX();
		dy = ( H - inkH ) * 0.5f - iy0;
	}
	else if( layout == 2 ) // Center: fixed cap height, shrink to fit
	{
		em = H * 0.512f * size;
		quads.clear();
		bw::layoutLine( font, word.text, quads, 0.0f, 0.0f, em, spacing );
		ink( ix0, iy0, ix1, iy1 );
		inkW = ix1 - ix0;
		inkH = iy1 - iy0;
		if( inkW > W * 0.95f )
		{
			float k = W * 0.95f / inkW;
			em *= k;
			spacing *= k;
			quads.clear();
			bw::layoutLine( font, word.text, quads, 0.0f, 0.0f, em, spacing );
			ink( ix0, iy0, ix1, iy1 );
			inkW = ix1 - ix0;
			inkH = iy1 - iy0;
		}
		centerX();
		dy = ( H - inkH ) * 0.5f - iy0;
	}
	else if( layout == 3 ) // Lower Third: thin band, width stretched, fixed height
	{
		em = H * 0.20f * size;
		quads.clear();
		bw::layoutLine( font, word.text, quads, 0.0f, 0.0f, em, spacing );
		ink( ix0, iy0, ix1, iy1 );
		inkW = ix1 - ix0;
		inkH = iy1 - iy0;
		stretch( W * 0.91f / inkW, 1.0f );
		centerX();
		dy = H * 0.31f - iy0;
	}
	else // corners: uniform font size, fixed margins, no horizontal stretch
	{
		em = H * 0.54f * size;
		quads.clear();
		bw::layoutLine( font, word.text, quads, 0.0f, 0.0f, em, spacing );
		ink( ix0, iy0, ix1, iy1 );
		inkW = ix1 - ix0;
		inkH = iy1 - iy0;
		float mx = W * 0.03f, my = H * 0.035f;
		if( layout == 4 ) { dx = mx - ix0; dy = ( H - my ) - iy1; }
		else if( layout == 5 ) { dx = ( W - mx ) - ix1; dy = ( H - my ) - iy1; }
		else if( layout == 6 ) { dx = mx - ix0; dy = my - iy0; }
		else { dx = ( W - mx ) - ix1; dy = my - iy0; }
	}

	if( look == 4 ) // Stretch: widen glyphs first, then re-anchor inside the frame
	{
		float targetW = std::min( W * 0.758f * size, W * 0.94f );
		stretch( targetW / std::max( inkW, 1e-3f ), 1.0f );
		if( layout <= 2 )
		{
			centerX();
			dy = ( H - inkH ) * 0.5f - iy0;
		}
		else if( layout == 3 )
		{
			centerX();
			dy = H * 0.31f - iy0;
		}
		else
		{
			float mx = W * 0.03f, my = H * 0.035f;
			if( layout == 4 ) { dx = mx - ix0; dy = ( H - my ) - iy1; }
			else if( layout == 5 ) { dx = ( W - mx ) - ix1; dy = ( H - my ) - iy1; }
			else if( layout == 6 ) { dx = mx - ix0; dy = my - iy0; }
			else { dx = ( W - mx ) - ix1; dy = my - iy0; }
		}
		if( ix0 + dx < 0.0f ) dx = -ix0;
		if( ix1 + dx > W ) dx = W - ix1;
	}

	// pushQuad adds dx/dy once; keep the centre in unshifted layout space
	float cx = ix0 + inkW * 0.5f;
	float cy = iy0 + inkH * 0.5f;
	float sx = 1.0f, sy = 1.0f, adx = 0.0f, ady = 0.0f, animAlpha = 1.0f;
	int anim = std::min( std::max( roundi( value[ P_Animation ] ), 0 ), 7 );
	float t  = clamp01( animT );
	if( anim == 1 ) // pop
	{
		float s = easeOutBack( t );
		sx = sy = 0.2f + 0.8f * s;
		animAlpha = clamp01( t * 4.0f );
	}
	else if( anim == 2 ) // slam
	{
		float s = 1.0f + 0.7f * ( 1.0f - t ) * ( 1.0f - t );
		sx = sy = s;
		ady = ( 1.0f - t ) * H * 0.06f;
		animAlpha = clamp01( t * 5.0f );
	}
	else if( anim == 3 ) // slide up
	{
		ady = -( 1.0f - t ) * H * 0.35f;
		animAlpha = clamp01( t * 3.0f );
	}
	else if( anim == 4 ) // slide left
	{
		adx = ( 1.0f - t ) * W * 0.45f;
		animAlpha = clamp01( t * 3.0f );
	}
	else if( anim == 6 ) // flicker
	{
		if( t < 0.72f )
			animAlpha = hashf( std::floor( t * 18.0f ) ) > 0.45f ? 1.0f : 0.12f;
	}
	else if( anim == 7 ) // zoom
	{
		float s = 0.45f + 0.55f * easeOut( t );
		sx = sy = s;
		animAlpha = clamp01( t * 3.0f );
	}

	int reveal = (int)quads.size();
	if( anim == 5 )
		reveal = std::min( reveal, (int)std::floor( t * ( quads.size() + 1.0f ) ) );

	float outlinePx = std::max( 1.0f, inkH * ( 0.004f + value[ P_OutlineWidth ] * 0.012f ) );
	float glowAmt   = 0.0f;
	int shaderLook  = look;
	if( look == 1 ) shaderLook = 1;
	else if( look == 3 ) shaderLook = 3;
	else if( look == 7 ) shaderLook = 7;
	else shaderLook = 0;

	std::vector< Vtx > verts;
	verts.reserve( quads.size() * 6 * ( look == 2 ? 9 : ( look == 5 ? 3 : 1 ) ) );

	auto addLayer = [ & ]( float offX, float offY, float scaleX, float scaleY, float alpha,
	                       float colScale ) {
		for( int i = 0; i < reveal && i < (int)quads.size(); ++i )
		{
			const bw::Quad& q = quads[ i ];
			float g0 = ( q.y0 - iy0 ) / std::max( inkH, 1e-3f );
			float g1 = ( q.y1 - iy0 ) / std::max( inkH, 1e-3f );
			float gx0 = clamp01( g0 ), gx1 = clamp01( g1 );
			float qdx = adx + offX;
			float qdy = ady + offY;
			if( look == 8 )
				qdx += ( hashf( (float)i * 13.7f + std::floor( time * 8.0f ) ) - 0.5f ) * em * 0.06f;
			pushQuad( verts, q, qdx + dx, qdy + dy, sx * scaleX, sy * scaleY, cx, cy, alpha,
			          colScale, gx0, gx1 );
		}
	};

	if( look == 2 ) // shadow 3D: dark extrusion to the right/bottom
	{
		for( int i = 8; i >= 1; --i )
			addLayer( -i * em * 0.013f, -i * em * 0.013f, 1.0f, 1.0f, animAlpha, 0.40f );
		addLayer( 0, 0, 1.0f, 1.0f, animAlpha, 1.0f );
	}
	else if( look == 5 ) // stack repeat: same size, dark copies above/below
	{
		for( int i = -2; i <= 2; ++i )
			if( i != 0 )
				addLayer( 0, i * inkH * ( 1.0f + value[ P_StackGap ] ), 1.0f, 1.0f, animAlpha * 0.40f, 1.0f );
		addLayer( 0, 0, 1.0f, 1.0f, animAlpha, 1.0f );
	}
	else if( look == 4 ) // Stretch already applied to the glyphs above
	{
		addLayer( 0, 0, 1.0f, 1.0f, animAlpha, 1.0f );
	}
	else if( look == 8 ) // stretch 2: letters jitter horizontally over time
	{
		addLayer( 0, 0, 1.0f, 1.0f, animAlpha, 1.0f );
	}
	else if( look == 6 ) // glitch: horizontal bands shifted in X
	{
		const int N = 10;
		for( int i = 0; i < reveal && i < (int)quads.size(); ++i )
		{
			const bw::Quad& q = quads[ i ];
			for( int j = 0; j < N; ++j )
			{
				float t0 = (float)j / N, t1 = (float)( j + 1 ) / N;
				bw::Quad qs = q;
				qs.y0 = q.y0 + ( q.y1 - q.y0 ) * t0;
				qs.y1 = q.y0 + ( q.y1 - q.y0 ) * t1;
				qs.v0 = q.v0 + ( q.v1 - q.v0 ) * t0;
				qs.v1 = q.v0 + ( q.v1 - q.v0 ) * t1;
				float band = std::floor( ( ( qs.y0 + qs.y1 ) * 0.5f ) /
				                         std::max( inkH / (float)N, 1e-3f ) );
				float off = ( hashf( band * 1.7f + std::floor( time * 12.0f ) ) - 0.5f ) *
				            em * 0.055f;
				float g0 = ( qs.y0 - iy0 ) / std::max( inkH, 1e-3f );
				float g1 = ( qs.y1 - iy0 ) / std::max( inkH, 1e-3f );
				pushQuad( verts, qs, adx + dx + off, ady + dy, sx, sy, cx, cy, animAlpha, 1.0f,
				          clamp01( g0 ), clamp01( g1 ) );
			}
		}
	}
	else if( look == 3 ) // glow
	{
		glowAmt = 0.9f;
		addLayer( 0, 0, 1.0f, 1.0f, animAlpha, 1.0f );
	}
	else
		addLayer( 0, 0, 1.0f, 1.0f, animAlpha, 1.0f );

	if( verts.empty() )
		return;

	glUseProgram( textProg );
	glActiveTexture( GL_TEXTURE0 );
	glBindTexture( GL_TEXTURE_2D, inputTex );
	glActiveTexture( GL_TEXTURE1 );
	glBindTexture( GL_TEXTURE_2D, font.tex );
	glUniform1i( tl.in, 0 );
	glUniform1i( tl.atlas, 1 );
	glUniform2f( tl.maxUV, maxU, maxV );
	glUniform2f( tl.atlasSize, (float)font.aw, (float)font.ah );
	glUniform1f( tl.pxRange, font.pxRange );
	glUniform2f( tl.viewport, W, H );
	glUniform3f( tl.color, value[ P_TextColor ], value[ P_TextColor + 1 ], value[ P_TextColor + 2 ] );
	glUniform3f( tl.color2, value[ P_TextColor2 ], value[ P_TextColor2 + 1 ],
	             value[ P_TextColor2 + 2 ] );
	glUniform1i( tl.look, shaderLook );
	glUniform1f( tl.outline, outlinePx );
	glUniform1f( tl.glow, glowAmt );
	int layer = std::min( std::max( roundi( value[ P_TextLayer ] ), 0 ), 2 );
	glUniform1i( tl.mask, layer == 2 ? 1 : 0 );
	glUniform1i( tl.matte, std::min( std::max( roundi( value[ P_SubjectKey ] ), 0 ), 5 ) );
	glUniform1f( tl.thr, value[ P_KeyThreshold ] );
	glUniform1f( tl.soft, value[ P_KeySoftness ] );
	glUniform1f( tl.time, time );

	glBindVertexArray( textVao );
	glBindBuffer( GL_ARRAY_BUFFER, textVbo );
	glBufferData( GL_ARRAY_BUFFER, (GLsizeiptr)( verts.size() * sizeof( Vtx ) ), verts.data(),
	              GL_DYNAMIC_DRAW );
	glEnable( GL_BLEND );
	glBlendFunc( GL_ONE, GL_ONE_MINUS_SRC_ALPHA );
	glDrawArrays( GL_TRIANGLES, 0, (GLsizei)verts.size() );
	glBindVertexArray( 0 );
	glUseProgram( 0 );
	glActiveTexture( GL_TEXTURE0 );
}

void BigWordPlugin::composite( GLuint hostFbo, GLuint inputTex, float maxU, float maxV )
{
	glBindFramebuffer( GL_FRAMEBUFFER, hostFbo );
	glViewport( 0, 0, outW, outH );
	glDisable( GL_BLEND );

	glUseProgram( blitProg );
	glActiveTexture( GL_TEXTURE0 );
	glBindTexture( GL_TEXTURE_2D, inputTex );
	glUniform1i( pl.in, 0 );
	glUniform2f( pl.maxUV, maxU, maxV );
	glUniform1f( pl.alpha, 1.0f );
	glBindVertexArray( fullVao );
	glDrawArrays( GL_TRIANGLE_STRIP, 0, 4 );

	float mix = clamp01( value[ P_Mix ] );
	if( mix > 0.0f )
	{
		glActiveTexture( GL_TEXTURE0 );
		glBindTexture( GL_TEXTURE_2D, sceneTex );
		glUniform1f( pl.alpha, mix );
		glEnable( GL_BLEND );
		glBlendFunc( GL_ONE, GL_ONE_MINUS_SRC_ALPHA );
		glDrawArrays( GL_TRIANGLE_STRIP, 0, 4 );
	}
	glBindVertexArray( 0 );
	glUseProgram( 0 );
}

FFResult BigWordPlugin::ProcessOpenGL( ProcessOpenGLStruct* pgl )
{
	if( !glReady )
		return FF_SUCCESS;

	GLint vp[ 4 ] = { 0, 0, outW, outH };
	glGetIntegerv( GL_VIEWPORT, vp );
	int w = std::max( 1, (int)vp[ 2 ] );
	int h = std::max( 1, (int)vp[ 3 ] );
	bool needResize = ( w != outW || h != outH );
	outW = w;
	outH = h;
	if( needResize )
		ensureFbo( outW, outH );
	glDisable( GL_DEPTH_TEST );
	glDisable( GL_CULL_FACE );
	glDisable( GL_SCISSOR_TEST );

	GLuint inputTex = 0;
	float maxU = 1.0f, maxV = 1.0f;
	if( pgl && pgl->numInputTextures > 0 && pgl->inputTextures && pgl->inputTextures[ 0 ] )
	{
		FFGLTextureStruct* t = pgl->inputTextures[ 0 ];
		inputTex = t->Handle;
		if( t->HardwareWidth > 0 )
			maxU = (float)t->Width / (float)t->HardwareWidth;
		if( t->HardwareHeight > 0 )
			maxV = (float)t->Height / (float)t->HardwareHeight;
	}

	// Real time drives word changes/animation. Host SetTime is not used for
	// timing so a millisecond/loop-relative host clock cannot speed it up.
	double now = monoSeconds();
	double dt  = std::min( std::max( now - lastTime, 0.0 ), 0.1 );
	lastTime   = now;
	updateWords( now, dt );

	float beatSec = 60.0f / std::max( bpm, 1.0f );
	float animDur = std::min( 0.7f, std::max( 0.15f, beatSec ) );
	if( roundi( value[ P_Change ] ) == 4 )
		animDur = std::min( 0.7f, std::max( 0.15f, value[ P_WordTime ] ) );
	float animT = (float)( ( now - wordStart ) / std::max( (double)animDur, 0.05 ) );

	glBindFramebuffer( GL_FRAMEBUFFER, sceneFbo );
	glViewport( 0, 0, outW, outH );

	drawBackground( inputTex, maxU, maxV, wordSerial );
	int layer = std::min( std::max( roundi( value[ P_TextLayer ] ), 0 ), 2 );
	// 0 = Behind Subject, 1 = In Front, 2 = Inside Subject Only
	if( layer == 0 )
	{
		drawText( inputTex, maxU, maxV, (float)now, animT );
		drawSubject( inputTex, maxU, maxV, (float)now );
	}
	else
	{
		drawSubject( inputTex, maxU, maxV, (float)now );
		drawText( inputTex, maxU, maxV, (float)now, animT );
	}

	GLuint hostFbo = pgl ? pgl->HostFBO : 0;
	composite( hostFbo, inputTex, maxU, maxV );
	glBindTexture( GL_TEXTURE_2D, 0 );
	return FF_SUCCESS;
}

} // namespace

static CFFGLPluginInfo PluginInfo( PluginFactory< BigWordPlugin >, "HSBW", "HS W BigWord", 2, 1, 1,
                                   0, FF_EFFECT,
                                   "Giant beat-synced words over the input: 12 MSDF fonts, 9 layouts, "
                                   "8 looks, 8 animations, background and subject keying.",
                                   "HS W BigWord - original FFGL effect plugin." );

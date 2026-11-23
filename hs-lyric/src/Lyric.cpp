// HS W Lyric - FFGL 2.1 effect: music-video poster lyric cut.
// Behaviour, parameters, shaders and layout math reconstructed from
// 404 FX LyricCut 1.0.0 (UID X4LC) by reverse engineering.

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
double monoSeconds()
{
	using namespace std::chrono;
	return duration< double >( steady_clock::now().time_since_epoch() ).count();
}

const char* kLookNames[ 9 ] = { "Auto Cut", "Natural", "White Poster", "Black Silhouette",
	                            "Accent Silhouette", "Accent Rim", "Accent Offset", "Negative",
	                            "Tri-Tone" };
const char* kBgNames[ 6 ] = { "Auto Flash", "Accent Color", "Black", "White", "Custom Color",
	                          "Transparent" };
const char* kLayoutNames[ 5 ] = { "Auto Vary", "Fill Width", "Center", "Left", "Right" };
const char* kMotionNames[ 5 ] = { "Slide", "Pop", "Wipe", "Static", "Random" };
const char* kLayerNames[ 3 ] = { "Behind Performer", "In Front", "Alternate" };
const char* kChangeNames[ 4 ] = { "1 Beat", "2 Beats", "1 Bar", "2 Bars" };
const char* kSubjectNames[ 6 ] = { "Input Alpha (keyed)", "Bright Subject", "Dark Subject",
	                               "Green Screen", "Blue Screen", "Whole Picture" };

// Font option order in the original: display names come from fx::pack2FontName,
// file order from the embedded FontData table.
const char* kFontNames[ 8 ] = { "Archivo Black", "Inter Black", "Anton", "League Gothic",
	                            "Kanit Black Italic", "Barlow Black Italic",
	                            "Montserrat Black Italic", "Inter Bold" };
const char* kFontIds[ 8 ] = { "ArchivoBlack", "InterBlack", "Anton", "LeagueGothic",
	                          "KanitBlackItalic", "BarlowBlackItalic", "MontserratBlackItalic",
	                          "InterBold" };

// Auto Cut look cycle, indexed by (beat step & 15), from LyricCut::autoLook.
const int kAutoLook[ 16 ] = { 4, 1, 1, 7, 2, 1, 0, 0, 1, 5, 4, 1, 7, 3, 1, 6 };
// Auto Vary word layout cycle, indexed by (beat step % 6), from drawWord.
const int kAutoLayout[ 6 ] = { 3, 2, 3, 1, 4, 1 };
// Beat multipliers for Change Every 2 Beats / 1 Bar / 2 Bars.
const double kChangeBeats[ 4 ] = { 1.0, 2.0, 4.0, 8.0 };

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
	d.px = { CFFGLColor( 20, 4, 6, 255 ), CFFGLColor( 20, 4, 6, 255 ),
	         CFFGLColor( 20, 4, 6, 255 ), CFFGLColor( 20, 4, 6, 255 ) };
	return d;
}

ThumbData gThumbData = loadThumb();
CFFGLThumbnailInfo gThumbInfo( (FFUInt32)gThumbData.w, (FFUInt32)gThumbData.h, gThumbData.px );

int roundi( float v ) { return (int)std::lround( v ); }
float clamp01( float v ) { return std::min( std::max( v, 0.0f ), 1.0f ); }
float hashf( float x )
{
	float s = std::sin( x * 12.9898f ) * 43758.547f;
	return s - std::floor( s );
}
float easeOutCubic( float t )
{
	t = clamp01( t );
	float u = 1.0f - t;
	return 1.0f - u * u * u;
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
		char log[ 2048 ] = { 0 };
		glGetShaderInfoLog( s, sizeof( log ), nullptr, log );
		std::fprintf( stderr, "HS W Lyric: shader compile failed: %s\n", log );
		glDeleteShader( s );
		return 0;
	}
	return s;
}

std::string expand( const char* body, bool msdf )
{
	std::string out = body;
	size_t pos;
	while( ( pos = out.find( "//#include common" ) ) != std::string::npos )
		out.replace( pos, 17, ly::kCommon );
	if( msdf )
		while( ( pos = out.find( "//#include msdf" ) ) != std::string::npos )
			out.replace( pos, 15, ly::kMsdf );
	return out;
}

GLuint linkWithCommon( const char* vs, const char* body, bool msdf )
{
	std::string fsSrc = expand( body, msdf );
	GLuint v = compile( GL_VERTEX_SHADER, vs );
	GLuint f = compile( GL_FRAGMENT_SHADER, fsSrc.c_str() );
	if( !v || !f )
	{
		if( v ) glDeleteShader( v );
		if( f ) glDeleteShader( f );
		return 0;
	}
	GLuint p = glCreateProgram();
	glAttachShader( p, v );
	glAttachShader( p, f );
	glBindAttribLocation( p, 0, "aPosUV" );
	glBindAttribLocation( p, 1, "aA" );
	glBindAttribLocation( p, 2, "aB" );
	glBindFragDataLocation( p, 0, "fragColor" );
	glLinkProgram( p );
	glDeleteShader( v );
	glDeleteShader( f );
	GLint ok = 0;
	glGetProgramiv( p, GL_LINK_STATUS, &ok );
	if( !ok )
	{
		char log[ 2048 ] = { 0 };
		glGetProgramInfoLog( p, sizeof( log ), nullptr, log );
		std::fprintf( stderr, "HS W Lyric: link failed: %s\n", log );
		glDeleteProgram( p );
		return 0;
	}
	return p;
}

struct Vtx
{
	float x, y, u, v;
	float ax, ay, az, aw;
	float bx, by, bz, bw;
};

class LyricPlugin : public CFFGLPlugin
{
public:
	LyricPlugin() :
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
	void SetBeatInfo( float newBpm, float newBarPhase ) override;

private:
	enum Param : unsigned
	{
		P_Look = 0,
		P_Accent,       // 1,2,3
		P_PosterThr = 4,
		P_Detail,
		P_Rim,
		P_OffX,
		P_OffY,
		P_Background = 9,
		P_BgColor,      // 10,11,12
		P_FloorShadow = 13,
		P_ShadowLen,
		P_ShadowSlope,
		P_FloorY,
		P_AutoFloor,
		P_BeatFlash,
		P_Words = 19,
		P_ShowWords,
		P_Font,
		P_WordSize,
		P_WordWidth,
		P_WordY,
		P_WordX,
		P_WordLayout,
		P_WordMotion,
		P_WordGaps,
		P_WordLayer,
		P_WordColor,    // 30,31,32
		P_Change = 33,
		P_Next,
		P_SubjectKey = 35,
		P_KeyThreshold,
		P_KeySoftness,
		P_Mix,
		kParamCount
	};

	void registerParams();
	void parseWords();
	void drawWord( float W, float H, long step );
	void drawCols( GLuint inputTex, float maxU, float maxV );
	void drawFeet( float dt );
	void ensureTargets( int w, int h );

	float value[ kParamCount ];
	std::string wordsText;
	std::vector< std::u32string > words;
	bool nextReq     = false;
	double beatPos   = 0;   // host beat position, quarter notes
	double manual    = 0;   // Next presses, in steps
	float bpm        = 120.0f;
	float barPhase   = -1.0f; // last host bar phase (0..4), <0 = none yet
	float lastPhase  = -1.0f;
	bool phaseSeen   = false;
	int barCount     = 0;
	double lastTime  = 0;
	double stepAccum = 0;
	long lastStep    = -1;
	bool haveLast    = false;

	std::vector< ly::Font > fonts;

	GLuint bgProg = 0, personProg = 0, wordProg = 0, colsProg = 0, feetProg = 0;
	GLuint fullVao = 0, textVao = 0, textVbo = 0;
	GLuint colsFbo = 0, colsTex = 0;
	GLuint feetFbo[ 2 ] = { 0, 0 }, feetTex[ 2 ] = { 0, 0 };
	int feetIdx = 0;
	int outW = 0, outH = 0;
	bool glReady = false;

	struct BgLoc
	{
		GLint in, maxUV, bg, matte, thr, soft, shadow, shLen, shSlope, floorY, aspect, px, flash,
			flashCol, pass, feet, autoFloor;
	} bl{};
	struct PersonLoc
	{
		GLint in, maxUV, matte, thr, soft, look, accent, posterThr, detail, rim, offset, px, mix;
	} pl{};
	struct WordLoc
	{
		GLint atlas, viewport, atlasSize, pxRange, color, wipe;
	} wl{};

	char displayBuf[ 128 ];
};

// ------------------------------------------------------------------ params

void LyricPlugin::registerParams()
{
	auto option = [ & ]( unsigned index, const char* name, const char* const* names, int count,
	                     float def, const char* group ) {
		SetOptionParamInfo( index, name, count, def );
		for( int i = 0; i < count; ++i )
			SetParamElementInfo( index, i, names[ i ], (float)i );
		SetParamGroup( index, group );
		value[ index ] = def;
	};
	auto standard = [ & ]( unsigned index, const char* name, float def, float lo, float hi,
	                       const char* group ) {
		SetParamInfo( index, name, FF_TYPE_STANDARD, def );
		SetParamRange( index, lo, hi );
		SetParamGroup( index, group );
		value[ index ] = def;
	};
	auto colour = [ & ]( unsigned base, const char* name, float r, float g, float b,
	                     const char* group ) {
		const FFUInt32 type[ 3 ] = { FF_TYPE_RED, FF_TYPE_GREEN, FF_TYPE_BLUE };
		const char* suffix[ 3 ] = { "", "_green", "_blue" };
		const float comp[ 3 ]   = { r, g, b };
		for( int k = 0; k < 3; ++k )
		{
			char nm[ 64 ];
			std::snprintf( nm, sizeof( nm ), "%s%s", name, suffix[ k ] );
			SetParamInfo( base + k, nm, type[ k ], comp[ k ] );
			SetParamGroup( base + k, group );
			value[ base + k ] = comp[ k ];
		}
	};

	option( P_Look, "Look", kLookNames, 9, 0.0f, "Performer" );
	colour( P_Accent, "Accent Color", 0.97f, 0.04f, 0.04f, "Performer" );
	standard( P_PosterThr, "Poster Threshold", 0.30f, 0.0f, 1.0f, "Performer" );
	standard( P_Detail, "Poster Detail", 0.35f, 0.0f, 1.0f, "Performer" );
	standard( P_Rim, "Rim Width", 0.40f, 0.0f, 1.0f, "Performer" );
	standard( P_OffX, "Offset X", -0.012f, -0.08f, 0.08f, "Performer" );
	standard( P_OffY, "Offset Y", 0.0f, -0.08f, 0.08f, "Performer" );

	option( P_Background, "Background", kBgNames, 6, 0.0f, "Background" );
	colour( P_BgColor, "Background Color", 0.08f, 0.08f, 0.09f, "Background" );
	standard( P_FloorShadow, "Floor Shadow", 0.70f, 0.0f, 1.0f, "Background" );
	standard( P_ShadowLen, "Shadow Length", 0.50f, 0.0f, 1.0f, "Background" );
	standard( P_ShadowSlope, "Shadow Slope", 0.25f, 0.04f, 1.0f, "Background" );
	standard( P_FloorY, "Floor Y", 0.12f, 0.0f, 0.60f, "Background" );
	SetParamInfo( P_AutoFloor, "Auto Floor", FF_TYPE_BOOLEAN, true );
	SetParamGroup( P_AutoFloor, "Background" );
	value[ P_AutoFloor ] = 1.0f;
	standard( P_BeatFlash, "Beat Flash", 0.0f, 0.0f, 1.0f, "Background" );

	SetParamInfo( P_Words, "Words", FF_TYPE_TEXT, "TELL|ME|WHY|BABE|SAME" );
	SetParamGroup( P_Words, "Words" );
	wordsText = "TELL|ME|WHY|BABE|SAME";
	SetParamInfo( P_ShowWords, "Show Words", FF_TYPE_BOOLEAN, true );
	SetParamGroup( P_ShowWords, "Words" );
	value[ P_ShowWords ] = 1.0f;
	option( P_Font, "Font", kFontNames, 8, 6.0f, "Words" );
	standard( P_WordSize, "Word Size", 0.12f, 0.03f, 0.70f, "Words" );
	standard( P_WordWidth, "Word Width", 1.60f, 0.50f, 2.50f, "Words" );
	standard( P_WordY, "Word Y", 0.13f, -0.20f, 1.00f, "Words" );
	standard( P_WordX, "Word X", 0.0f, -0.50f, 0.50f, "Words" );
	option( P_WordLayout, "Word Layout", kLayoutNames, 5, 0.0f, "Words" );
	option( P_WordMotion, "Word Motion", kMotionNames, 5, 3.0f, "Words" );
	standard( P_WordGaps, "Word Gaps", 0.40f, 0.0f, 1.0f, "Words" );
	option( P_WordLayer, "Word Layer", kLayerNames, 3, 0.0f, "Words" );
	colour( P_WordColor, "Word Color", 1.0f, 1.0f, 1.0f, "Words" );

	option( P_Change, "Change Every", kChangeNames, 4, 0.0f, "Timing" );
	SetParamInfo( P_Next, "Next", FF_TYPE_EVENT, false );
	SetParamGroup( P_Next, "Timing" );

	option( P_SubjectKey, "Subject Key", kSubjectNames, 6, 0.0f, "Subject" );
	standard( P_KeyThreshold, "Key Threshold", 0.35f, 0.0f, 1.0f, "Subject" );
	standard( P_KeySoftness, "Key Softness", 0.08f, 0.0f, 0.5f, "Subject" );
	standard( P_Mix, "Mix", 1.0f, 0.0f, 1.0f, "Subject" );

	parseWords();
}

FFResult LyricPlugin::SetFloatParameter( unsigned int index, float v )
{
	if( index >= kParamCount )
		return FF_FAIL;
	if( index == P_Next )
	{
		if( v != 0.0f )
			nextReq = true;
		return FF_SUCCESS;
	}
	value[ index ] = v;
	return FF_SUCCESS;
}

float LyricPlugin::GetFloatParameter( unsigned int index )
{
	return index < kParamCount ? value[ index ] : 0.0f;
}

FFResult LyricPlugin::SetTextParameter( unsigned int index, const char* v )
{
	if( index == P_Words )
	{
		wordsText = v ? v : "";
		parseWords();
		return FF_SUCCESS;
	}
	return FF_FAIL;
}

char* LyricPlugin::GetTextParameter( unsigned int index )
{
	if( index == P_Words )
		return const_cast< char* >( wordsText.c_str() );
	return (char*)FF_FAIL;
}

char* LyricPlugin::GetParameterDisplay( unsigned int index )
{
	auto opt = [ & ]( const char* const* names, int count ) -> char* {
		int i = std::min( std::max( roundi( value[ index ] ), 0 ), count - 1 );
		std::snprintf( displayBuf, sizeof( displayBuf ), "%s", names[ i ] );
		return displayBuf;
	};
	switch( index )
	{
	case P_Look: return opt( kLookNames, 9 );
	case P_Background: return opt( kBgNames, 6 );
	case P_WordLayout: return opt( kLayoutNames, 5 );
	case P_WordMotion: return opt( kMotionNames, 5 );
	case P_WordLayer: return opt( kLayerNames, 3 );
	case P_Change: return opt( kChangeNames, 4 );
	case P_SubjectKey: return opt( kSubjectNames, 6 );
	case P_Font: return opt( kFontNames, 8 );
	case P_AutoFloor: return const_cast< char* >( value[ P_AutoFloor ] > 0.5f ? "On" : "Off" );
	case P_ShowWords: return const_cast< char* >( value[ P_ShowWords ] > 0.5f ? "On" : "Off" );
	default: break;
	}
	std::snprintf( displayBuf, sizeof( displayBuf ), "%.2f", value[ index ] );
	return displayBuf;
}

void LyricPlugin::SetBeatInfo( float newBpm, float newBarPhase )
{
	if( newBpm > 0.0f )
		bpm = std::min( std::max( newBpm, 20.0f ), 500.0f );
	barPhase = newBarPhase;
}

// Split on '|' or '/', trim spaces, uppercase, drop empties, cap at 256 words
// of 40 characters (LyricCut::parseWords).
void LyricPlugin::parseWords()
{
	words.clear();
	std::u32string cur;
	auto flush = [ & ]() {
		size_t a = 0, b = cur.size();
		while( a < b && cur[ a ] == U' ' ) ++a;
		while( b > a && cur[ b - 1 ] == U' ' ) --b;
		if( b > a )
		{
			std::u32string w = cur.substr( a, b - a );
			if( w.size() > 40 ) w.resize( 40 );
			words.push_back( std::move( w ) );
		}
		cur.clear();
	};

	// UTF-8 -> UTF-32
	const std::string& s = wordsText;
	for( size_t i = 0; i < s.size(); )
	{
		unsigned char c = (unsigned char)s[ i ];
		unsigned cp     = c;
		size_t n        = 1;
		if( c >= 0xF0 ) { cp = c & 0x07; n = 4; }
		else if( c >= 0xE0 ) { cp = c & 0x0F; n = 3; }
		else if( c >= 0xC0 ) { cp = c & 0x1F; n = 2; }
		for( size_t k = 1; k < n && i + k < s.size(); ++k )
			cp = ( cp << 6 ) | ( (unsigned char)s[ i + k ] & 0x3F );
		i += n;
		if( cp == '|' || cp == '/' || cp == '\n' )
			flush();
		else
			cur.push_back( (char32_t)cp );
	}
	flush();

	if( words.size() > 256 )
		words.resize( 256 );
}

// ------------------------------------------------------------------ GL setup

FFResult LyricPlugin::InitGL( const FFGLViewportStruct* vp )
{
	outW = std::max( 1, (int)vp->width );
	outH = std::max( 1, (int)vp->height );

	ly::loadFonts( fonts );

	bgProg     = linkWithCommon( ly::kFullVS, ly::kBgFS, false );
	personProg = linkWithCommon( ly::kFullVS, ly::kPersonFS, false );
	wordProg   = linkWithCommon( ly::kTextVS, ly::kWordFS, true );
	colsProg   = linkWithCommon( ly::kFullVS, ly::kColsFS, false );
	feetProg   = linkWithCommon( ly::kFullVS, ly::kFeetFS, false );
	if( !bgProg || !personProg || !wordProg || !colsProg || !feetProg )
		return FF_FAIL;

	{
		static const float quad[ 8 ] = { -1, -1, 1, -1, -1, 1, 1, 1 };
		glGenVertexArrays( 1, &fullVao );
		GLuint vbo;
		glGenBuffers( 1, &vbo );
		glBindVertexArray( fullVao );
		glBindBuffer( GL_ARRAY_BUFFER, vbo );
		glBufferData( GL_ARRAY_BUFFER, sizeof( quad ), quad, GL_STATIC_DRAW );
		glEnableVertexAttribArray( 0 );
		glVertexAttribPointer( 0, 2, GL_FLOAT, GL_FALSE, 8, nullptr );
		glBindVertexArray( 0 );
	}

	glGenVertexArrays( 1, &textVao );
	glGenBuffers( 1, &textVbo );
	glBindVertexArray( textVao );
	glBindBuffer( GL_ARRAY_BUFFER, textVbo );
	glEnableVertexAttribArray( 0 );
	glVertexAttribPointer( 0, 4, GL_FLOAT, GL_FALSE, sizeof( Vtx ), (void*)0 );
	glEnableVertexAttribArray( 1 );
	glVertexAttribPointer( 1, 4, GL_FLOAT, GL_FALSE, sizeof( Vtx ), (void*)( 4 * sizeof( float ) ) );
	glEnableVertexAttribArray( 2 );
	glVertexAttribPointer( 2, 4, GL_FLOAT, GL_FALSE, sizeof( Vtx ), (void*)( 8 * sizeof( float ) ) );
	glBindVertexArray( 0 );

	auto L = [ & ]( GLuint p, const char* n ) { return glGetUniformLocation( p, n ); };
	bl.in         = L( bgProg, "uIn" );
	bl.maxUV      = L( bgProg, "uMaxUV" );
	bl.bg         = L( bgProg, "uBg" );
	bl.matte      = L( bgProg, "uMatte" );
	bl.thr        = L( bgProg, "uThr" );
	bl.soft       = L( bgProg, "uSoft" );
	bl.shadow     = L( bgProg, "uShadow" );
	bl.shLen      = L( bgProg, "uShLen" );
	bl.shSlope    = L( bgProg, "uShSlope" );
	bl.floorY     = L( bgProg, "uFloorY" );
	bl.aspect     = L( bgProg, "uAspect" );
	bl.px         = L( bgProg, "uPx" );
	bl.flash      = L( bgProg, "uFlash" );
	bl.flashCol   = L( bgProg, "uFlashCol" );
	bl.pass       = L( bgProg, "uPass" );
	bl.feet       = L( bgProg, "uFeet" );
	bl.autoFloor  = L( bgProg, "uAutoFloor" );
	pl.in         = L( personProg, "uIn" );
	pl.maxUV      = L( personProg, "uMaxUV" );
	pl.matte      = L( personProg, "uMatte" );
	pl.thr        = L( personProg, "uThr" );
	pl.soft       = L( personProg, "uSoft" );
	pl.look       = L( personProg, "uLook" );
	pl.accent     = L( personProg, "uAccent" );
	pl.posterThr  = L( personProg, "uPosterThr" );
	pl.detail     = L( personProg, "uDetail" );
	pl.rim        = L( personProg, "uRim" );
	pl.offset     = L( personProg, "uOffset" );
	pl.px         = L( personProg, "uPx" );
	pl.mix        = L( personProg, "uMix" );
	wl.atlas      = L( wordProg, "uAtlas" );
	wl.viewport   = L( wordProg, "uViewport" );
	wl.atlasSize  = L( wordProg, "uAtlasSize" );
	wl.pxRange    = L( wordProg, "uPxRange" );
	wl.color      = L( wordProg, "uColor" );
	wl.wipe       = L( wordProg, "uWipe" );

	ensureTargets( outW, outH );
	glReady = true;
	return FF_SUCCESS;
}

FFResult LyricPlugin::DeInitGL()
{
	for( auto& f : fonts )
		if( f.tex )
			glDeleteTextures( 1, &f.tex );
	fonts.clear();
	if( bgProg ) glDeleteProgram( bgProg );
	if( personProg ) glDeleteProgram( personProg );
	if( wordProg ) glDeleteProgram( wordProg );
	if( colsProg ) glDeleteProgram( colsProg );
	if( feetProg ) glDeleteProgram( feetProg );
	if( fullVao ) glDeleteVertexArrays( 1, &fullVao );
	if( textVao ) glDeleteVertexArrays( 1, &textVao );
	if( textVbo ) glDeleteBuffers( 1, &textVbo );
	if( colsFbo ) glDeleteFramebuffers( 1, &colsFbo );
	if( colsTex ) glDeleteTextures( 1, &colsTex );
	for( int i = 0; i < 2; ++i )
	{
		if( feetFbo[ i ] ) glDeleteFramebuffers( 1, &feetFbo[ i ] );
		if( feetTex[ i ] ) glDeleteTextures( 1, &feetTex[ i ] );
		feetFbo[ i ] = feetTex[ i ] = 0;
	}
	bgProg = personProg = wordProg = colsProg = feetProg = 0;
	glReady = false;
	return FF_SUCCESS;
}

unsigned int LyricPlugin::Resize( const FFGLViewportStruct* vp )
{
	CFFGLPlugin::Resize( vp );
	outW = std::max( 1, (int)vp->width );
	outH = std::max( 1, (int)vp->height );
	return FF_SUCCESS;
}

static void makeTarget( GLuint& fbo, GLuint& tex, int w, int h, GLenum internal )
{
	if( !tex ) glGenTextures( 1, &tex );
	glBindTexture( GL_TEXTURE_2D, tex );
	glTexImage2D( GL_TEXTURE_2D, 0, (GLint)internal, w, h, 0, GL_RGBA, GL_FLOAT, nullptr );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE );
	if( !fbo ) glGenFramebuffers( 1, &fbo );
	glBindFramebuffer( GL_FRAMEBUFFER, fbo );
	glFramebufferTexture2D( GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0 );
	glBindFramebuffer( GL_FRAMEBUFFER, 0 );
	glBindTexture( GL_TEXTURE_2D, 0 );
}

void LyricPlugin::ensureTargets( int w, int h )
{
	(void)w;
	(void)h;
	makeTarget( colsFbo, colsTex, 96, 1, GL_RGBA32F );
	makeTarget( feetFbo[ 0 ], feetTex[ 0 ], 1, 1, GL_RGBA32F );
	makeTarget( feetFbo[ 1 ], feetTex[ 1 ], 1, 1, GL_RGBA32F );
}

// ------------------------------------------------------------------ feet / floor

void LyricPlugin::drawCols( GLuint inputTex, float maxU, float maxV )
{
	glBindFramebuffer( GL_FRAMEBUFFER, colsFbo );
	glViewport( 0, 0, 96, 1 );
	glDisable( GL_BLEND );
	glUseProgram( colsProg );
	glActiveTexture( GL_TEXTURE0 );
	glBindTexture( GL_TEXTURE_2D, inputTex );
	glUniform1i( glGetUniformLocation( colsProg, "uIn" ), 0 );
	glUniform2f( glGetUniformLocation( colsProg, "uMaxUV" ), maxU, maxV );
	glUniform1i( glGetUniformLocation( colsProg, "uMatte" ),
	             std::min( std::max( roundi( value[ P_SubjectKey ] ), 0 ), 5 ) );
	glUniform1f( glGetUniformLocation( colsProg, "uThr" ), value[ P_KeyThreshold ] );
	glUniform1f( glGetUniformLocation( colsProg, "uSoft" ), value[ P_KeySoftness ] );
	glBindVertexArray( fullVao );
	glDrawArrays( GL_TRIANGLE_STRIP, 0, 4 );
	glBindVertexArray( 0 );
	glUseProgram( 0 );
}

void LyricPlugin::drawFeet( float dt )
{
	int src = feetIdx, dst = 1 - feetIdx;
	glBindFramebuffer( GL_FRAMEBUFFER, feetFbo[ dst ] );
	glViewport( 0, 0, 1, 1 );
	glDisable( GL_BLEND );
	glUseProgram( feetProg );
	glActiveTexture( GL_TEXTURE0 );
	glBindTexture( GL_TEXTURE_2D, colsTex );
	glActiveTexture( GL_TEXTURE1 );
	glBindTexture( GL_TEXTURE_2D, feetTex[ src ] );
	glUniform1i( glGetUniformLocation( feetProg, "uCols" ), 0 );
	glUniform1i( glGetUniformLocation( feetProg, "uPrev" ), 1 );
	glUniform1f( glGetUniformLocation( feetProg, "uEase" ), 1.0f - std::exp( -dt * 8.0f ) );
	glBindVertexArray( fullVao );
	glDrawArrays( GL_TRIANGLE_STRIP, 0, 4 );
	glBindVertexArray( 0 );
	glUseProgram( 0 );
	glActiveTexture( GL_TEXTURE0 );
	feetIdx = dst;
}

// ------------------------------------------------------------------ words

void LyricPlugin::drawWord( float W, float H, long step )
{
	if( words.empty() || fonts.empty() )
		return;
	long n = (long)words.size();
	long idx = step % n;
	if( idx < 0 ) idx += n;
	const std::u32string& text = words[ (size_t)idx ];
	if( text.empty() )
		return;

	int fi = std::min( std::max( roundi( value[ P_Font ] ), 0 ), (int)fonts.size() - 1 );
	const ly::Font& font = fonts[ fi ];
	// Font field at +0x50 is the reference em divisor / cap height (x-height
	// proxy). Quads come out of layoutLine in em units, so everything below
	// multiplies by em exactly like LyricCut::drawWord.
	float fh = std::max( font.m4, 1e-3f );

	float size = value[ P_WordSize ];
	float em   = std::min( W, H ) * size / fh;

	std::vector< ly::Quad > quads;
	ly::layoutLine( font, text, quads, 0.0f, 0.0f, em, 0.0f );
	if( quads.empty() )
		return;

	float ix0, iy0, ix1, iy1;
	ly::inkBoundsInk( quads, font, ix0, iy0, ix1, iy1 );
	auto relayout = [ & ]() {
		quads.clear();
		ly::layoutLine( font, text, quads, 0.0f, 0.0f, em, 0.0f );
		ly::inkBoundsInk( quads, font, ix0, iy0, ix1, iy1 );
	};

	int layout   = std::min( std::max( roundi( value[ P_WordLayout ] ), 0 ), 4 );
	int motion   = std::min( std::max( roundi( value[ P_WordMotion ] ), 0 ), 4 );
	float ww     = value[ P_WordWidth ];
	float baseY  = H * value[ P_WordY ];
	float inkWEm = std::max( ix1 - ix0, 1e-3f ) / em;
	float inkY1Em = iy1 / em;

	// Auto Vary picks a layout per beat step; Random picks a motion per step.
	if( layout == 0 )
		layout = kAutoLayout[ (size_t)( step % 6 + 6 ) % 6 ];

	if( motion == 4 )
		motion = (int)( hashf( (float)step * 1.37f ) * 3.0f );
	if( motion < 0 ) motion = 0;
	if( motion > 2 ) motion = 3;

	if( layout == 1 ) // Fill Width
	{
		float emTry = ( W * 1.08f ) / std::max( ww * inkWEm, 1e-3f );
		emTry       = std::min( std::max( emTry, em ), em * 1.9f );
		if( fh * 1.03f < inkY1Em )
		{
			float emFit = ( H * 0.97f - baseY ) / std::max( inkY1Em, 1e-3f );
			emTry       = std::min( std::max( emFit, em ), emTry );
		}
		em = emTry;
		relayout();
	}

	float pxW  = ww * ( ix1 - ix0 );
	float posX = 0.0f;
	if( layout == 4 ) posX = W * 1.02f - pxW;        // Right
	else if( layout == 3 ) posX = W * -0.02f;        // Left
	else posX = ( W - pxW ) * 0.5f;                  // Center
	posX += W * value[ P_WordX ];

	// Motion: ease-out over 0.16 s of the current step.
	float t     = clamp01( (float)( stepAccum / 0.16 ) );
	float ease  = easeOutCubic( t );
	float sign  = ( step & 1 ) ? 1.0f : -1.0f;
	float scale = 1.0f, offX = 0.0f, wipe = 1e9f;
	if( motion == 0 ) // Slide in from alternating side
		offX = sign * ( 1.0f - ease ) * W * 0.45f;
	else if( motion == 1 ) // Pop
		scale = 1.25f - 0.25f * ease;
	else if( motion == 2 ) // Wipe
		wipe = ( posX + ease * pxW ) / std::max( W, 1e-3f );

	float cx = posX + pxW * 0.5f;
	float cy = baseY + fh * em * 0.5f;

	std::vector< Vtx > verts;
	verts.reserve( quads.size() * 6 * 6 );

	auto addLayer = [ & ]( float xoff, float alpha ) {
		for( const auto& q : quads )
		{
			float x0 = posX + ww * ( q.x0 - ix0 );
			float x1 = posX + ww * ( q.x1 - ix0 );
			float y0 = baseY + q.y0;
			float y1 = baseY + q.y1;
			auto tr = [ & ]( float x, float y ) {
				return std::pair< float, float >( cx + scale * ( x - cx ) + offX + xoff,
				                                 cy + scale * ( y - cy ) );
			};
			auto p00 = tr( x0, y0 );
			auto p10 = tr( x1, y0 );
			auto p11 = tr( x1, y1 );
			auto p01 = tr( x0, y1 );
			Vtx v;
			v.ax = 0; v.ay = 0; v.az = 0; v.aw = 0;
			v.bx = alpha; v.by = 0; v.bz = 0; v.bw = 0;
			auto emit = [ & ]( float x, float y, float u, float vv ) {
				v.x = x;
				v.y = y;
				v.u = u;
				v.v = vv;
				verts.push_back( v );
			};
			emit( p00.first, p00.second, q.u0, q.v0 );
			emit( p10.first, p10.second, q.u1, q.v0 );
			emit( p11.first, p11.second, q.u1, q.v1 );
			emit( p00.first, p00.second, q.u0, q.v0 );
			emit( p11.first, p11.second, q.u1, q.v1 );
			emit( p01.first, p01.second, q.u0, q.v1 );
		}
	};

	// Slide leaves a short trail of faded copies behind the word.
	if( motion == 0 && ease < 0.999f )
	{
		static const float kOff[ 5 ] = { 5.0f, 4.0f, 3.0f, 2.0f, 1.0f };
		static const float kAlp[ 5 ] = { 0.16f, 0.21f, 0.26f, 0.31f, 0.36f };
		float base                   = ( 1.0f - ease ) * W * -0.035f * sign;
		for( int i = 0; i < 5; ++i )
			addLayer( base * kOff[ i ], kAlp[ i ] );
	}
	addLayer( 0.0f, 1.0f );

	glUseProgram( wordProg );
	glActiveTexture( GL_TEXTURE0 );
	glBindTexture( GL_TEXTURE_2D, font.tex );
	glUniform1i( wl.atlas, 0 );
	glUniform2f( wl.viewport, W, H );
	glUniform2f( wl.atlasSize, (float)font.aw, (float)font.ah );
	glUniform1f( wl.pxRange, font.pxRange );
	glUniform3f( wl.color, value[ P_WordColor ], value[ P_WordColor + 1 ],
	             value[ P_WordColor + 2 ] );
	glUniform1f( wl.wipe, wipe );
	glBindVertexArray( textVao );
	glBindBuffer( GL_ARRAY_BUFFER, textVbo );
	glBufferData( GL_ARRAY_BUFFER, (GLsizeiptr)( verts.size() * sizeof( Vtx ) ), verts.data(),
	              GL_DYNAMIC_DRAW );
	glEnable( GL_BLEND );
	glBlendFunc( GL_ONE, GL_ONE_MINUS_SRC_ALPHA );
	glDrawArrays( GL_TRIANGLES, 0, (GLsizei)verts.size() );
	glBindVertexArray( 0 );
	glUseProgram( 0 );
}

// ------------------------------------------------------------------ render

FFResult LyricPlugin::ProcessOpenGL( ProcessOpenGLStruct* pgl )
{
	if( !glReady || !pgl )
		return FF_SUCCESS;

	GLint vp[ 4 ] = { 0, 0, outW, outH };
	glGetIntegerv( GL_VIEWPORT, vp );
	int w = std::max( 1, (int)vp[ 2 ] );
	int h = std::max( 1, (int)vp[ 3 ] );
	outW = w;
	outH = h;

	glDisable( GL_DEPTH_TEST );
	glDisable( GL_CULL_FACE );
	glDisable( GL_SCISSOR_TEST );

	GLuint inputTex = 0;
	float maxU = 1.0f, maxV = 1.0f;
	if( pgl->numInputTextures > 0 && pgl->inputTextures && pgl->inputTextures[ 0 ] )
	{
		FFGLTextureStruct* t = pgl->inputTextures[ 0 ];
		inputTex             = t->Handle;
		if( t->HardwareWidth > 0 ) maxU = (float)t->Width / (float)t->HardwareWidth;
		if( t->HardwareHeight > 0 ) maxV = (float)t->Height / (float)t->HardwareHeight;
	}

	// Wall clock drives the beat grid (the reference integrates real frame time
	// so words keep moving while the host transport is paused).
	double now = monoSeconds();
	if( !haveLast )
	{
		lastTime = now;
		haveLast = true;
	}
	float dt = (float)std::min( std::max( now - lastTime, 0.0 ), 0.1 );
	lastTime = now;

	// Beat clock, as FxPlugin does it: with a host bar phase the position is
	// phase*4 + bars*4 (increments when the phase wraps); otherwise the tempo
	// is integrated from real frame time.
	if( barPhase >= 0.0f )
	{
		if( phaseSeen && barPhase + 0.5f < lastPhase )
			++barCount;
		lastPhase = barPhase;
		phaseSeen = true;
		beatPos = (double)barPhase * 4.0 + (double)barCount * 4.0;
	}
	else
		beatPos += (double)dt * (double)bpm / 60.0;

	int change = std::min( std::max( roundi( value[ P_Change ] ), 0 ), 3 );
	double beats = kChangeBeats[ change ];
	if( nextReq )
	{
		manual += 1.0;
		nextReq = false;
	}
	long step = (long)( beatPos / beats + manual );
	if( step == lastStep )
		stepAccum += dt;
	else
	{
		lastStep  = step;
		stepAccum = 0;
	}

	// Auto Cut look cycle + background selection, exactly as the reference.
	int look = std::min( std::max( roundi( value[ P_Look ] ), 0 ), 8 );
	if( look == 0 )
		look = kAutoLook[ (size_t)( step & 15 ) ];
	else
		look -= 1;
	if( look < 0 ) look = 0;
	if( look > 7 ) look = 7;

	int bgOpt = std::min( std::max( roundi( value[ P_Background ] ), 0 ), 5 );
	float br = 0, bgc = 0, bb = 0, ba = 1;
	float ar = value[ P_Accent ], ag = value[ P_Accent + 1 ], ab = value[ P_Accent + 2 ];
	if( bgOpt == 0 ) // Auto Flash
	{
		bool accent = ( look == 0 || look == 2 || look == 6 ) ||
		              ( look == 1 && ( step % 3 ) != 0 );
		if( accent ) { br = ar; bgc = ag; bb = ab; }
		else { br = bgc = bb = 0.0f; }
	}
	else if( bgOpt == 1 ) // Accent Color: black when the performer is all accent
	{
		if( look == 3 ) { br = bgc = bb = 0.0f; }
		else { br = ar; bgc = ag; bb = ab; }
	}
	else if( bgOpt == 2 ) { br = bgc = bb = 0.0f; }
	else if( bgOpt == 3 ) { br = bgc = bb = 1.0f; }
	else if( bgOpt == 4 )
	{
		br  = value[ P_BgColor ];
		bgc = value[ P_BgColor + 1 ];
		bb  = value[ P_BgColor + 2 ];
	}
	else ba = 0.0f; // Transparent

	float flash   = std::exp( (float)( beatPos - std::floor( beatPos ) ) * -6.0f ) *
	                value[ P_BeatFlash ];
	float mix     = clamp01( value[ P_Mix ] );
	int matte     = std::min( std::max( roundi( value[ P_SubjectKey ] ), 0 ), 5 );
	int wordLayer = std::min( std::max( roundi( value[ P_WordLayer ] ), 0 ), 2 );
	bool showWord = value[ P_ShowWords ] > 0.5f && !words.empty() && mix > 0.001f;
	bool gap      = hashf( (float)step * 0.613f + 4.1f ) < value[ P_WordGaps ];
	bool wordFront = ( wordLayer == 1 ) || ( wordLayer == 2 && ( step & 1 ) );

	// Auto floor: per-column feet scan, then a temporally smoothed floor line.
	bool autoFloor = value[ P_AutoFloor ] > 0.5f && matte != 5;
	if( autoFloor )
	{
		drawCols( inputTex, maxU, maxV );
		drawFeet( dt );
	}

	GLuint hostFbo = pgl->HostFBO;
	glBindFramebuffer( GL_FRAMEBUFFER, hostFbo );
	glViewport( 0, 0, outW, outH );

	// Background pass (overwrites the host).
	glDisable( GL_BLEND );
	glUseProgram( bgProg );
	glActiveTexture( GL_TEXTURE0 );
	glBindTexture( GL_TEXTURE_2D, inputTex );
	glUniform1i( bl.in, 0 );
	glUniform2f( bl.maxUV, maxU, maxV );
	glUniform4f( bl.bg, br * ba, bgc * ba, bb * ba, ba );
	glUniform1i( bl.matte, matte );
	glUniform1f( bl.thr, value[ P_KeyThreshold ] );
	glUniform1f( bl.soft, value[ P_KeySoftness ] );
	glUniform1f( bl.shadow, value[ P_FloorShadow ] * mix );
	glUniform1f( bl.shLen, value[ P_ShadowLen ] * 2.2f + 0.3f );
	glUniform1f( bl.shSlope, value[ P_ShadowSlope ] );
	glUniform1f( bl.floorY, value[ P_FloorY ] );
	glUniform1f( bl.aspect, (float)w / (float)h );
	glUniform2f( bl.px, 1.0f / (float)w, 1.0f / (float)h );
	glUniform1f( bl.flash, flash );
	glUniform3f( bl.flashCol, 1.0f, 1.0f, 1.0f );
	glUniform1i( bl.pass, 0 );
	glActiveTexture( GL_TEXTURE3 );
	glBindTexture( GL_TEXTURE_2D, feetTex[ feetIdx ] );
	glUniform1i( bl.feet, 3 );
	glUniform1i( bl.autoFloor, autoFloor ? 1 : 0 );
	glBindVertexArray( fullVao );
	glDrawArrays( GL_TRIANGLE_STRIP, 0, 4 );
	glBindVertexArray( 0 );
	glActiveTexture( GL_TEXTURE0 );

	if( showWord && !gap && !wordFront )
		drawWord( (float)w, (float)h, step );

	// Floor shadow, blended over the words.
	if( value[ P_FloorShadow ] * mix > 0.001f )
	{
		glEnable( GL_BLEND );
		glBlendFunc( GL_ONE, GL_ONE_MINUS_SRC_ALPHA );
		glUseProgram( bgProg );
		glUniform1i( bl.pass, 1 );
		glActiveTexture( GL_TEXTURE0 );
		glBindTexture( GL_TEXTURE_2D, inputTex );
		glBindVertexArray( fullVao );
		glDrawArrays( GL_TRIANGLE_STRIP, 0, 4 );
		glBindVertexArray( 0 );
		glDisable( GL_BLEND );
	}

	// Performer.
	glEnable( GL_BLEND );
	glBlendFunc( GL_ONE, GL_ONE_MINUS_SRC_ALPHA );
	glUseProgram( personProg );
	glActiveTexture( GL_TEXTURE0 );
	glBindTexture( GL_TEXTURE_2D, inputTex );
	glUniform1i( pl.in, 0 );
	glUniform2f( pl.maxUV, maxU, maxV );
	glUniform1i( pl.matte, matte );
	glUniform1f( pl.thr, value[ P_KeyThreshold ] );
	glUniform1f( pl.soft, value[ P_KeySoftness ] );
	glUniform1i( pl.look, look );
	glUniform3f( pl.accent, ar, ag, ab );
	glUniform1f( pl.posterThr, value[ P_PosterThr ] );
	glUniform1f( pl.detail, value[ P_Detail ] );
	glUniform1f( pl.rim, value[ P_Rim ] );
	glUniform2f( pl.offset, value[ P_OffX ], value[ P_OffY ] );
	{
		float k = (float)h / 1080.0f;
		glUniform2f( pl.px, k / (float)w, k / (float)h );
	}
	glUniform1f( pl.mix, 1.0f );
	glBindVertexArray( fullVao );
	glDrawArrays( GL_TRIANGLE_STRIP, 0, 4 );
	glBindVertexArray( 0 );
	glDisable( GL_BLEND );

	if( showWord && !gap && wordFront )
		drawWord( (float)w, (float)h, step );

	// Mix: crossfade the original input back over the result.
	if( mix < 0.999f )
	{
		glEnable( GL_BLEND );
		glBlendColor( 0, 0, 0, 1.0f - mix );
		glBlendFunc( GL_CONSTANT_ALPHA, GL_ONE_MINUS_CONSTANT_ALPHA );
		glUseProgram( personProg );
		glUniform1i( pl.look, -1 );
		glBindVertexArray( fullVao );
		glDrawArrays( GL_TRIANGLE_STRIP, 0, 4 );
		glBindVertexArray( 0 );
		glBlendColor( 0, 0, 0, 0 );
		glBlendFunc( GL_ONE, GL_ZERO );
		glDisable( GL_BLEND );
	}

	glUseProgram( 0 );
	glBindTexture( GL_TEXTURE_2D, 0 );
	return FF_SUCCESS;
}

} // namespace

static CFFGLPluginInfo PluginInfo( PluginFactory< LyricPlugin >, "HSLY", "HS W Lyric", 2, 1, 1,
                                   0, FF_EFFECT,
                                   "Music-video poster lyric cut: 9 performer looks, accent/black "
                                   "background with beat flash, floor shadow, giant lyric words on "
                                   "the beat, 8 MSDF fonts.",
                                   "HS W Lyric - original FFGL effect plugin." );

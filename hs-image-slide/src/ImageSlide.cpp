// HS Image Slide - FFGL source plugin
// Original implementation. No code or assets copied from other plugins.
#include <FFGLSDK.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>

#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>

#include "Media.h"
#include "Shaders.h"
#include "ThumbnailPng.h"
#include "stb_image.h"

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
	P_File = 0,
	P_Prev,
	P_Next,
	P_Slide,
	P_First,
	P_Last,
	P_Order,
	P_Watch,
	P_Jump,
	P_Transition,
	P_Duration,
	P_Direction,
	P_Auto,
	P_Timing,
	P_Seconds,
	P_Beats,
	P_Loop,
	P_Layout,
	P_Fit,
	P_Zoom,
	P_PanX,
	P_PanY,
	P_Rotate,
	P_Margin,
	P_Spacing,
	P_Scroll,
	P_Motion,
	P_MotionAmt,
	P_Background,
	P_BgHue,
	P_BgSat,
	P_BgBri,
	P_BgAlpha,
	P_Shadow,
	P_Corners,
	P_Number,
	P_Quality,
	kParamCount
};

enum Transition
{
	T_Cut = 0,
	T_Fade,
	T_Slide,
	T_Push,
	T_Zoom,
	T_Wipe,
	T_Flip,
	T_Curl,
	T_Blur
};

enum LayoutType
{
	L_Single = 0,
	L_TwoUp,
	L_ScrollV,
	L_ScrollH
};

enum DirectionType
{
	D_Auto = 0,
	D_Left,
	D_Right,
	D_Up,
	D_Down
};

enum FitType
{
	F_Fit = 0,
	F_Fill,
	F_Stretch,
	F_FitWidth,
	F_FitHeight
};

enum BackgroundType
{
	B_Transparent = 0,
	B_Color,
	B_BlurFill
};

struct ThumbData
{
	int w = 2;
	int h = 2;
	std::vector< CFFGLColor > px;
};

ThumbData loadThumbPixels()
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

ThumbData gThumbData = loadThumbPixels();
CFFGLThumbnailInfo gThumbInfo( (FFUInt32)gThumbData.w, (FFUInt32)gThumbData.h, gThumbData.px );

struct Placed
{
	int page = -1;
	float cx = 0, cy = 0;
	float w = 0, h = 0;
	float rot = 0;
	float u0 = 0, v0 = 0, u1 = 1, v1 = 1;
};

struct TexEntry
{
	GLuint full  = 0;
	GLuint thumb = 0;
	GLuint bg    = 0;
	int fullW = 0, fullH = 0, bucket = 0;
	int thumbW = 0, thumbH = 0;
	size_t bytes = 0;
	double lastUse = 0;
};

struct TextEntry
{
	GLuint tex = 0;
	int w = 0, h = 0;
	std::string key;
};

GLuint compileShader( GLenum type, const char* src )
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
		std::fprintf( stderr, "HS Image Slide shader error: %s\n", log );
		glDeleteShader( s );
		return 0;
	}
	return s;
}

GLuint makeProgram( const char* vs, const char* fs )
{
	GLuint v = compileShader( GL_VERTEX_SHADER, vs );
	GLuint f = compileShader( GL_FRAGMENT_SHADER, fs );
	if( !v || !f )
	{
		if( v )
			glDeleteShader( v );
		if( f )
			glDeleteShader( f );
		return 0;
	}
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
		std::fprintf( stderr, "HS Image Slide link error: %s\n", log );
		glDeleteProgram( p );
		return 0;
	}
	return p;
}

void hsvToRgb( float h, float s, float v, float& r, float& g, float& b )
{
	h = h - std::floor( h );
	float i = std::floor( h * 6.0f );
	float f = h * 6.0f - i;
	float p = v * ( 1.0f - s );
	float q = v * ( 1.0f - f * s );
	float t = v * ( 1.0f - ( 1.0f - f ) * s );
	switch( (int)i % 6 )
	{
	case 0: r = v; g = t; b = p; break;
	case 1: r = q; g = v; b = p; break;
	case 2: r = p; g = v; b = t; break;
	case 3: r = p; g = q; b = v; break;
	case 4: r = t; g = p; b = v; break;
	default: r = v; g = p; b = q; break;
	}
}

int nextPow2( int v )
{
	int p = 128;
	while( p < v && p < 16384 )
		p <<= 1;
	return p;
}

std::vector< unsigned char > boxBlurRGBA( const unsigned char* src, int w, int h, int radius )
{
	std::vector< unsigned char > tmp( (size_t)w * h * 4 ), dst( (size_t)w * h * 4 );
	int div = radius * 2 + 1;
	for( int y = 0; y < h; ++y )
	{
		for( int x = 0; x < w; ++x )
		{
			int r = 0, g = 0, b = 0, a = 0;
			for( int k = -radius; k <= radius; ++k )
			{
				int xx = std::min( std::max( x + k, 0 ), w - 1 );
				const unsigned char* p = src + ( (size_t)y * w + xx ) * 4;
				r += p[ 0 ];
				g += p[ 1 ];
				b += p[ 2 ];
				a += p[ 3 ];
			}
			unsigned char* o = tmp.data() + ( (size_t)y * w + x ) * 4;
			o[ 0 ] = (unsigned char)( r / div );
			o[ 1 ] = (unsigned char)( g / div );
			o[ 2 ] = (unsigned char)( b / div );
			o[ 3 ] = (unsigned char)( a / div );
		}
	}
	for( int y = 0; y < h; ++y )
	{
		for( int x = 0; x < w; ++x )
		{
			int r = 0, g = 0, b = 0, a = 0;
			for( int k = -radius; k <= radius; ++k )
			{
				int yy = std::min( std::max( y + k, 0 ), h - 1 );
				const unsigned char* p = tmp.data() + ( (size_t)yy * w + x ) * 4;
				r += p[ 0 ];
				g += p[ 1 ];
				b += p[ 2 ];
				a += p[ 3 ];
			}
			unsigned char* o = dst.data() + ( (size_t)y * w + x ) * 4;
			o[ 0 ] = (unsigned char)( r / div );
			o[ 1 ] = (unsigned char)( g / div );
			o[ 2 ] = (unsigned char)( b / div );
			o[ 3 ] = (unsigned char)( a / div );
		}
	}
	return dst;
}

class SlidePlugin : public CFFGLPlugin
{
public:
	SlidePlugin() :
		CFFGLPlugin( false )
	{
		SetMinInputs( 0 );
		SetMaxInputs( 0 );
		SetTimeSupported( true );
		registerParams();
		for( unsigned i = 0; i < kParamCount; ++i )
			value[ i ] = 0.0f;
		applyDefaults();
	}

	~SlidePlugin() override
	{
		hs::Worker::get().release( media.get() );
	}

	FFResult InitGL( const FFGLViewportStruct* vp ) override;
	FFResult DeInitGL() override;
	FFResult ProcessOpenGL( ProcessOpenGLStruct* pgl ) override;
	FFResult SetFloatParameter( unsigned int index, float v ) override;
	float GetFloatParameter( unsigned int index ) override;
	FFResult SetTextParameter( unsigned int index, const char* text ) override;
	char* GetTextParameter( unsigned int index ) override;
	char* GetParameterDisplay( unsigned int index ) override;
	FFResult SetTime( double time ) override;
	void SetBeatInfo( float newBpm, float barPhase ) override;
	unsigned int Resize( const FFGLViewportStruct* vp ) override;

private:
	void registerParams();
	void applyDefaults();

	float value[ kParamCount ];
	std::string filePath;
	std::string pendingPath;
	bool openRequested = false;
	double hostTime    = 0.0;
	bool hasHostTime   = false;
	float bpm          = 120.0f;

	std::shared_ptr< hs::State > media = std::make_shared< hs::State >();
	int generation                     = 0;
	std::vector< hs::Item > items;
	std::unordered_map< std::string, int > indexById;
	bool isPdf      = false;
	bool loading    = false;
	bool loadedOnce = false;
	std::string docError;
	std::string docPath;
	std::string selectedPath;

	int slide        = 0;
	int prevSlide    = -1;
	bool inTrans     = false;
	double transStart = 0;
	double transDur   = 0;
	int transType     = T_Cut;
	int transDir      = 1;
	double slideStart = 0;
	double lastWatch  = 0;
	float scrollPos   = 0;
	double lastTick   = 0;
	bool orderDirty   = false;
	float shuffleSeed = 1.0f;

	std::unordered_map< std::string, TexEntry > tex;
	std::unordered_map< std::string, GLuint > pendingTex; // key -> 0
	std::deque< hs::DecodeResult > uploadQueue;
	size_t usedBytes = 0;

	GLuint progPage = 0, progRect = 0, progBg = 0, progText = 0;
	GLuint vao = 0, vbo = 0;
	bool glReady = false;
	int outW = 0, outH = 0;
	int viewportW = 0, viewportH = 0;

	TextEntry numText;

	// ---- helpers
	double now() const { return monoSeconds(); }
	int slideCount() const;
	void pagesOfSlide( int s, std::vector< int >& out ) const;
	bool slideHasTex( int s ) const;
	int pageCount() const { return (int)items.size(); }
	float slideDuration() const;
	float slideProgress( double t ) const;
	void pushSlideValue();
	void updateDisplayNames();
	void setSlideFromParam( float v );
	void goTo( int newSlide, bool animate, int forcedDir = 0 );
	int resolveDirection( int newSlide, int oldSlide ) const;
	void openPath( const std::string& path );
	void tick( double t );
	void pumpResults( double t );
	void applyScan( hs::ScanResult& r );
	void applyOrder( bool keepCurrent );
	void submitScan( bool watch );
	void requestForPlaced( const std::vector< Placed >& placed, bool prefetch );
	void buildPlacements( int slideIndex, std::vector< Placed >& out, float motionP, float offX,
	                      float offY, float scale, bool clipScroll ) const;
	float pagePosition( int index ) const;
	int nearestSlide() const;
	TexEntry* texFor( const std::string& id );
	GLuint bestTexture( TexEntry& e, int& tw, int& th );
	void upload( hs::DecodeResult&& r, double t );
	void evict( double t, const std::unordered_map< std::string, bool >& used );
	void deleteTextures();
	void deleteEntry( TexEntry& e );
	bool ensurePrograms();
	void drawQuad( GLuint prog, const float corners[ 4 ][ 4 ], const float uv[ 4 ][ 2 ] ) const;
	void drawPage( const Placed& p, TexEntry& e, float alpha, int wipeMode, float wdx, float wdy,
	               float wedge, float wsoft, float blur, bool curl, float curlT, int curlDir,
	               int curlAxis );
	void drawPageFlip( const Placed& p, TexEntry& e, float alpha, float angleDeg );
	void drawShadow( const Placed& p, float alpha );
	void drawBackground( double t );
	void drawSlideNumber();
	GLuint textTexture( TextEntry& entry, const std::string& text, float px, int& w, int& h );
	std::string slideLabel() const;
	std::string optionDisplay( unsigned index ) const;
	void setParamGroup( unsigned first, unsigned last, const char* group );

	char displayBuf[ 256 ];
	std::mutex displayMutex;
};

// ------------------------------------------------------------------ params

void SlidePlugin::setParamGroup( unsigned first, unsigned last, const char* group )
{
	for( unsigned i = first; i <= last; ++i )
		CFFGLPlugin::SetParamGroup( i, group );
}

void SlidePlugin::registerParams()
{
	SetFileParamInfo( P_File, "File", { "jpg", "jpeg", "png", "bmp", "gif", "tga", "psd" }, "" );
	SetParamInfo( P_Prev, "Prev Slide", FF_TYPE_EVENT, false );
	SetParamInfo( P_Next, "Next Slide", FF_TYPE_EVENT, false );
	SetParamInfo( P_Slide, "Slide", FF_TYPE_STANDARD, 0.0f );
	SetParamRange( P_Slide, 0.0f, 1.0f );
	SetParamInfo( P_First, "First Slide", FF_TYPE_EVENT, false );
	SetParamInfo( P_Last, "Last Slide", FF_TYPE_EVENT, false );
	SetOptionParamInfo( P_Order, "Order", 4, 0.0f );
	SetParamElementInfo( P_Order, 0, "Name", 0.0f );
	SetParamElementInfo( P_Order, 1, "Oldest First", 1.0f );
	SetParamElementInfo( P_Order, 2, "Newest First", 2.0f );
	SetParamElementInfo( P_Order, 3, "Shuffle", 3.0f );
	SetParamInfo( P_Watch, "Watch Folder", FF_TYPE_BOOLEAN, true );
	SetParamInfo( P_Jump, "Jump To New", FF_TYPE_BOOLEAN, false );

	SetOptionParamInfo( P_Transition, "Transition", 9, 1.0f );
	const char* trans[] = { "Cut", "Fade", "Slide", "Push", "Zoom", "Wipe", "Flip", "Page Curl", "Blur" };
	for( int i = 0; i < 9; ++i )
		SetParamElementInfo( P_Transition, i, trans[ i ], (float)i );
	SetParamInfo( P_Duration, "Duration", FF_TYPE_STANDARD, 0.8f );
	SetParamRange( P_Duration, 0.0f, 3.0f );
	SetOptionParamInfo( P_Direction, "Direction", 5, 0.0f );
	const char* dirs[] = { "Auto", "Left", "Right", "Up", "Down" };
	for( int i = 0; i < 5; ++i )
		SetParamElementInfo( P_Direction, i, dirs[ i ], (float)i );

	SetParamInfo( P_Auto, "Auto Play", FF_TYPE_BOOLEAN, false );
	SetOptionParamInfo( P_Timing, "Timing", 2, 0.0f );
	SetParamElementInfo( P_Timing, 0, "Seconds", 0.0f );
	SetParamElementInfo( P_Timing, 1, "Beats (BPM)", 1.0f );
	SetParamInfo( P_Seconds, "Seconds", FF_TYPE_STANDARD, 5.0f );
	SetParamRange( P_Seconds, 0.5f, 60.0f );
	SetOptionParamInfo( P_Beats, "Beats", 6, 3.0f );
	const float beatVals[] = { 1, 2, 4, 8, 16, 32 };
	for( int i = 0; i < 6; ++i )
	{
		char name[ 8 ];
		std::snprintf( name, sizeof( name ), "%d", (int)beatVals[ i ] );
		SetParamElementInfo( P_Beats, i, name, (float)i );
	}
	SetParamInfo( P_Loop, "Loop", FF_TYPE_BOOLEAN, true );

	SetOptionParamInfo( P_Layout, "Layout", 4, 0.0f );
	SetParamElementInfo( P_Layout, 0, "Single", 0.0f );
	SetParamElementInfo( P_Layout, 1, "Two Up", 1.0f );
	SetParamElementInfo( P_Layout, 2, "Scroll Vertical", 2.0f );
	SetParamElementInfo( P_Layout, 3, "Scroll Horizontal", 3.0f );
	SetOptionParamInfo( P_Fit, "Fit", 5, 0.0f );
	const char* fits[] = { "Fit", "Fill", "Stretch", "Fit Width", "Fit Height" };
	for( int i = 0; i < 5; ++i )
		SetParamElementInfo( P_Fit, i, fits[ i ], (float)i );
	SetParamInfo( P_Zoom, "Zoom", FF_TYPE_STANDARD, 1.0f );
	SetParamRange( P_Zoom, 1.0f, 8.0f );
	SetParamInfo( P_PanX, "Pan X", FF_TYPE_STANDARD, 0.0f );
	SetParamRange( P_PanX, -1.0f, 1.0f );
	SetParamInfo( P_PanY, "Pan Y", FF_TYPE_STANDARD, 0.0f );
	SetParamRange( P_PanY, -1.0f, 1.0f );
	SetOptionParamInfo( P_Rotate, "Rotate", 4, 0.0f );
	SetParamElementInfo( P_Rotate, 0, "0", 0.0f );
	SetParamElementInfo( P_Rotate, 1, "90", 1.0f );
	SetParamElementInfo( P_Rotate, 2, "180", 2.0f );
	SetParamElementInfo( P_Rotate, 3, "270", 3.0f );
	SetParamInfo( P_Margin, "Margin", FF_TYPE_STANDARD, 0.0f );
	SetParamRange( P_Margin, 0.0f, 0.4f );
	SetParamInfo( P_Spacing, "Spacing", FF_TYPE_STANDARD, 0.02f );
	SetParamRange( P_Spacing, 0.0f, 0.25f );
	SetParamInfo( P_Scroll, "Scroll Speed", FF_TYPE_STANDARD, 0.0f );
	SetParamRange( P_Scroll, -1.0f, 1.0f );
	SetOptionParamInfo( P_Motion, "Motion", 4, 0.0f );
	SetParamElementInfo( P_Motion, 0, "Off", 0.0f );
	SetParamElementInfo( P_Motion, 1, "Slow Zoom In", 1.0f );
	SetParamElementInfo( P_Motion, 2, "Slow Zoom Out", 2.0f );
	SetParamElementInfo( P_Motion, 3, "Ken Burns", 3.0f );
	SetParamInfo( P_MotionAmt, "Motion Amount", FF_TYPE_STANDARD, 0.5f );
	SetParamRange( P_MotionAmt, 0.0f, 1.0f );

	SetOptionParamInfo( P_Background, "Background", 3, 0.0f );
	SetParamElementInfo( P_Background, 0, "Transparent", 0.0f );
	SetParamElementInfo( P_Background, 1, "Color", 1.0f );
	SetParamElementInfo( P_Background, 2, "Blur Fill", 2.0f );
	SetParamInfo( P_BgHue, "BG Color", FF_TYPE_HUE, 0.0f );
	SetParamInfo( P_BgSat, "BG Color_Sat", FF_TYPE_SATURATION, 0.0f );
	SetParamInfo( P_BgBri, "BG Color_Bri", FF_TYPE_BRIGHTNESS, 0.0f );
	SetParamInfo( P_BgAlpha, "BG Color_Alpha", FF_TYPE_ALPHA, 1.0f );
	SetParamInfo( P_Shadow, "Shadow", FF_TYPE_STANDARD, 0.0f );
	SetParamRange( P_Shadow, 0.0f, 1.0f );
	SetParamInfo( P_Corners, "Corners", FF_TYPE_STANDARD, 0.0f );
	SetParamRange( P_Corners, 0.0f, 1.0f );
	SetParamInfo( P_Number, "Slide Number", FF_TYPE_BOOLEAN, false );
	SetOptionParamInfo( P_Quality, "Quality", 2, 0.0f );
	SetParamElementInfo( P_Quality, 0, "Sharp", 0.0f );
	SetParamElementInfo( P_Quality, 1, "Fast", 1.0f );

	setParamGroup( P_File, P_Jump, "Slides" );
	setParamGroup( P_Transition, P_Direction, "Transition" );
	setParamGroup( P_Auto, P_Loop, "Auto Play" );
	setParamGroup( P_Layout, P_MotionAmt, "Layout" );
	setParamGroup( P_Background, P_Quality, "Look" );
}

void SlidePlugin::applyDefaults()
{
	value[ P_Order ]      = 0.0f;
	value[ P_Watch ]      = 1.0f;
	value[ P_Jump ]       = 0.0f;
	value[ P_Transition ] = 1.0f;
	value[ P_Duration ]   = 0.8f;
	value[ P_Direction ]  = 0.0f;
	value[ P_Auto ]       = 0.0f;
	value[ P_Timing ]     = 0.0f;
	value[ P_Seconds ]    = 5.0f;
	value[ P_Beats ]      = 3.0f;
	value[ P_Loop ]       = 1.0f;
	value[ P_Layout ]     = 0.0f;
	value[ P_Fit ]        = 0.0f;
	value[ P_Zoom ]       = 1.0f;
	value[ P_PanX ]       = 0.0f;
	value[ P_PanY ]       = 0.0f;
	value[ P_Rotate ]     = 0.0f;
	value[ P_Margin ]     = 0.0f;
	value[ P_Spacing ]    = 0.02f;
	value[ P_Scroll ]     = 0.0f;
	value[ P_Motion ]     = 0.0f;
	value[ P_MotionAmt ]  = 0.5f;
	value[ P_Background ] = 0.0f;
	value[ P_BgHue ]      = 0.0f;
	value[ P_BgSat ]      = 0.0f;
	value[ P_BgBri ]      = 0.0f;
	value[ P_BgAlpha ]    = 1.0f;
	value[ P_Shadow ]     = 0.0f;
	value[ P_Corners ]    = 0.0f;
	value[ P_Number ]     = 0.0f;
	value[ P_Quality ]    = 0.0f;
}

// ------------------------------------------------------------------ GL

FFResult SlidePlugin::InitGL( const FFGLViewportStruct* vp )
{
	viewportW = (int)vp->width;
	viewportH = (int)vp->height;
	outW      = viewportW;
	outH      = viewportH;
	if( !ensurePrograms() )
		return FF_FAIL;

	glGenVertexArrays( 1, &vao );
	glGenBuffers( 1, &vbo );
	glBindVertexArray( vao );
	glBindBuffer( GL_ARRAY_BUFFER, vbo );
	const float corners[ 8 ] = { 0, 0, 1, 0, 0, 1, 1, 1 };
	glBufferData( GL_ARRAY_BUFFER, sizeof( corners ), corners, GL_STATIC_DRAW );
	glEnableVertexAttribArray( 0 );
	glVertexAttribPointer( 0, 2, GL_FLOAT, GL_FALSE, 0, nullptr );
	glBindVertexArray( 0 );
	glReady = true;
	lastTick = now();
	return FF_SUCCESS;
}

FFResult SlidePlugin::DeInitGL()
{
	deleteTextures();
	if( vao )
		glDeleteVertexArrays( 1, &vao );
	if( vbo )
		glDeleteBuffers( 1, &vbo );
	GLuint progs[] = { progPage, progRect, progBg, progText };
	for( auto p : progs )
		if( p )
			glDeleteProgram( p );
	progPage = progRect = progBg = progText = 0;
	vao = vbo = 0;
	glReady   = false;
	return FF_SUCCESS;
}

bool SlidePlugin::ensurePrograms()
{
	progPage = makeProgram( hs::kQuadVS, hs::kPageFS );
	progRect = makeProgram( hs::kQuadVS, hs::kRectFS );
	progBg   = makeProgram( hs::kQuadVS, hs::kBlurFillFS );
	progText = makeProgram( hs::kQuadVS, hs::kTextFS );
	return progPage && progRect && progBg && progText;
}

unsigned int SlidePlugin::Resize( const FFGLViewportStruct* vp )
{
	CFFGLPlugin::Resize( vp );
	viewportW = (int)vp->width;
	viewportH = (int)vp->height;
	return FF_SUCCESS;
}

// ------------------------------------------------------------------ params api

FFResult SlidePlugin::SetFloatParameter( unsigned int index, float v )
{
	if( index >= kParamCount )
		return FF_FAIL;

	if( index == P_Prev || index == P_Next || index == P_First || index == P_Last )
	{
		if( v != 0.0f )
		{
			int n = slideCount();
			if( n > 0 )
			{
				if( index == P_Next )
					goTo( value[ P_Loop ] > 0.5f ? ( slide + 1 ) % n : std::min( slide + 1, n - 1 ), true );
				else if( index == P_Prev )
					goTo( value[ P_Loop ] > 0.5f ? ( slide - 1 + n ) % n : std::max( slide - 1, 0 ), true );
				else if( index == P_First )
					goTo( 0, true );
				else
					goTo( n - 1, true );
			}
		}
		return FF_SUCCESS;
	}

	if( index == P_Slide )
	{
		setSlideFromParam( v );
		return FF_SUCCESS;
	}

	value[ index ] = v;
	if( index == P_Order )
		orderDirty = true;
	if( index == P_Layout )
	{
		int n = slideCount();
		slide = std::min( std::max( slide, 0 ), std::max( n - 1, 0 ) );
		prevSlide = -1;
		inTrans   = false;
		slideStart = now();
		scrollPos  = pagePosition( slide );
		pushSlideValue();
	}
	if( index == P_Seconds || index == P_Beats || index == P_Timing || index == P_Auto )
		slideStart = now();
	if( index == P_Watch && v > 0.5f && !docPath.empty() )
		submitScan( true );
	return FF_SUCCESS;
}

float SlidePlugin::GetFloatParameter( unsigned int index )
{
	if( index >= kParamCount )
		return 0.0f;
	return value[ index ];
}

FFResult SlidePlugin::SetTextParameter( unsigned int index, const char* text )
{
	if( index == P_File )
	{
		pendingPath   = text ? text : "";
		openRequested = true;
		return FF_SUCCESS;
	}
	return FF_FAIL;
}

char* SlidePlugin::GetTextParameter( unsigned int index )
{
	if( index == P_File )
		return const_cast< char* >( filePath.c_str() );
	return nullptr;
}

char* SlidePlugin::GetParameterDisplay( unsigned int index )
{
	std::lock_guard< std::mutex > lk( displayMutex );
	std::string out;
	switch( index )
	{
	case P_File: {
		if( !filePath.empty() )
		{
			auto slash = filePath.find_last_of( '/' );
			out        = slash == std::string::npos ? filePath : filePath.substr( slash + 1 );
		}
		std::snprintf( displayBuf, sizeof( displayBuf ), "%s", out.c_str() );
		return displayBuf;
	}
	case P_Slide:
		std::snprintf( displayBuf, sizeof( displayBuf ), "%s", slideLabel().c_str() );
		return displayBuf;
	case P_Duration:
		std::snprintf( displayBuf, sizeof( displayBuf ), "%.2f s", value[ P_Duration ] );
		return displayBuf;
	case P_Seconds:
		std::snprintf( displayBuf, sizeof( displayBuf ), "%.1f s", value[ P_Seconds ] );
		return displayBuf;
	case P_Zoom:
		std::snprintf( displayBuf, sizeof( displayBuf ), "%.2fx", value[ P_Zoom ] );
		return displayBuf;
	case P_Beats: {
		static const int beatOptions[] = { 1, 2, 4, 8, 16, 32 };
		int bi = (int)std::lround( value[ P_Beats ] );
		bi     = std::min( std::max( bi, 0 ), 5 );
		std::snprintf( displayBuf, sizeof( displayBuf ), "%d", beatOptions[ bi ] );
		return displayBuf;
	}
	case P_MotionAmt:
		std::snprintf( displayBuf, sizeof( displayBuf ), "%.2f", value[ P_MotionAmt ] );
		return displayBuf;
	default: break;
	}
	// option params -> element name
	switch( index )
	{
	case P_Order:
	case P_Transition:
	case P_Direction:
	case P_Timing:
	case P_Layout:
	case P_Fit:
	case P_Rotate:
	case P_Motion:
	case P_Background:
	case P_Quality: out = optionDisplay( index ); break;
	default: {
		if( value[ index ] == 0.0f || value[ index ] == 1.0f )
			std::snprintf( displayBuf, sizeof( displayBuf ), "%s", value[ index ] > 0.5f ? "On" : "Off" );
		else
			std::snprintf( displayBuf, sizeof( displayBuf ), "%.2f", value[ index ] );
		std::strncpy( displayBuf, displayBuf, sizeof( displayBuf ) - 1 );
		return displayBuf;
	}
	}
	std::snprintf( displayBuf, sizeof( displayBuf ), "%s", out.c_str() );
	return displayBuf;
}

std::string SlidePlugin::optionDisplay( unsigned index ) const
{
	auto pick = [ & ]( std::initializer_list< const char* > list ) -> std::string {
		int i = (int)std::lround( value[ index ] );
		if( i < 0 || i >= (int)list.size() )
			i = 0;
		return *( list.begin() + i );
	};
	switch( index )
	{
	case P_Order: return pick( { "Name", "Oldest First", "Newest First", "Shuffle" } );
	case P_Transition: return pick( { "Cut", "Fade", "Slide", "Push", "Zoom", "Wipe", "Flip", "Page Curl", "Blur" } );
	case P_Direction: return pick( { "Auto", "Left", "Right", "Up", "Down" } );
	case P_Timing: return pick( { "Seconds", "Beats (BPM)" } );
	case P_Layout: return pick( { "Single", "Two Up", "Scroll Vertical", "Scroll Horizontal" } );
	case P_Fit: return pick( { "Fit", "Fill", "Stretch", "Fit Width", "Fit Height" } );
	case P_Rotate: {
		static const char* r[] = { "0", "90", "180", "270" };
		int i = (int)std::lround( value[ index ] );
		return r[ std::min( std::max( i, 0 ), 3 ) ];
	}
	case P_Motion: return pick( { "Off", "Slow Zoom In", "Slow Zoom Out", "Ken Burns" } );
	case P_Background: return pick( { "Transparent", "Color", "Blur Fill" } );
	case P_Quality: return pick( { "Sharp", "Fast" } );
	default: return {};
	}
}

FFResult SlidePlugin::SetTime( double t )
{
	hostTime    = t;
	hasHostTime = true;
	return FF_SUCCESS;
}

void SlidePlugin::SetBeatInfo( float newBpm, float barPhase )
{
	if( newBpm > 0.0f )
		bpm = std::min( std::max( newBpm, 20.0f ), 500.0f );
}

// ------------------------------------------------------------------ document

int SlidePlugin::slideCount() const
{
	int n = pageCount();
	if( n <= 0 )
		return 0;
	if( (int)value[ P_Layout ] == L_TwoUp )
		return ( n + 1 ) / 2;
	return n;
}

void SlidePlugin::pagesOfSlide( int s, std::vector< int >& out ) const
{
	out.clear();
	int n = pageCount();
	if( n <= 0 || s < 0 )
		return;
	if( (int)value[ P_Layout ] == L_TwoUp )
	{
		int a = s * 2;
		if( a < n )
			out.push_back( a );
		if( a + 1 < n )
			out.push_back( a + 1 );
	}
	else if( s < n )
		out.push_back( s );
}

float SlidePlugin::slideDuration() const
{
	if( (int)value[ P_Timing ] == 0 )
		return std::max( 0.1f, value[ P_Seconds ] );
	static const float beatOptions[] = { 1, 2, 4, 8, 16, 32 };
	int bi = (int)std::lround( value[ P_Beats ] );
	bi     = std::min( std::max( bi, 0 ), 5 );
	float beats = beatOptions[ bi ];
	float b     = bpm > 1.0f ? bpm : 120.0f;
	return std::max( 0.1f, beats * 60.0f / b );
}

float SlidePlugin::slideProgress( double t ) const
{
	float d = slideDuration();
	if( d < 0.1f )
		d = 0.1f;
	float p = (float)( ( t - slideStart ) / d );
	if( value[ P_Auto ] < 0.5f )
	{
		// keep motion alive while stepping manually
		p = (float)( std::fmod( ( t - slideStart ) / 12.0, 1.0 ) );
	}
	return std::min( std::max( p, 0.0f ), 1.0f );
}

void SlidePlugin::updateDisplayNames()
{
	const char* noun = isPdf ? "Page" : "Slide";
	std::string suffix;
	if( !items.empty() )
		suffix = " " + slideLabel();
	SetParamDisplayName( P_Slide, std::string( noun ) + suffix, true );
	SetParamDisplayName( P_Prev, isPdf ? "Prev Page" : "Prev Slide", true );
	SetParamDisplayName( P_Next, isPdf ? "Next Page" : "Next Slide", true );
	SetParamDisplayName( P_First, isPdf ? "First Page" : "First Slide", true );
	SetParamDisplayName( P_Last, isPdf ? "Last Page" : "Last Slide", true );
}

void SlidePlugin::pushSlideValue()
{
	int n = slideCount();
	float v = n > 1 ? (float)slide / (float)( n - 1 ) : 0.0f;
	if( std::fabs( v - value[ P_Slide ] ) > 1e-6f )
	{
		value[ P_Slide ] = v;
		RaiseParamEvent( P_Slide, FF_EVENT_FLAG_VALUE );
	}
	updateDisplayNames();
}

void SlidePlugin::setSlideFromParam( float v )
{
	int n = slideCount();
	if( n <= 0 )
		return;
	int idx = (int)std::lround( v * ( n - 1 ) );
	idx     = std::min( std::max( idx, 0 ), n - 1 );
	value[ P_Slide ] = n > 1 ? (float)idx / (float)( n - 1 ) : 0.0f;
	if( idx != slide )
		goTo( idx, true );
}

int SlidePlugin::resolveDirection( int newSlide, int oldSlide ) const
{
	int d = (int)std::lround( value[ P_Direction ] );
	if( d != D_Auto )
		return d;
	bool vertical = (int)std::lround( value[ P_Layout ] ) == L_ScrollV;
	bool forward  = newSlide >= oldSlide;
	if( vertical )
		return forward ? D_Down : D_Up;
	return forward ? D_Right : D_Left;
}

void SlidePlugin::goTo( int newSlide, bool animate, int forcedDir )
{
	int n = slideCount();
	if( n <= 0 )
		return;
	newSlide = std::min( std::max( newSlide, 0 ), n - 1 );
	if( newSlide == slide && !inTrans )
	{
		pushSlideValue();
		return;
	}
	int old  = slide;
	slide    = newSlide;
	prevSlide = old;
	transType = (int)std::lround( value[ P_Transition ] );
	transDur  = value[ P_Duration ];
	transDir  = forcedDir ? forcedDir : resolveDirection( slide, old );
	transStart = now();
	slideStart = transStart;
	bool scroll = (int)std::lround( value[ P_Layout ] ) >= L_ScrollV;
	inTrans     = animate && !scroll && transType != T_Cut && transDur > 0.01f;
	if( !inTrans )
		prevSlide = -1;
	pushSlideValue();
	if( scroll )
		scrollPos = pagePosition( slide );
}

void SlidePlugin::openPath( const std::string& path )
{
	filePath  = path;
	items.clear();
	indexById.clear();
	isPdf      = false;
	loadedOnce = false;
	loading    = !path.empty();
	docError.clear();
	docPath      = path;
	selectedPath = path;
	slide        = 0;
	prevSlide = -1;
	inTrans   = false;
	scrollPos = 0;
	value[ P_Slide ] = 0.0f;
	updateDisplayNames();
	++generation;
	media->generation.store( generation );
	if( path.empty() )
	{
		loading = false;
		return;
	}
	submitScan( false );
	lastWatch = now();
}

void SlidePlugin::submitScan( bool watch )
{
	if( docPath.empty() )
		return;
	std::vector< std::string > exts = { "jpg", "jpeg", "png", "bmp", "gif", "tga", "psd" };
	// the worker reads the picked image and the rest of its folder
	hs::Worker::get().submitScan( media, generation, docPath, exts, watch );
}

void SlidePlugin::applyOrder( bool keepCurrent )
{
	if( items.empty() )
		return;
	std::string keepId;
	if( keepCurrent && slide >= 0 )
	{
		std::vector< int > pages;
		pagesOfSlide( slide, pages );
		if( !pages.empty() && pages[ 0 ] < (int)items.size() )
			keepId = items[ pages[ 0 ] ].id();
	}
	int order = (int)std::lround( value[ P_Order ] );
	if( order == 0 )
	{
		std::stable_sort( items.begin(), items.end(), []( const hs::Item& a, const hs::Item& b ) {
			std::string ka = hs::naturalSortKey( a.name );
			std::string kb = hs::naturalSortKey( b.name );
			if( ka != kb )
				return ka < kb;
			return a.path < b.path;
		} );
	}
	else if( order == 1 )
	{
		std::stable_sort( items.begin(), items.end(), []( const hs::Item& a, const hs::Item& b ) {
			if( a.mtime != b.mtime )
				return a.mtime < b.mtime;
			return a.path < b.path;
		} );
	}
	else if( order == 2 )
	{
		std::stable_sort( items.begin(), items.end(), []( const hs::Item& a, const hs::Item& b ) {
			if( a.mtime != b.mtime )
				return a.mtime > b.mtime;
			return a.path < b.path;
		} );
	}
	else
	{
		std::mt19937 rng( (unsigned)( shuffleSeed * 1000.0f ) ^ (unsigned)items.size() * 2654435761u );
		std::shuffle( items.begin(), items.end(), rng );
	}
	indexById.clear();
	for( int i = 0; i < (int)items.size(); ++i )
		indexById[ items[ i ].id() ] = i;
	if( keepCurrent && !keepId.empty() )
	{
		auto it = indexById.find( keepId );
		if( it != indexById.end() )
		{
			slide = (int)value[ P_Layout ] == L_TwoUp ? it->second / 2 : it->second;
			int n = slideCount();
			slide = std::min( std::max( slide, 0 ), std::max( n - 1, 0 ) );
		}
	}
	int n = slideCount();
	slide  = std::min( std::max( slide, 0 ), std::max( n - 1, 0 ) );
	pushSlideValue();
}

void SlidePlugin::applyScan( hs::ScanResult& r )
{
	if( r.generation != generation )
		return;
	if( !r.ok )
	{
		if( !r.watch )
		{
			items.clear();
			indexById.clear();
			loading    = false;
			loadedOnce = true;
			docError   = r.error;
		}
		return;
	}
	loading = false;
	if( !r.watch )
	{
		items     = std::move( r.items );
		isPdf     = !items.empty() && items[ 0 ].isPdf;
		loadedOnce = true;
		docError.clear();
		shuffleSeed = (float)( std::hash< std::string >()( docPath ) % 100000 ) / 7.0f + 0.37f;
		applyOrder( false );
		// start on the picture the user picked, not on the first file of the folder
		for( int i = 0; i < (int)items.size(); ++i )
		{
			if( items[ i ].path == selectedPath && items[ i ].page == 0 )
			{
				slide = (int)value[ P_Layout ] == L_TwoUp ? i / 2 : i;
				break;
			}
		}
		int ns = slideCount();
		slide  = std::min( std::max( slide, 0 ), std::max( ns - 1, 0 ) );
		pushSlideValue();
		scrollPos = pagePosition( slide );
		return;
	}
	// watch: merge new files without disturbing the existing order
	std::unordered_map< std::string, bool > have;
	for( auto& it : items )
		have[ it.id() ] = true;
	std::vector< hs::Item > fresh;
	for( auto& it : r.items )
		if( !have.count( it.id() ) )
			fresh.push_back( it );
	if( fresh.empty() )
		return;
	int order = (int)std::lround( value[ P_Order ] );
	double newest = -1e30;
	std::string newestId;
	for( auto& it : fresh )
	{
		if( it.mtime > newest )
		{
			newest   = it.mtime;
			newestId = it.id();
		}
	}
	for( auto& it : fresh )
		items.push_back( it );
	applyOrder( true );
	if( value[ P_Jump ] > 0.5f && !newestId.empty() )
	{
		auto it = indexById.find( newestId );
		if( it != indexById.end() )
		{
			int target = (int)value[ P_Layout ] == L_TwoUp ? it->second / 2 : it->second;
			goTo( target, true );
		}
	}
	(void)order;
}

// ------------------------------------------------------------------ timing

void SlidePlugin::tick( double t )
{
	if( openRequested )
	{
		openRequested = false;
		openPath( pendingPath );
	}

	hs::ScanResult sr;
	bool got = false;
	hs::DecodeResult dr;
	std::deque< hs::DecodeResult > incoming;
	{
		std::lock_guard< std::mutex > lk( media->m );
		if( !media->scans.empty() )
		{
			sr  = std::move( media->scans.front() );
			media->scans.pop_front();
			got = true;
		}
		while( !media->decoded.empty() )
		{
			incoming.push_back( std::move( media->decoded.front() ) );
			media->decoded.pop_front();
		}
	}
	if( got )
		applyScan( sr );
	for( auto& d : incoming )
		uploadQueue.push_back( std::move( d ) );

	if( orderDirty )
	{
		orderDirty = false;
		applyOrder( true );
	}

	if( inTrans && t - transStart >= transDur )
	{
		inTrans   = false;
		prevSlide = -1;
	}

	if( docError.empty() && !items.empty() )
	{
		if( value[ P_Auto ] > 0.5f && !inTrans )
		{
			float d = slideDuration();
			if( t - slideStart >= d )
			{
				int n = slideCount();
				if( slide + 1 < n )
					goTo( slide + 1, true );
				else if( value[ P_Loop ] > 0.5f )
					goTo( 0, true );
				else
					slideStart = t;
			}
		}
		if( value[ P_Watch ] > 0.5f && !loading && t - lastWatch > 2.0 )
		{
			lastWatch = t;
			submitScan( true );
		}
	}

	// scrolling
	int layout = (int)std::lround( value[ P_Layout ] );
	if( layout >= L_ScrollV && !items.empty() )
	{
		float speed = value[ P_Scroll ];
		bool vertical = layout == L_ScrollV;
		if( std::fabs( speed ) > 0.001f )
		{
			float len = vertical ? (float)outH : (float)outW;
			scrollPos += speed * len * (float)( t - lastTick );
			int near = nearestSlide();
			if( near != slide && near >= 0 )
			{
				slide = near;
				slideStart = t;
				pushSlideValue();
			}
		}
		else
		{
			float target = pagePosition( slide );
			float k      = 1.0f - std::exp( -(float)( t - lastTick ) * 9.0f );
			scrollPos += ( target - scrollPos ) * k;
		}
	}
	lastTick = t;
}

int SlidePlugin::nearestSlide() const
{
	if( items.empty() )
		return -1;
	int layout = (int)std::lround( value[ P_Layout ] );
	bool vertical = layout == L_ScrollV;
	float minDim = std::min( (float)outW, (float)outH );
	float m      = std::max( 0.0f, value[ P_Margin ] ) * minDim;
	float focus  = ( vertical ? std::max( 1.0f, (float)outW - 2.0f * m )
	                         : std::max( 1.0f, (float)outH - 2.0f * m ) ) *
	               std::max( 1.0f, value[ P_Zoom ] );
	float spacing = std::max( 0.0f, value[ P_Spacing ] ) * focus;
	float best = 1e30f;
	int bi    = 0;
	float acc = 0;
	for( int i = 0; i < (int)items.size(); ++i )
	{
		float aspect = items[ i ].aspect();
		if( aspect <= 0.0f )
			aspect = 1.0f;
		if( ( (int)std::lround( value[ P_Rotate ] ) * 90 ) % 180 == 90 )
			aspect = 1.0f / aspect;
		float size = vertical ? focus / std::max( aspect, 0.01f ) : focus * aspect;
		float c    = acc + size * 0.5f;
		float d    = std::fabs( c - scrollPos );
		if( d < best )
		{
			best = d;
			bi   = i;
		}
		acc += size + spacing;
	}
	return bi;
}

float SlidePlugin::pagePosition( int index ) const
{
	if( items.empty() )
		return 0;
	int layout = (int)std::lround( value[ P_Layout ] );
	if( layout < L_ScrollV )
		return 0;
	bool vertical = layout == L_ScrollV;
	index         = std::min( std::max( index, 0 ), (int)items.size() - 1 );
	float minDim = std::min( (float)outW, (float)outH );
	float m      = std::max( 0.0f, value[ P_Margin ] ) * minDim;
	float focus  = ( vertical ? std::max( 1.0f, (float)outW - 2.0f * m )
	                         : std::max( 1.0f, (float)outH - 2.0f * m ) ) *
	               std::max( 1.0f, value[ P_Zoom ] );
	float spacing = std::max( 0.0f, value[ P_Spacing ] ) * focus;
	float acc     = 0;
	for( int i = 0; i < index; ++i )
	{
		float aspect = items[ i ].aspect();
		if( aspect <= 0.0f )
			aspect = 1.0f;
		if( ( (int)std::lround( value[ P_Rotate ] ) * 90 ) % 180 == 90 )
			aspect = 1.0f / aspect;
		float size = vertical ? focus / std::max( aspect, 0.01f ) : focus * aspect;
		acc += size + spacing;
	}
	float aspect = items[ index ].aspect();
	if( aspect <= 0.0f )
		aspect = 1.0f;
	if( ( (int)std::lround( value[ P_Rotate ] ) * 90 ) % 180 == 90 )
		aspect = 1.0f / aspect;
	float size = vertical ? focus / std::max( aspect, 0.01f ) : focus * aspect;
	return acc + size * 0.5f;
}

// ------------------------------------------------------------------ layout

bool SlidePlugin::slideHasTex( int s ) const
{
	std::vector< int > pages;
	pagesOfSlide( s, pages );
	for( int p : pages )
	{
		if( p < 0 || p >= (int)items.size() )
			continue;
		auto it = tex.find( items[ p ].id() );
		if( it != tex.end() && ( it->second.full || it->second.thumb ) )
			return true;
	}
	return false;
}

void SlidePlugin::buildPlacements( int slideIndex, std::vector< Placed >& out, float motionP,
                                   float offX, float offY, float groupScale, bool clipScroll ) const
{
	out.clear();
	if( items.empty() )
		return;
	const int layout = (int)std::lround( value[ P_Layout ] );
	const float minDim   = std::min( (float)outW, (float)outH );
	const float marginPx = std::max( 0.0f, value[ P_Margin ] ) * minDim;
	const float availW   = std::max( 1.0f, (float)outW - 2.0f * marginPx );
	const float availH   = std::max( 1.0f, (float)outH - 2.0f * marginPx );
	const float rcx      = (float)outW * 0.5f;
	const float rcy      = (float)outH * 0.5f;
	const int rotateIdx  = (int)std::lround( value[ P_Rotate ] );
	const int rotateDeg  = rotateIdx * 90;
	const bool swapAspect = ( rotateDeg % 180 ) == 90;
	const float userZoom = std::max( 1.0f, value[ P_Zoom ] );

	if( layout == L_ScrollV || layout == L_ScrollH )
	{
		const bool vertical = layout == L_ScrollV;
		const float focus    = ( vertical ? availW : availH ) * userZoom;
		const float spacing  = std::max( 0.0f, value[ P_Spacing ] ) * focus;
		float acc            = 0.0f;
		for( int i = 0; i < (int)items.size(); ++i )
		{
			float aspect = items[ i ].aspect();
			if( aspect <= 0.0f )
				aspect = 1.0f;
			if( swapAspect )
				aspect = 1.0f / aspect;
			const float size   = vertical ? focus / std::max( aspect, 0.01f ) : focus * aspect;
			const float centre = acc + size * 0.5f;
			const float cx     = vertical ? rcx : rcx + centre - scrollPos;
			const float cy     = vertical ? rcy + centre - scrollPos : rcy;
			bool visible       = true;
			if( vertical )
				visible = ( cy + size * 0.5f > marginPx ) && ( cy - size * 0.5f < marginPx + availH );
			else
				visible = ( cx + size * 0.5f > marginPx ) && ( cx - size * 0.5f < marginPx + availW );
			if( visible || !clipScroll )
			{
				Placed p;
				p.page = i;
				p.cx   = cx;
				p.cy   = cy;
				p.w    = vertical ? focus : size;
				p.h    = vertical ? size : focus;
				p.rot  = (float)rotateDeg;
				p.u0   = 0;
				p.v0   = 0;
				p.u1   = 1;
				p.v1   = 1;
				out.push_back( p );
			}
			acc += size + spacing;
		}
		return;
	}

	// Single / Two Up: lay the pages out as one row, scale the whole row
	std::vector< int > pages;
	pagesOfSlide( slideIndex, pages );
	if( pages.empty() )
		return;

	std::vector< float > widths;
	float totalW = 0.0f;
	for( int page : pages )
	{
		float aspect = items[ page ].aspect();
		if( aspect <= 0.0f )
			aspect = 1.0f;
		if( swapAspect )
			aspect = 1.0f / aspect;
		widths.push_back( aspect );
		totalW += aspect;
	}
	const float spacingUnits = pages.size() > 1 ? std::max( 0.0f, value[ P_Spacing ] ) : 0.0f;
	totalW += spacingUnits * (float)( pages.size() - 1 );

	float sx = 1.0f, sy = 1.0f;
	switch( (int)std::lround( value[ P_Fit ] ) )
	{
	case F_Fill: {
		float s = std::max( availW / totalW, availH );
		sx = sy = s;
		break;
	}
	case F_Stretch:
		sx = availW / totalW;
		sy = availH;
		break;
	case F_FitWidth:
		sx = sy = availW / totalW;
		break;
	case F_FitHeight:
		sx = sy = availH;
		break;
	default: {
		float s = std::min( availW / totalW, availH );
		sx = sy = s;
		break;
	}
	}

	// Motion (disabled in scroll layouts, as in the reference player)
	float motionScale = 1.0f;
	float motionPanX  = 0.0f;
	float motionPanY  = 0.0f;
	int motion        = (int)std::lround( value[ P_Motion ] );
	if( motion > 0 )
	{
		float p    = std::min( std::max( motionP, 0.0f ), 1.0f );
		float ease = p * ( 2.0f - p );
		float amt  = value[ P_MotionAmt ];
		if( motion == 1 )
			motionScale += amt * 0.18f * ease;
		else if( motion == 2 )
			motionScale += amt * 0.18f * ( 1.0f - ease );
		else if( motion == 3 )
		{
			uint32_t h = (uint32_t)( slideIndex * 2654435761u ) ^ 0x9e3779b9u;
			float s1   = ( h & 1 ) ? 1.0f : -1.0f;
			float s2   = ( h & 2 ) ? 1.0f : -1.0f;
			motionScale += amt * 0.04f + amt * 0.18f * ease;
			motionPanX = s1 * amt * 0.05f * (float)outW * ( ease - 0.5f );
			motionPanY = s2 * amt * 0.05f * (float)outH * ( ease - 0.5f );
		}
	}

	sx *= userZoom * motionScale * std::max( groupScale, 0.001f );
	sy *= userZoom * motionScale * std::max( groupScale, 0.001f );

	const float scaledW = totalW * sx;
	const float scaledH = sy;
	float x0 = ( scaledW - availW ) * value[ P_PanX ] * 0.5f + rcx - scaledW * 0.5f + motionPanX;
	float y0 = ( scaledH - availH ) * value[ P_PanY ] * 0.5f + rcy - scaledH * 0.5f + motionPanY;

	float acc = 0.0f;
	for( size_t i = 0; i < pages.size(); ++i )
	{
		const float w  = widths[ i ] * sx;
		Placed p;
		p.page = pages[ i ];
		p.cx   = x0 + acc + w * 0.5f + offX;
		p.cy   = y0 + scaledH * 0.5f + offY;
		p.w    = w;
		p.h    = scaledH;
		p.rot  = (float)rotateDeg;
		p.u0   = 0;
		p.v0   = 0;
		p.u1   = 1;
		p.v1   = 1;
		out.push_back( p );
		acc += w + spacingUnits * sy;
	}
}

// ------------------------------------------------------------------ textures

TexEntry* SlidePlugin::texFor( const std::string& id )
{
	auto it = tex.find( id );
	return it == tex.end() ? nullptr : &it->second;
}

GLuint SlidePlugin::bestTexture( TexEntry& e, int& tw, int& th )
{
	if( e.full )
	{
		tw = e.fullW;
		th = e.fullH;
		return e.full;
	}
	if( e.thumb )
	{
		tw = e.thumbW;
		th = e.thumbH;
		return e.thumb;
	}
	return 0;
}

void SlidePlugin::upload( hs::DecodeResult&& r, double t )
{
	pendingTex.erase( r.id + "|f" + std::to_string( r.bucket ) );
	if( r.generation != generation || !r.ok )
		return;
	auto found = indexById.find( r.id );
	if( found == indexById.end() )
		return;
	TexEntry& e = tex[ r.id ];

	auto uploadRgba = [ & ]( std::vector< unsigned char >& pix, int w, int h ) -> GLuint {
		if( pix.empty() || w <= 0 || h <= 0 )
			return 0;
		GLuint nt = 0;
		glGenTextures( 1, &nt );
		glBindTexture( GL_TEXTURE_2D, nt );
		glPixelStorei( GL_UNPACK_ALIGNMENT, 1 );
		glTexImage2D( GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, r.bgra ? GL_BGRA : GL_RGBA,
		              GL_UNSIGNED_BYTE, pix.data() );
		glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR );
		glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR );
		glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE );
		glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE );
		return nt;
	};

	// preview first so something is on screen even when the full upload is deferred
	if( !r.thumbPixels.empty() && r.thumbW > 0 && r.thumbH > 0 )
	{
		GLuint tt = uploadRgba( r.thumbPixels, r.thumbW, r.thumbH );
		if( tt )
		{
			if( e.thumb )
				glDeleteTextures( 1, &e.thumb );
			e.thumb  = tt;
			e.thumbW = r.thumbW;
			e.thumbH = r.thumbH;
			if( e.bg )
				glDeleteTextures( 1, &e.bg );
			e.bg = 0;
			if( !r.bgPixels.empty() )
				e.bg = uploadRgba( r.bgPixels, r.bgW, r.bgH );
		}
	}
	if( r.pixels.empty() )
	{
		e.lastUse = t;
		return;
	}
	GLuint nt = uploadRgba( r.pixels, r.w, r.h );
	if( nt )
	{
		if( e.full )
		{
			glDeleteTextures( 1, &e.full );
			usedBytes -= (size_t)e.fullW * e.fullH * 4;
		}
		e.full   = nt;
		e.fullW  = r.w;
		e.fullH  = r.h;
		e.bucket = r.bucket;
		usedBytes += (size_t)r.w * r.h * 4;
	}
	e.lastUse = t;
}

void SlidePlugin::deleteEntry( TexEntry& e )
{
	GLuint ids[ 3 ] = { e.full, e.thumb, e.bg };
	for( auto id : ids )
		if( id )
			glDeleteTextures( 1, &id );
	if( usedBytes >= (size_t)e.fullW * e.fullH * 4 )
		usedBytes -= (size_t)e.fullW * e.fullH * 4;
	e = TexEntry{};
}

void SlidePlugin::deleteTextures()
{
	for( auto& kv : tex )
		deleteEntry( kv.second );
	tex.clear();
	usedBytes = 0;
	TextEntry* entries[] = { &numText };
	for( auto* e : entries )
	{
		if( e->tex )
			glDeleteTextures( 1, &e->tex );
		*e = TextEntry{};
	}
}

void SlidePlugin::evict( double t, const std::unordered_map< std::string, bool >& used )
{
	size_t budget = (size_t)outW * (size_t)outH * 4 * 6;
	budget        = std::max< size_t >( budget, 128u * 1024u * 1024u );
	budget        = std::min< size_t >( budget, 1200u * 1024u * 1024u );
	if( usedBytes <= budget )
		return;
	std::vector< std::pair< double, std::string > > order;
	order.reserve( tex.size() );
	for( auto& kv : tex )
		if( !used.count( kv.first ) )
			order.push_back( { kv.second.lastUse, kv.first } );
	std::sort( order.begin(), order.end() );
	for( auto& o : order )
	{
		if( usedBytes <= budget )
			break;
		auto it = tex.find( o.second );
		if( it != tex.end() )
		{
			deleteEntry( it->second );
			tex.erase( it );
		}
	}
	(void)t;
}

void SlidePlugin::requestForPlaced( const std::vector< Placed >& placed, bool prefetch )
{
	int cap = (int)std::lround( value[ P_Quality ] ) == 0 ? 8192 : 3072;
	int made = 0;
	for( auto& p : placed )
	{
		if( p.page < 0 || p.page >= (int)items.size() )
			continue;
		const hs::Item& it = items[ p.page ];
		std::string id     = it.id();
		TexEntry* e        = texFor( id );
		double t           = now();
		float bw = p.w, bh = p.h;
		if( (int)std::lround( p.rot ) % 180 == 90 )
			std::swap( bw, bh );
		float need = std::max( bw, bh );
		if( value[ P_Zoom ] > 1.0f )
			need *= std::min( value[ P_Zoom ], 2.5f ) * 0.75f;
		int want = nextPow2( (int)std::max( need, 128.0f ) );
		want     = std::min( want, cap );
		if( it.srcW > 0 && it.srcH > 0 )
			want = std::min( want, std::max( it.srcW, it.srcH ) );
		int have = e ? e->bucket : 0;
		if( !e || have < want )
		{
			std::string key = id + "|f" + std::to_string( want );
			if( pendingTex.count( key ) || made >= 12 )
				continue;
			if( prefetch && !e )
			{
				// still allow, the queue is serialised anyway
			}
			pendingTex[ key ] = 0;
			hs::Worker::get().submitDecode( media, generation, it, want, false );
			++made;
		}
		if( e )
			e->lastUse = t;
	}
}

// ------------------------------------------------------------------ drawing

void SlidePlugin::drawQuad( GLuint prog, const float corners[ 4 ][ 4 ], const float uv[ 4 ][ 2 ] ) const
{
	float p[ 16 ];
	for( int i = 0; i < 4; ++i )
	{
		float w = corners[ i ][ 2 ] > 0.0f ? corners[ i ][ 2 ] : 1.0f;
		p[ i * 4 + 0 ] = ( corners[ i ][ 0 ] * 2.0f / std::max( outW, 1 ) - 1.0f ) * w;
		p[ i * 4 + 1 ] = ( 1.0f - corners[ i ][ 1 ] * 2.0f / std::max( outH, 1 ) ) * w;
		p[ i * 4 + 2 ] = 0.0f;
		p[ i * 4 + 3 ] = w;
	}
	glUseProgram( prog );
	glUniform4fv( glGetUniformLocation( prog, "uP" ), 4, p );
	float u[ 8 ] = { uv[ 0 ][ 0 ], uv[ 0 ][ 1 ], uv[ 1 ][ 0 ], uv[ 1 ][ 1 ],
	                 uv[ 2 ][ 0 ], uv[ 2 ][ 1 ], uv[ 3 ][ 0 ], uv[ 3 ][ 1 ] };
	glUniform2fv( glGetUniformLocation( prog, "uUV" ), 4, u );
	glBindVertexArray( vao );
	glDrawArrays( GL_TRIANGLE_STRIP, 0, 4 );
	glBindVertexArray( 0 );
}

static void localCorners( const Placed& pl, float expand, float corners[ 4 ][ 4 ], float uv[ 4 ][ 2 ] )
{
	float hw = pl.w * 0.5f + expand;
	float hh = pl.h * 0.5f + expand;
	float u0 = pl.u0, u1 = pl.u1, v0 = pl.v0, v1 = pl.v1;
	int rot = ( (int)std::lround( pl.rot / 90.0f ) % 4 + 4 ) % 4;
	float ut[ 4 ], vt[ 4 ];
	switch( rot )
	{
	case 1: // 90 deg
		ut[ 0 ] = u0; vt[ 0 ] = v0;
		ut[ 1 ] = u0; vt[ 1 ] = v1;
		ut[ 2 ] = u1; vt[ 2 ] = v0;
		ut[ 3 ] = u1; vt[ 3 ] = v1;
		break;
	case 2: // 180 deg
		ut[ 0 ] = u1; vt[ 0 ] = v0;
		ut[ 1 ] = u0; vt[ 1 ] = v0;
		ut[ 2 ] = u1; vt[ 2 ] = v1;
		ut[ 3 ] = u0; vt[ 3 ] = v1;
		break;
	case 3: // 270 deg
		ut[ 0 ] = u1; vt[ 0 ] = v1;
		ut[ 1 ] = u1; vt[ 1 ] = v0;
		ut[ 2 ] = u0; vt[ 2 ] = v1;
		ut[ 3 ] = u0; vt[ 3 ] = v0;
		break;
	default:
		ut[ 0 ] = u0; vt[ 0 ] = v1;
		ut[ 1 ] = u1; vt[ 1 ] = v1;
		ut[ 2 ] = u0; vt[ 2 ] = v0;
		ut[ 3 ] = u1; vt[ 3 ] = v0;
		break;
	}
	corners[ 0 ][ 0 ] = pl.cx - hw; corners[ 0 ][ 1 ] = pl.cy - hh;
	corners[ 1 ][ 0 ] = pl.cx + hw; corners[ 1 ][ 1 ] = pl.cy - hh;
	corners[ 2 ][ 0 ] = pl.cx - hw; corners[ 2 ][ 1 ] = pl.cy + hh;
	corners[ 3 ][ 0 ] = pl.cx + hw; corners[ 3 ][ 1 ] = pl.cy + hh;
	for( int i = 0; i < 4; ++i )
	{
		corners[ i ][ 2 ] = 1.0f;
		uv[ i ][ 0 ]      = ut[ i ];
		uv[ i ][ 1 ]      = vt[ i ];
	}
}

void SlidePlugin::drawPage( const Placed& pl, TexEntry& e, float alpha, int wipeMode, float wdx, float wdy,
                            float wedge, float wsoft, float blur, bool curl, float curlT, int curlDir,
                            int curlAxis )
{
	int tw = 0, th = 0;
	GLuint t = bestTexture( e, tw, th );
	if( !t || alpha <= 0.0f )
		return;
	glUseProgram( progPage );
	glActiveTexture( GL_TEXTURE0 );
	glBindTexture( GL_TEXTURE_2D, t );
	glUniform1i( glGetUniformLocation( progPage, "uTex" ), 0 );
	glUniform2f( glGetUniformLocation( progPage, "uSize" ), pl.w, pl.h );
	float radius = value[ P_Corners ] * 0.5f * std::min( pl.w, pl.h );
	glUniform1f( glGetUniformLocation( progPage, "uRadius" ), radius );
	glUniform1f( glGetUniformLocation( progPage, "uAlpha" ), alpha );
	glUniform1f( glGetUniformLocation( progPage, "uBlur" ), blur );
	glUniform1i( glGetUniformLocation( progPage, "uMode" ), wipeMode );
	glUniform4f( glGetUniformLocation( progPage, "uWipe" ), wdx, wdy, wedge, wsoft );
	glUniform2f( glGetUniformLocation( progPage, "uOut" ), (float)outW, (float)outH );
	int useCurl = curl ? 1 : 0;
	glUniform1i( glGetUniformLocation( progPage, "uCurl" ), useCurl );
	float bx = pl.cx - pl.w * 0.5f, by = pl.cy - pl.h * 0.5f;
	glUniform4f( glGetUniformLocation( progPage, "uCurlBox" ), bx, by, pl.w, pl.h );
	float span = curlAxis == 0 ? pl.w : pl.h;
	float r    = std::max( 2.0f, std::min( pl.w, pl.h ) * 0.06f );
	float F    = span * ( 1.0f - curlT );
	glUniform4f( glGetUniformLocation( progPage, "uCurlP" ), F, r, (float)curlDir, 0.0f );
	glUniform1i( glGetUniformLocation( progPage, "uAxis" ), curlAxis );
	glUniform1i( glGetUniformLocation( progPage, "uDir" ), curlDir );
	float corners[ 4 ][ 4 ], uv[ 4 ][ 2 ];
	localCorners( pl, 0.0f, corners, uv );
	drawQuad( progPage, corners, uv );
	glBindTexture( GL_TEXTURE_2D, 0 );
}

void SlidePlugin::drawPageFlip( const Placed& pl, TexEntry& e, float alpha, float angleDeg )
{
	int tw = 0, th = 0;
	GLuint t = bestTexture( e, tw, th );
	if( !t || alpha <= 0.0f )
		return;
	glUseProgram( progPage );
	glActiveTexture( GL_TEXTURE0 );
	glBindTexture( GL_TEXTURE_2D, t );
	glUniform1i( glGetUniformLocation( progPage, "uTex" ), 0 );
	glUniform2f( glGetUniformLocation( progPage, "uSize" ), pl.w, pl.h );
	glUniform1f( glGetUniformLocation( progPage, "uRadius" ),
	             value[ P_Corners ] * 0.5f * std::min( pl.w, pl.h ) );
	glUniform1f( glGetUniformLocation( progPage, "uAlpha" ), alpha );
	glUniform1f( glGetUniformLocation( progPage, "uBlur" ), 0.0f );
	glUniform1i( glGetUniformLocation( progPage, "uMode" ), 0 );
	glUniform4f( glGetUniformLocation( progPage, "uWipe" ), 0, 0, 0, 0 );
	glUniform2f( glGetUniformLocation( progPage, "uOut" ), (float)outW, (float)outH );
	glUniform1i( glGetUniformLocation( progPage, "uCurl" ), 0 );
	glUniform4f( glGetUniformLocation( progPage, "uCurlBox" ), 0, 0, 1, 1 );
	glUniform4f( glGetUniformLocation( progPage, "uCurlP" ), 0, 1, 1, 0 );
	glUniform1i( glGetUniformLocation( progPage, "uAxis" ), 0 );
	glUniform1i( glGetUniformLocation( progPage, "uDir" ), 1 );

	float corners[ 4 ][ 4 ], uv[ 4 ][ 2 ];
	localCorners( pl, 0.0f, corners, uv );
	float a = angleDeg * 3.14159265f / 180.0f;
	float c = std::cos( a ), s = std::sin( a );
	float d = 2.2f * std::max( pl.w, pl.h );
	for( int i = 0; i < 4; ++i )
	{
		float x = corners[ i ][ 0 ] - pl.cx;
		float y = corners[ i ][ 1 ] - pl.cy;
		float xr = x * c;
		float z  = x * s;
		float w  = std::max( 0.05f, 1.0f + z / d );
		corners[ i ][ 0 ] = pl.cx + xr;
		corners[ i ][ 1 ] = pl.cy + y;
		corners[ i ][ 2 ] = w;
	}
	drawQuad( progPage, corners, uv );
	glBindTexture( GL_TEXTURE_2D, 0 );
}

void SlidePlugin::drawShadow( const Placed& pl, float alpha )
{
	float soft = std::max( 4.0f, std::min( pl.w, pl.h ) * 0.03f );
	Placed s   = pl;
	s.cy += std::min( outH, outW ) * 0.012f;
	float corners[ 4 ][ 4 ], uv[ 4 ][ 2 ];
	localCorners( s, soft * 1.6f, corners, uv );
	glUseProgram( progRect );
	glUniform4f( glGetUniformLocation( progRect, "uColor" ), 0.0f, 0.0f, 0.0f, alpha );
	glUniform2f( glGetUniformLocation( progRect, "uSize" ), s.w + soft * 3.2f, s.h + soft * 3.2f );
	glUniform1f( glGetUniformLocation( progRect, "uRadius" ),
	             value[ P_Corners ] * 0.5f * std::min( s.w, s.h ) + soft );
	glUniform1f( glGetUniformLocation( progRect, "uSoft" ), soft );
	drawQuad( progRect, corners, uv );
}

void SlidePlugin::drawBackground( double t )
{
	int bg = (int)std::lround( value[ P_Background ] );
	if( bg == B_Transparent )
	{
		glClearColor( 0, 0, 0, 0 );
		glClear( GL_COLOR_BUFFER_BIT );
		return;
	}
	float r = 0, g = 0, b = 0;
	hsvToRgb( value[ P_BgHue ], value[ P_BgSat ], value[ P_BgBri ], r, g, b );
	float a = value[ P_BgAlpha ];
	glClearColor( r * a, g * a, b * a, a );
	glClear( GL_COLOR_BUFFER_BIT );
	if( bg != B_BlurFill || items.empty() )
		return;

	GLuint texid = 0;
	int aspectPage = slide;
	auto pickBg = [ & ]( int s ) {
		std::vector< int > pages;
		pagesOfSlide( s, pages );
		for( int p : pages )
		{
			if( p < 0 || p >= (int)items.size() )
				continue;
			auto it = tex.find( items[ p ].id() );
			if( it != tex.end() && ( it->second.bg || it->second.thumb ) )
			{
				texid      = it->second.bg ? it->second.bg : it->second.thumb;
				aspectPage = p;
				return true;
			}
		}
		return false;
	};
	if( !pickBg( slide ) && prevSlide >= 0 )
		pickBg( prevSlide );
	if( !texid )
		return;
	float txA = items[ aspectPage ].aspect();
	float outA = (float)outW / std::max( outH, 1 );
	float u0 = 0, v0 = 0, u1 = 1, v1 = 1;
	if( txA > outA )
	{
		float f = outA / txA;
		u0      = ( 1.0f - f ) * 0.5f;
		u1      = 1.0f - u0;
	}
	else
	{
		float f = txA / outA;
		v0      = ( 1.0f - f ) * 0.5f;
		v1      = 1.0f - v0;
	}
	float corners[ 4 ][ 4 ] = { { 0, 0, 1, 0 }, { (float)outW, 0, 1, 0 }, { 0, (float)outH, 1, 0 },
		                        { (float)outW, (float)outH, 1, 0 } };
	float uv[ 4 ][ 2 ] = { { u0, v1 }, { u1, v1 }, { u0, v0 }, { u1, v0 } };
	glUseProgram( progBg );
	glActiveTexture( GL_TEXTURE0 );
	glBindTexture( GL_TEXTURE_2D, texid );
	glUniform1i( glGetUniformLocation( progBg, "uTex" ), 0 );
	glUniform1f( glGetUniformLocation( progBg, "uDim" ), 0.38f );
	drawQuad( progBg, corners, uv );
	glBindTexture( GL_TEXTURE_2D, 0 );
}

std::string SlidePlugin::slideLabel() const
{
	int n = pageCount();
	if( n <= 0 )
	{
		if( !docError.empty() )
			return "No images";
		return "No images";
	}
	std::vector< int > pages;
	pagesOfSlide( slide, pages );
	char buf[ 64 ];
	if( pages.size() == 2 )
		std::snprintf( buf, sizeof( buf ), "%d-%d / %d", pages[ 0 ] + 1, pages[ 1 ] + 1, n );
	else if( !pages.empty() )
		std::snprintf( buf, sizeof( buf ), "%d / %d", pages[ 0 ] + 1, n );
	else
		std::snprintf( buf, sizeof( buf ), "0 / %d", n );
	return buf;
}

GLuint SlidePlugin::textTexture( TextEntry& entry, const std::string& text, float px, int& w, int& h )
{
	char key[ 256 ];
	std::snprintf( key, sizeof( key ), "%.1f|%s", px, text.c_str() );
	if( entry.tex && entry.key == key )
	{
		w = entry.w;
		h = entry.h;
		return entry.tex;
	}

	std::vector< std::string > lines;
	size_t start = 0;
	while( start <= text.size() )
	{
		size_t nl = text.find( '\n', start );
		lines.push_back( text.substr( start, nl == std::string::npos ? std::string::npos : nl - start ) );
		if( nl == std::string::npos )
			break;
		start = nl + 1;
	}
	CTFontRef font = CTFontCreateWithName( CFSTR( "Helvetica Neue" ), px, nullptr );
	if( !font )
		return 0;
	CGColorRef white = CGColorCreateGenericRGB( 1, 1, 1, 1 );
	CFStringRef keys[ 2 ] = { kCTFontAttributeName, kCTForegroundColorAttributeName };
	CFTypeRef vals[ 2 ]   = { font, white };
	CFDictionaryRef attrs = CFDictionaryCreate( kCFAllocatorDefault, (const void**)keys, (const void**)vals, 2,
	                                            &kCFTypeDictionaryKeyCallBacks,
	                                            &kCFTypeDictionaryValueCallBacks );
	std::vector< CTLineRef > ctlines;
	float maxW = 1, lineH = px * 1.25f, totalH = 0;
	for( auto& l : lines )
	{
		CFStringRef s = CFStringCreateWithCString( kCFAllocatorDefault, l.c_str(), kCFStringEncodingUTF8 );
		CFAttributedStringRef as = CFAttributedStringCreate( kCFAllocatorDefault, s, attrs );
		CTLineRef line           = CTLineCreateWithAttributedString( as );
		double asc = 0, desc = 0, lead = 0;
		double wd  = CTLineGetTypographicBounds( line, &asc, &desc, &lead );
		maxW       = std::max( maxW, (float)wd );
		lineH      = std::max( lineH, (float)( asc + desc + lead ) );
		totalH += (float)( asc + desc + lead );
		ctlines.push_back( line );
		CFRelease( as );
		CFRelease( s );
	}
	int tw = (int)std::ceil( maxW ) + 4;
	int th = (int)std::ceil( totalH ) + 4;
	std::vector< unsigned char > buf( (size_t)tw * th * 4, 0 );
	CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
	CGContextRef ctx = CGBitmapContextCreate( buf.data(), tw, th, 8, tw * 4, cs,
	                                          kCGImageAlphaPremultipliedLast );
	if( ctx )
	{
		CGContextSetShouldAntialias( ctx, true );
		CGContextSetShouldSmoothFonts( ctx, true );
		CGContextSetTextMatrix( ctx, CGAffineTransformIdentity );
		float y = (float)th - 2.0f;
		for( size_t i = 0; i < ctlines.size(); ++i )
		{
			double asc = 0, desc = 0, lead = 0;
			CTLineGetTypographicBounds( ctlines[ i ], &asc, &desc, &lead );
			y -= (float)( asc + desc + lead );
			CGContextSetTextPosition( ctx, 2, y + (float)desc + (float)lead );
			CTLineDraw( ctlines[ i ], ctx );
		}
		CGContextRelease( ctx );
	}
	CGColorSpaceRelease( cs );
	for( auto l : ctlines )
		CFRelease( l );
	CFRelease( attrs );
	CGColorRelease( white );
	CFRelease( font );

	GLuint nt = 0;
	glGenTextures( 1, &nt );
	glBindTexture( GL_TEXTURE_2D, nt );
	glPixelStorei( GL_UNPACK_ALIGNMENT, 1 );
	glTexImage2D( GL_TEXTURE_2D, 0, GL_RGBA8, tw, th, 0, GL_RGBA, GL_UNSIGNED_BYTE, buf.data() );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE );
	glBindTexture( GL_TEXTURE_2D, 0 );
	if( entry.tex )
		glDeleteTextures( 1, &entry.tex );
	entry.tex = nt;
	entry.w   = tw;
	entry.h   = th;
	entry.key = key;
	w         = tw;
	h         = th;
	return nt;
}

void SlidePlugin::drawSlideNumber()
{
	if( value[ P_Number ] < 0.5f || items.empty() )
		return;
	float px = std::min( std::max( (float)outH * 0.022f, 10.0f ), 64.0f );
	int tw = 0, th = 0;
	GLuint t = textTexture( numText, slideLabel(), px, tw, th );
	if( !t )
		return;
	float pad = std::min( outW, outH ) * 0.018f;
	float x1 = outW - pad, y1 = outH - pad;
	float x0 = x1 - tw, y0 = y1 - th;
	float corners[ 4 ][ 4 ] = { { x0, y0, 1, 0 }, { x1, y0, 1, 0 }, { x0, y1, 1, 0 }, { x1, y1, 1, 0 } };
	float uv[ 4 ][ 2 ] = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 1 } };
	glUseProgram( progText );
	glActiveTexture( GL_TEXTURE0 );
	glBindTexture( GL_TEXTURE_2D, t );
	glUniform1i( glGetUniformLocation( progText, "uTex" ), 0 );
	glUniform4f( glGetUniformLocation( progText, "uColor" ), 0, 0, 0, 0.55f );
	float sh[ 4 ][ 4 ];
	std::memcpy( sh, corners, sizeof( sh ) );
	for( int i = 0; i < 4; ++i )
	{
		sh[ i ][ 0 ] += 2.0f;
		sh[ i ][ 1 ] += 2.0f;
	}
	drawQuad( progText, sh, uv );
	glUniform4f( glGetUniformLocation( progText, "uColor" ), 1, 1, 1, 0.92f );
	drawQuad( progText, corners, uv );
	glBindTexture( GL_TEXTURE_2D, 0 );
}

// ------------------------------------------------------------------ frame

FFResult SlidePlugin::ProcessOpenGL( ProcessOpenGLStruct* pgl )
{
	if( !glReady )
		return FF_SUCCESS;

	double t = now();
	GLint vp[ 4 ] = { 0, 0, viewportW, viewportH };
	glGetIntegerv( GL_VIEWPORT, vp );
	outW = std::max( 1, (int)vp[ 2 ] );
	outH = std::max( 1, (int)vp[ 3 ] );

	glDisable( GL_DEPTH_TEST );
	glDisable( GL_CULL_FACE );
	glDisable( GL_SCISSOR_TEST );
	glColorMask( 1, 1, 1, 1 );
	glEnable( GL_BLEND );
	glBlendFunc( GL_ONE, GL_ONE_MINUS_SRC_ALPHA );
	glViewport( 0, 0, outW, outH );

	tick( t );

	// consume decodes, small thumbnails first
	{
		std::deque< hs::DecodeResult > rest;
		size_t bytes = 0;
		int fulls    = 0;
		for( auto& r : uploadQueue )
		{
			if( r.thumb )
				upload( std::move( r ), t );
			else
				rest.push_back( std::move( r ) );
		}
		uploadQueue.clear();
		for( auto& r : rest )
		{
			size_t b = r.pixels.size();
			if( fulls >= 3 || ( fulls > 0 && bytes + b > 28u * 1024u * 1024u ) )
			{
				uploadQueue.push_back( std::move( r ) );
				continue;
			}
			bytes += b;
			++fulls;
			upload( std::move( r ), t );
		}
		(void)bytes;
	}

	if( items.empty() )
	{
		if( !tex.empty() )
			deleteTextures();
		glClearColor( 0, 0, 0, 0 );
		glClear( GL_COLOR_BUFFER_BIT );
		return FF_SUCCESS;
	}

	// which pages are needed now
	int layout = (int)std::lround( value[ P_Layout ] );
	std::vector< Placed > cur, prev;
	float motionP = slideProgress( t );
	buildPlacements( slide, cur, motionP, 0, 0, 1.0f, true );
	if( prevSlide >= 0 && inTrans )
		buildPlacements( prevSlide, prev, 1.0f, 0, 0, 1.0f, true );

	std::unordered_map< std::string, bool > used;
	for( auto& p : cur )
		if( p.page >= 0 && p.page < (int)items.size() )
			used[ items[ p.page ].id() ] = true;
	for( auto& p : prev )
		if( p.page >= 0 && p.page < (int)items.size() )
			used[ items[ p.page ].id() ] = true;

	// warm the next slide
	if( layout < L_ScrollV && !inTrans )
	{
		int n = slideCount();
		if( n > 0 )
		{
			int next = slide + 1 < n ? slide + 1 : ( value[ P_Loop ] > 0.5f ? 0 : -1 );
			if( next >= 0 )
			{
				std::vector< Placed > warm;
				buildPlacements( next, warm, 0.0f, 0, 0, 1.0f, false );
				requestForPlaced( warm, true );
			}
		}
	}
	requestForPlaced( cur, false );
	if( !prev.empty() )
		requestForPlaced( prev, true );

	// Nothing decoded yet: keep the output fully transparent instead of showing
	// a black frame over the layers below.
	bool haveCur  = slideHasTex( slide );
	bool havePrev = inTrans && prevSlide >= 0 && slideHasTex( prevSlide );
	if( !haveCur && !havePrev )
	{
		glClearColor( 0, 0, 0, 0 );
		glClear( GL_COLOR_BUFFER_BIT );
		return FF_SUCCESS;
	}

	drawBackground( t );

	// scrolling needs a clip rectangle
	if( layout >= L_ScrollV )
	{
		float m = value[ P_Margin ] * std::min( (float)outW, (float)outH );
		int x   = (int)m, y = (int)( outH - m ), w = (int)( outW - 2 * m ), h = (int)( outH - 2 * m );
		y       = (int)( outH - ( m + h ) );
		glEnable( GL_SCISSOR_TEST );
		glScissor( x, y, std::max( 0, w ), std::max( 0, h ) );
	}

	// shadows
	if( value[ P_Shadow ] > 0.01f )
	{
		float a = value[ P_Shadow ] * 0.55f;
		if( inTrans && !prev.empty() )
			for( auto& p : prev )
				drawShadow( p, a );
		for( auto& p : cur )
			drawShadow( p, a );
	}

	float p = 1.0f;
	if( inTrans )
		p = std::min( std::max( (float)( ( t - transStart ) / std::max( transDur, 0.001 ) ), 0.0f ), 1.0f );

	auto dirFor = []( int d ) { return ( d == D_Left || d == D_Up ) ? -1 : 1; };
	auto axisFor = []( int d ) { return ( d == D_Up || d == D_Down ) ? 1 : 0; };

	auto drawList = [ & ]( const std::vector< Placed >& list, float alpha, int wipeMode, float wdx,
	                       float wdy, float wedge, float wsoft, float blur, bool curl, bool isPrev ) {
		for( auto& pl : list )
		{
			if( pl.page < 0 || pl.page >= (int)items.size() )
				continue;
			TexEntry* e = texFor( items[ pl.page ].id() );
			if( !e )
				continue;
			Placed q = pl;
			if( inTrans && !isPrev )
			{
				int dir = transDir;
				float dx = dir == D_Right ? 1.0f : dir == D_Left ? -1.0f : 0.0f;
				float dy = dir == D_Down ? 1.0f : dir == D_Up ? -1.0f : 0.0f;
				float dist = std::fabs( dx ) * outW + std::fabs( dy ) * outH;
				if( transType == T_Slide )
				{
					q.cx += dx * dist * ( 1.0f - p );
					q.cy += dy * dist * ( 1.0f - p );
				}
				else if( transType == T_Push )
				{
					q.cx += dx * dist * ( 1.0f - p );
					q.cy += dy * dist * ( 1.0f - p );
				}
				else if( transType == T_Zoom )
				{
					float s = 0.85f + 0.15f * p;
					q.cx = outW * 0.5f + ( q.cx - outW * 0.5f ) * s;
					q.cy = outH * 0.5f + ( q.cy - outH * 0.5f ) * s;
					q.w *= s;
					q.h *= s;
				}
			}
			if( inTrans && isPrev )
			{
				int dir = transDir;
				float dx = dir == D_Right ? 1.0f : dir == D_Left ? -1.0f : 0.0f;
				float dy = dir == D_Down ? 1.0f : dir == D_Up ? -1.0f : 0.0f;
				float dist = std::fabs( dx ) * outW + std::fabs( dy ) * outH;
				if( transType == T_Push )
				{
					q.cx -= dx * dist * p;
					q.cy -= dy * dist * p;
				}
				else if( transType == T_Zoom )
				{
					float s = 1.0f + 0.15f * p;
					q.cx = outW * 0.5f + ( q.cx - outW * 0.5f ) * s;
					q.cy = outH * 0.5f + ( q.cy - outH * 0.5f ) * s;
					q.w *= s;
					q.h *= s;
				}
			}
			drawPage( q, *e, alpha, wipeMode, wdx, wdy, wedge, wsoft, blur, curl, p, dirFor( transDir ),
			          axisFor( transDir ) );
		}
	};

	// page curl needs the incoming page underneath the outgoing one
	bool canCurl = ( (int)std::lround( value[ P_Rotate ] ) == 0 );
	if( inTrans && transType == T_Curl && !prev.empty() && canCurl )
	{
		drawList( cur, 1.0f, 0, 0, 0, 0, 0, 0, false, false );
		drawList( prev, 1.0f, 0, 0, 0, 0, 0, 0, true, true );
	}
	else if( inTrans && ( transType == T_Wipe || ( transType == T_Curl && !canCurl ) ) && !prev.empty() )
	{
		float dx = transDir == D_Right ? 1.0f : transDir == D_Left ? -1.0f : 0.0f;
		float dy = transDir == D_Down ? 1.0f : transDir == D_Up ? -1.0f : 0.0f;
		float span = std::fabs( dx ) * outW + std::fabs( dy ) * outH;
		float soft = 2.0f;
		float edge = span + soft - p * ( span + 2 * soft );
		drawList( prev, 1.0f, 1, dx, dy, edge, soft, 0, false, true );
		drawList( cur, 1.0f, 2, dx, dy, edge, soft, 0, false, false );
	}
	else if( inTrans && transType == T_Flip && !prev.empty() )
	{
		for( auto& pl : prev )
		{
			if( pl.page < 0 || pl.page >= (int)items.size() )
				continue;
			TexEntry* e = texFor( items[ pl.page ].id() );
			if( e )
				drawPageFlip( pl, *e, 1.0f, 90.0f * p );
		}
		for( auto& pl : cur )
		{
			if( pl.page < 0 || pl.page >= (int)items.size() )
				continue;
			TexEntry* e = texFor( items[ pl.page ].id() );
			if( e )
				drawPageFlip( pl, *e, 1.0f, -90.0f * ( 1.0f - p ) );
		}
	}
	else if( inTrans && !prev.empty() )
	{
		float aPrev = 1.0f, aCur = 1.0f, blur = 0.0f;
		if( transType == T_Fade || transType == T_Blur )
		{
			aPrev = 1.0f - p;
			aCur  = p;
			if( transType == T_Blur )
				blur = std::sin( p * 3.14159f ) * 0.9f;
		}
		else if( transType == T_Zoom )
		{
			aPrev = 1.0f - p;
			aCur  = p;
		}
		drawList( prev, aPrev, 0, 0, 0, 0, 0, blur, false, true );
		drawList( cur, aCur, 0, 0, 0, 0, 0, blur, false, false );
	}
	else
	{
		drawList( cur, 1.0f, 0, 0, 0, 0, 0, 0, false, false );
	}

	glDisable( GL_SCISSOR_TEST );

	// text
	int bg = (int)std::lround( value[ P_Background ] );
	(void)bg;
	drawSlideNumber();

	// eviction after use
	evict( t, used );
	return FF_SUCCESS;
}

} // namespace

static CFFGLPluginInfo PluginInfo( PluginFactory< SlidePlugin >, "HSIS", "HS Image Slide", 2, 3, 1, 0,
                                   FF_SOURCE,
                                   "Turn a folder of pictures into a slideshow: 9 transitions, layouts, motion, "
                                   "blur fill, page curl. Transparent until a picture is loaded.",
                                   "HS Image Slide - original FFGL source plugin." );

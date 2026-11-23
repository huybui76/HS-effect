#include <FFGL.h>
#include <dlfcn.h>
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl3.h>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

typedef FFMixed ( *PlugMainFn )( FFUInt32, FFMixed, FFInstanceID );

static PlugMainFn pm;

static void setFloat( FFInstanceID inst, unsigned index, float v )
{
	SetParameterStruct sp;
	sp.ParameterNumber = index;
	std::memcpy( &sp.NewParameterValue.UIntValue, &v, sizeof( float ) );
	FFMixed in;
	in.PointerValue = &sp;
	pm( FF_SET_PARAMETER, in, inst );
}

static void setText( FFInstanceID inst, unsigned index, const char* text )
{
	SetParameterStruct sp;
	sp.ParameterNumber = index;
	sp.NewParameterValue.PointerValue = (void*)text;
	FFMixed in;
	in.PointerValue = &sp;
	pm( FF_SET_PARAMETER, in, inst );
}

static void writePPM( const char* path, int w, int h )
{
	std::vector< unsigned char > px( (size_t)w * h * 4 );
	glReadPixels( 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px.data() );
	unsigned maxA = 0;
	for( size_t i = 0; i < (size_t)w * h; ++i )
		maxA = std::max( maxA, (unsigned)px[ i * 4 + 3 ] );
	std::printf( "alpha max=%u\n", maxA );
	FILE* f = std::fopen( path, "wb" );
	if( !f )
		return;
	std::fprintf( f, "P6\n%d %d\n255\n", w, h );
	for( int y = h - 1; y >= 0; --y )
	{
		for( int x = 0; x < w; ++x )
			std::fwrite( px.data() + ( (size_t)y * w + x ) * 4, 1, 3, f );
	}
	std::fclose( f );
}

int main( int argc, char** argv )
{
	if( argc < 7 )
	{
		std::printf( "usage: slidetest <bundle exec> <file> <outdir> <W> <H> <prepFrames> "
		             "[captureEvery] [captureCount] [eventIndex] [idx=val ...]\n" );
		return 2;
	}
	const char* bundle = argv[ 1 ];
	const char* file   = argv[ 2 ];
	const char* outdir = argv[ 3 ];
	int W              = std::atoi( argv[ 4 ] );
	int H              = std::atoi( argv[ 5 ] );
	int prep           = std::atoi( argv[ 6 ] );
	int capEvery       = argc > 7 ? std::atoi( argv[ 7 ] ) : 0;
	int capCount       = argc > 8 ? std::atoi( argv[ 8 ] ) : 1;
	int eventIndex     = argc > 9 ? std::atoi( argv[ 9 ] ) : -1;

	CGLPixelFormatAttribute attrs[] = { kCGLPFAOpenGLProfile,
		                                (CGLPixelFormatAttribute)kCGLOGLPVersion_GL4_Core,
		                                kCGLPFAColorSize, (CGLPixelFormatAttribute)24,
		                                (CGLPixelFormatAttribute)0 };
	CGLPixelFormatObj pix = nullptr;
	GLint npix            = 0;
	CGLChoosePixelFormat( attrs, &pix, &npix );
	CGLContextObj ctx = nullptr;
	CGLCreateContext( pix, nullptr, &ctx );
	CGLDestroyPixelFormat( pix );
	CGLSetCurrentContext( ctx );

	void* handle = dlopen( bundle, RTLD_NOW | RTLD_LOCAL );
	if( !handle )
	{
		std::printf( "dlopen failed: %s\n", dlerror() );
		return 3;
	}
	pm = (PlugMainFn)dlsym( handle, "plugMain" );
	if( !pm )
	{
		std::printf( "no plugMain\n" );
		return 3;
	}

	GLuint fbo, tex;
	glGenFramebuffers( 1, &fbo );
	glBindFramebuffer( GL_FRAMEBUFFER, fbo );
	glGenTextures( 1, &tex );
	glBindTexture( GL_TEXTURE_2D, tex );
	glTexImage2D( GL_TEXTURE_2D, 0, GL_RGBA8, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR );
	glFramebufferTexture2D( GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0 );
	if( glCheckFramebufferStatus( GL_FRAMEBUFFER ) != GL_FRAMEBUFFER_COMPLETE )
	{
		std::printf( "fbo incomplete\n" );
		return 3;
	}
	glViewport( 0, 0, W, H );

	FFGLViewportStruct vp = { 0, 0, (GLuint)W, (GLuint)H };
	FFMixed vin;
	vin.PointerValue = &vp;
	FFMixed out      = pm( FF_INSTANTIATE_GL, vin, nullptr );
	FFInstanceID inst = (FFInstanceID)out.PointerValue;
	if( !inst )
	{
		std::printf( "instantiate failed\n" );
		return 4;
	}
	if( file && file[0] ) setText( inst, 0, file );
	for( int i = 10; i < argc; ++i )
	{
		const char* eq = std::strchr( argv[ i ], '=' );
		if( !eq )
			continue;
		unsigned idx = (unsigned)std::atoi( std::string( argv[ i ], eq - argv[ i ] ).c_str() );
		float v      = (float)std::atof( eq + 1 );
		setFloat( inst, idx, v );
	}

	for( unsigned q = 0; q < 2; ++q )
	{
		FFMixed qi; qi.UIntValue = q ? 38 : 0;
		FFMixed r = pm( FF_GET_PARAMETER, qi, inst );
		float f; std::memcpy( &f, &r.UIntValue, 4 );
		std::printf( "get %u = %g\n", qi.UIntValue, f );
	}
	ProcessOpenGLStruct pgl = { 0, nullptr, 0 };
	FFMixed pin;
	pin.PointerValue = &pgl;

	auto frame = [ & ] {
		glBindFramebuffer( GL_FRAMEBUFFER, fbo );
		glViewport( 0, 0, W, H );
		pm( FF_PROCESS_OPENGL, pin, inst );
		glFinish();
	};

	for( int i = 0; i < prep; ++i )
	{
		frame();
		std::this_thread::sleep_for( std::chrono::milliseconds( 16 ) );
	}
	for( unsigned i = 0; i < 37; ++i )
	{
		FFMixed q; q.UIntValue = i;
		FFMixed nm = pm( FF_GET_PARAMETER_NAME, q, inst );
		FFMixed dv = pm( FF_GET_PARAMETER_DISPLAY, q, inst );
		char nameBuf[ 256 ] = {};
		GetStringStruct gs;
		gs.parameterNumber  = i;
		gs.stringBuffer.address    = nameBuf;
		gs.stringBuffer.maxToWrite = sizeof( nameBuf ) - 1;
		FFMixed qn; qn.PointerValue = &gs;
		pm( FF_GET_PARAM_DISPLAY_NAME, qn, inst );
		std::printf( "param %02u %-18s display=%s name=%s\n", i,
		             nm.PointerValue ? (char*)nm.PointerValue : "?",
		             dv.PointerValue ? (char*)dv.PointerValue : "", nameBuf );
	}
	if( eventIndex >= 0 )
	{
		setFloat( inst, (unsigned)eventIndex, 1.0f );
		setFloat( inst, (unsigned)eventIndex, 0.0f );
	}
	if( capCount == 0 )
	{
		const int N = 300;
		double total = 0, worst = 0;
		for( int i = 0; i < N; ++i )
		{
			auto a = std::chrono::steady_clock::now();
			frame();
			double ms = std::chrono::duration< double, std::milli >( std::chrono::steady_clock::now() - a ).count();
			total += ms;
			worst = std::max( worst, ms );
		}
		std::printf( "bench %dx%d avg=%.3fms worst=%.3fms\n", W, H, total / N, worst );
		return 0;
	}
	for( int c = 0; c < capCount; ++c )
	{
		if( eventIndex >= 0 && capEvery >= 50 )
		{
			std::this_thread::sleep_for( std::chrono::milliseconds( capEvery ) );
			frame();
		}
		else
		{
			int frames = ( eventIndex >= 0 && capEvery > 0 ) ? capEvery : 1;
			for( int i = 0; i < frames; ++i )
			{
				frame();
				std::this_thread::sleep_for( std::chrono::milliseconds( 16 ) );
			}
		}
		char path[ 1024 ];
		std::snprintf( path, sizeof( path ), "%s/frame%02d.ppm", outdir, c );
		writePPM( path, W, H );
		std::printf( "wrote %s\n", path );
	}
	return 0;
}

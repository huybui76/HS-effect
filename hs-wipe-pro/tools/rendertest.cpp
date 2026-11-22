#include <FFGL.h>
#include <dlfcn.h>
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl3.h>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

typedef FFMixed ( *PlugMainFn )( FFUInt32, FFMixed, FFInstanceID );

static int W = 640;
static int H = 360;

static void SetParam( PlugMainFn plugMain, FFInstanceID inst, unsigned int index, float v )
{
	SetParameterStruct sp;
	sp.ParameterNumber = index;
	std::memcpy( &sp.NewParameterValue.UIntValue, &v, sizeof( float ) );
	FFMixed in;
	in.PointerValue = &sp;
	plugMain( FF_SET_PARAMETER, in, inst );
}

int main( int argc, char** argv )
{
	if( argc < 4 )
	{
		printf( "usage: rendertest <bundle exec> <out.ppm> <direction>\n" );
		return 2;
	}
	if( argc > 5 )
	{
		W = atoi( argv[ 4 ] );
		H = atoi( argv[ 5 ] );
	}

	CGLPixelFormatAttribute attrs[] = {
		kCGLPFAOpenGLProfile, (CGLPixelFormatAttribute)kCGLOGLPVersion_GL4_Core,
		kCGLPFAColorSize, (CGLPixelFormatAttribute)24,
		(CGLPixelFormatAttribute)0
	};
	CGLPixelFormatObj pix = nullptr;
	GLint npix            = 0;
	CGLChoosePixelFormat( attrs, &pix, &npix );
	CGLContextObj ctx = nullptr;
	CGLCreateContext( pix, nullptr, &ctx );
	CGLDestroyPixelFormat( pix );
	CGLSetCurrentContext( ctx );

	void* handle = dlopen( argv[ 1 ], RTLD_NOW | RTLD_LOCAL );
	PlugMainFn plugMain = (PlugMainFn)dlsym( handle, "plugMain" );

	GLuint fbo, tex;
	glGenFramebuffers( 1, &fbo );
	glBindFramebuffer( GL_FRAMEBUFFER, fbo );
	glGenTextures( 1, &tex );
	glBindTexture( GL_TEXTURE_2D, tex );
	std::vector< unsigned char > img( W * H * 4 );
	for( int y = 0; y < H; ++y )
	{
		for( int x = 0; x < W; ++x )
		{
			int i           = ( y * W + x ) * 4;
			bool checker    = ( ( x / 32 ) + ( y / 32 ) ) % 2 == 0;
			img[ i + 0 ]    = (unsigned char)( x * 255 / W );
			img[ i + 1 ]    = (unsigned char)( y * 255 / H );
			img[ i + 2 ]    = checker ? 200 : 40;
			img[ i + 3 ]    = 255;
		}
	}
	glTexImage2D( GL_TEXTURE_2D, 0, GL_RGBA8, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, img.data() );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE );

	GLuint outTex;
	glGenTextures( 1, &outTex );
	glBindTexture( GL_TEXTURE_2D, outTex );
	glTexImage2D( GL_TEXTURE_2D, 0, GL_RGBA8, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr );
	glFramebufferTexture2D( GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, outTex, 0 );
	if( glCheckFramebufferStatus( GL_FRAMEBUFFER ) != GL_FRAMEBUFFER_COMPLETE )
	{
		printf( "fbo incomplete\n" );
		return 3;
	}
	glViewport( 0, 0, W, H );

	FFGLViewportStruct vp = { 0, 0, (GLuint)W, (GLuint)H };
	FFMixed vin;
	vin.PointerValue = &vp;
	FFMixed iout     = plugMain( FF_INSTANTIATE_GL, vin, nullptr );
	FFInstanceID inst = (FFInstanceID)iout.PointerValue;
	if( !inst )
	{
		printf( "instantiate failed\n" );
		return 4;
	}

	int dir = atoi( argv[ 3 ] );
	SetParam( plugMain, inst, 0, (float)dir );
	SetParam( plugMain, inst, 4, 0.55f );
	SetParam( plugMain, inst, 7, 1.0f );
	SetParam( plugMain, inst, 8, 0.35f );
	SetParam( plugMain, inst, 13, 1.5f );
	SetParam( plugMain, inst, 18, 0.0f );

	FFGLTextureStruct texStruct = { (FFUInt32)W, (FFUInt32)H, (FFUInt32)W, (FFUInt32)H, tex };
	FFGLTextureStruct* texPtr   = &texStruct;
	ProcessOpenGLStruct pgl     = { 1, &texPtr, 0 };

	glClearColor( 0.f, 0.f, 0.f, 1.f );
	glClear( GL_COLOR_BUFFER_BIT );
	FFMixed pin;
	pin.PointerValue = &pgl;
	plugMain( FF_PROCESS_OPENGL, pin, inst );
	glFinish();

	if( argc > 8 )
	{
		SetParam( plugMain, inst, (unsigned)atoi( argv[ 8 ] ), 1.0f );
		SetParam( plugMain, inst, (unsigned)atoi( argv[ 8 ] ), 0.0f );
	}
	if( argc > 7 )
	{
		int frames = atoi( argv[ 7 ] );
		struct timespec t0, t1;
		clock_gettime( CLOCK_MONOTONIC, &t0 );
		for( int i = 0; i < frames; ++i )
		{
			plugMain( FF_PROCESS_OPENGL, pin, inst );
			glFinish();
		}
		clock_gettime( CLOCK_MONOTONIC, &t1 );
		double ms = ( t1.tv_sec - t0.tv_sec ) * 1000.0 + ( t1.tv_nsec - t0.tv_nsec ) / 1e6;
		printf( "bench %dx%d: %.3f ms/frame over %d frames\n", W, H, ms / frames, frames );
	}

	std::vector< unsigned char > out( W * H * 4 );
	glReadPixels( 0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, out.data() );

	FILE* f = fopen( argv[ 2 ], "wb" );
	fprintf( f, "P6\n%d %d\n255\n", W, H );
	for( int y = H - 1; y >= 0; --y )
	{
		for( int x = 0; x < W; ++x )
		{
			int i = ( y * W + x ) * 4;
			float a = out[ i + 3 ] / 255.0f;
			unsigned char rgb[ 3 ] = {
				(unsigned char)( out[ i + 0 ] * a ),
				(unsigned char)( out[ i + 1 ] * a ),
				(unsigned char)( out[ i + 2 ] * a ) };
			fwrite( rgb, 1, 3, f );
		}
	}
	fclose( f );

	printf( "wrote %s\n", argv[ 2 ] );
	plugMain( FF_DEINSTANTIATE_GL, iout, nullptr );
	CGLSetCurrentContext( nullptr );
	CGLDestroyContext( ctx );
	return 0;
}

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

static int W = 480, H = 270;

static void SetParam( PlugMainFn pm, FFInstanceID inst, unsigned index, float v )
{
	SetParameterStruct sp;
	sp.ParameterNumber = index;
	std::memcpy( &sp.NewParameterValue.UIntValue, &v, sizeof( float ) );
	FFMixed in;
	in.PointerValue = &sp;
	pm( FF_SET_PARAMETER, in, inst );
}

int main( int argc, char** argv )
{
	if( argc < 6 )
	{
		printf( "usage: animtest <bundle> <outprefix> <eventIndex> <frames> <delayMs>\n" );
		return 2;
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

	void* h      = dlopen( argv[ 1 ], RTLD_NOW | RTLD_LOCAL );
	PlugMainFn pm = (PlugMainFn)dlsym( h, "plugMain" );

	GLuint fbo, tex, outTex;
	glGenFramebuffers( 1, &fbo );
	glBindFramebuffer( GL_FRAMEBUFFER, fbo );
	glGenTextures( 1, &tex );
	glBindTexture( GL_TEXTURE_2D, tex );
	std::vector< unsigned char > img( W * H * 4 );
	for( int y = 0; y < H; ++y )
		for( int x = 0; x < W; ++x )
		{
			int i        = ( y * W + x ) * 4;
			bool checker = ( ( x / 24 ) + ( y / 24 ) ) % 2 == 0;
			img[ i ]     = (unsigned char)( x * 255 / W );
			img[ i + 1 ] = (unsigned char)( y * 255 / H );
			img[ i + 2 ] = checker ? 210 : 50;
			img[ i + 3 ] = 255;
		}
	glTexImage2D( GL_TEXTURE_2D, 0, GL_RGBA8, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, img.data() );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR );
	glGenTextures( 1, &outTex );
	glBindTexture( GL_TEXTURE_2D, outTex );
	glTexImage2D( GL_TEXTURE_2D, 0, GL_RGBA8, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr );
	glFramebufferTexture2D( GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, outTex, 0 );
	glViewport( 0, 0, W, H );

	FFGLViewportStruct vp = { 0, 0, (GLuint)W, (GLuint)H };
	FFMixed vin;
	vin.PointerValue  = &vp;
	FFMixed iout      = pm( FF_INSTANTIATE_GL, vin, nullptr );
	FFInstanceID inst = (FFInstanceID)iout.PointerValue;
	if( !inst )
	{
		printf( "instantiate failed\n" );
		return 4;
	}

	SetParam( pm, inst, 10, 0.3f );
	SetParam( pm, inst, 28, 0.05f );
	if( argc > 6 )
		SetParam( pm, inst, 20, (float)atoi( argv[ 6 ] ) );

	int ev     = atoi( argv[ 3 ] );
	int frames = atoi( argv[ 4 ] );
	int delay  = atoi( argv[ 5 ] );
	SetParam( pm, inst, (unsigned)ev + 1, 1.0f );
	SetParam( pm, inst, (unsigned)ev + 1, 0.0f );

	FFGLTextureStruct ts   = { (FFUInt32)W, (FFUInt32)H, (FFUInt32)W, (FFUInt32)H, tex };
	FFGLTextureStruct* tp  = &ts;
	ProcessOpenGLStruct pgl = { 1, &tp, 0 };
	FFMixed pin;
	pin.PointerValue = &pgl;

	std::vector< unsigned char > out( W * H * 4 );
	for( int f = 0; f < frames; ++f )
	{
		struct timespec tsleep = { 0, delay * 1000000L };
		nanosleep( &tsleep, nullptr );
		glClearColor( 0.f, 0.f, 0.f, 1.f );
		glClear( GL_COLOR_BUFFER_BIT );
		pm( FF_PROCESS_OPENGL, pin, inst );
		glFinish();
		glReadPixels( 0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, out.data() );

		char path[ 512 ];
		snprintf( path, sizeof( path ), "%s.%02d.ppm", argv[ 2 ], f );
		FILE* fp = fopen( path, "wb" );
		fprintf( fp, "P6\n%d %d\n255\n", W, H );
		for( int y = H - 1; y >= 0; --y )
			for( int x = 0; x < W; ++x )
			{
				int i = ( y * W + x ) * 4;
				float a = out[ i + 3 ] / 255.0f;
				unsigned char rgb[ 3 ] = { (unsigned char)( out[ i ] * a ), (unsigned char)( out[ i + 1 ] * a ), (unsigned char)( out[ i + 2 ] * a ) };
				fwrite( rgb, 1, 3, fp );
			}
		fclose( fp );
	}
	printf( "done\n" );
	pm( FF_DEINSTANTIATE_GL, iout, nullptr );
	CGLSetCurrentContext( nullptr );
	CGLDestroyContext( ctx );
	return 0;
}

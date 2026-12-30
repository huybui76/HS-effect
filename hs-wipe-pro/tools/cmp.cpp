#include <FFGL.h>
#include <dlfcn.h>
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl3.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <map>
#include <string>
#include <vector>

typedef FFMixed ( *PlugMainFn )( FFUInt32, FFMixed, FFInstanceID );

static int W = 480, H = 270;
static PlugMainFn PM;
static FFInstanceID INST;
static std::map< std::string, unsigned > IDX;
static std::map< std::string, unsigned > TYP;

static void SetP( const std::string& name, float v )
{
	auto it = IDX.find( name );
	if( it == IDX.end() )
	{
		fprintf( stderr, "no param '%s'\n", name.c_str() );
		return;
	}
	SetParameterStruct sp;
	sp.ParameterNumber = it->second;
	std::memcpy( &sp.NewParameterValue.UIntValue, &v, sizeof( float ) );
	FFMixed in;
	in.PointerValue = &sp;
	PM( FF_SET_PARAMETER, in, INST );
}

static void Fire( const std::string& name )
{
	SetP( name, 1.0f );
	SetP( name, 0.0f );
}

int main( int argc, char** argv )
{
	if( argc < 4 && !( argc == 3 && std::string( argv[ 2 ] ) == "--verify" ) )
	{
		printf( "usage: cmp <bundle> <outprefix> <frames> [delayMs] [FireName] [Name=Value ...]\n" );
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

	void* h = dlopen( argv[ 1 ], RTLD_NOW | RTLD_LOCAL );
	if( !h )
	{
		printf( "dlopen: %s\n", dlerror() );
		return 3;
	}
	PM = (PlugMainFn)dlsym( h, "plugMain" );

	FFMixed in;
	in.UIntValue = 0;
	in              = PM( FF_GET_NUM_PARAMETERS, in, nullptr );
	unsigned np     = in.UIntValue;
	for( unsigned i = 0; i < np; ++i )
	{
		FFMixed pin;
		pin.UIntValue = i;
		FFMixed out   = PM( FF_GET_PARAMETER_NAME, pin, nullptr );
		if( out.PointerValue )
			IDX[ (const char*)out.PointerValue ] = i;
		FFMixed t = PM( FF_GET_PARAMETER_TYPE, pin, nullptr );
		if( out.PointerValue )
			TYP[ (const char*)out.PointerValue ] = t.UIntValue;
	}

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
	vin.PointerValue = &vp;
	FFMixed iout     = PM( FF_INSTANTIATE_GL, vin, nullptr );
	INST             = (FFInstanceID)iout.PointerValue;
	if( !INST )
	{
		printf( "instantiate failed\n" );
		return 4;
	}

	int frames = argc > 3 ? atoi( argv[ 3 ] ) : 0;
	int delay  = ( argc > 4 ) ? atoi( argv[ 4 ] ) : 120;
	std::string fire;
	int first = 5;
	if( argc > 5 && strchr( argv[ 5 ], '=' ) == nullptr )
	{
		fire = argv[ 5 ];
		first = 6;
	}
	for( int i = first; i < argc; ++i )
	{
		std::string kv = argv[ i ];
		size_t eq      = kv.find( '=' );
		if( eq == std::string::npos )
			continue;
		SetP( kv.substr( 0, eq ), (float)atof( kv.substr( eq + 1 ).c_str() ) );
	}
	if( !fire.empty() )
		Fire( fire );

	FFGLTextureStruct ts    = { (FFUInt32)W, (FFUInt32)H, (FFUInt32)W, (FFUInt32)H, tex };
	FFGLTextureStruct* tp   = &ts;
	ProcessOpenGLStruct pgl = { 1, &tp, fbo };
	FFMixed pin;
	pin.PointerValue = &pgl;

	double t = 0;
	std::vector< unsigned char > out( W * H * 4 );
	if( std::string( argv[ 2 ] ) == "--verify" )
	{
		auto draw = [&]() {
			PM( FF_PROCESS_OPENGL, pin, INST );
			glReadPixels( 0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, out.data() );
			unsigned pixels = 0;
			for( size_t i = 0; i < out.size(); i += 4 )
			{
				if( !out[i+3] && (out[i] || out[i+1] || out[i+2]) )
					throw "RGB leak";
				pixels += out[i+3] != 0;
			}
			return pixels;
		};
		auto active = [&]() {
			draw();
			timespec delay = { 0, 180000000 };
			nanosleep( &delay, nullptr );
			return draw() > 0;
		};
		if( draw() != W * H ) return 5;
		SetP( "Composite", 1 );
		SetP( "Dot Screen", 1 );
		if( draw() ) return 6;
		SetP( "Dot Screen", 0 );
		SetP( "Clip Sync", 1 );
		if( active() ) return 7;
		Fire( "UP" );
		if( !active() ) return 8;
		for( int button = 1; button <= 7; ++button )
		{
			Fire( "STOP" );
			SetP( "Clip Sync", 0 );
			SetP( "Button Trigger", button );
			if( draw() ) return 9;
			SetP( "Clip Sync", 1 );
			if( !active() ) return 10 + button;
			Fire( "STOP" );
			SetP( "Clip Sync", 0.5f );
			if( active() ) return 20 + button;
			PM( FF_DISCONNECT, {}, INST );
			PM( FF_CONNECT, {}, INST );
			if( !active() ) return 30 + button;
		}
		timespec end = { 1, 0 };
		nanosleep( &end, nullptr );
		if( draw() ) return 40;
		puts( "PASS alpha, manual, stop, expiry, all 7 triggers and reconnects" );
		frames = 0;
	}
	for( int f = 0; f < frames; ++f )
	{
		struct timespec sl = { 0, delay * 1000000L };
		nanosleep( &sl, nullptr );
		t += delay / 1000.0;

		FFMixed tin;
		tin.PointerValue = &t;
		PM( FF_SET_TIME, tin, INST );
		SetBeatinfoStruct bi = { 120.0f, (float)fmod( t * 2.0, 1.0 ) };
		FFMixed bin;
		bin.PointerValue = &bi;
		PM( FF_SET_BEATINFO, bin, INST );

		glClearColor( 0.f, 0.f, 0.f, 1.f );
		glClear( GL_COLOR_BUFFER_BIT );
		PM( FF_PROCESS_OPENGL, pin, INST );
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
	PM( FF_DEINSTANTIATE_GL, iout, nullptr );
	CGLSetCurrentContext( nullptr );
	CGLDestroyContext( ctx );
	return 0;
}

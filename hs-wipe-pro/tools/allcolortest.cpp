#include <FFGL.h>
#include <dlfcn.h>
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl3.h>
#include <cstdio>
#include <cstring>

typedef FFMixed ( *PlugMainFn )( FFUInt32, FFMixed, FFInstanceID );

int main( int argc, char** argv )
{
	CGLPixelFormatAttribute attrs[] = {
		kCGLPFAOpenGLProfile, (CGLPixelFormatAttribute)kCGLOGLPVersion_GL4_Core,
		kCGLPFAColorSize, (CGLPixelFormatAttribute)24, (CGLPixelFormatAttribute)0 };
	CGLPixelFormatObj pix = nullptr;
	GLint npix            = 0;
	CGLChoosePixelFormat( attrs, &pix, &npix );
	CGLContextObj ctx = nullptr;
	CGLCreateContext( pix, nullptr, &ctx );
	CGLDestroyPixelFormat( pix );
	CGLSetCurrentContext( ctx );

	void* h       = dlopen( argv[ 1 ], RTLD_NOW | RTLD_LOCAL );
	PlugMainFn pm = (PlugMainFn)dlsym( h, "plugMain" );

	FFGLViewportStruct vp = { 0, 0, 1920, 1080 };
	FFMixed vin;
	vin.PointerValue = &vp;
	FFMixed io       = pm( FF_INSTANTIATE_GL, vin, nullptr );
	FFInstanceID inst = (FFInstanceID)io.PointerValue;

	auto get = [ & ]( unsigned i ) {
		FFMixed in;
		in.UIntValue = i;
		FFMixed out  = pm( FF_GET_PARAMETER, in, inst );
		float f      = 0;
		std::memcpy( &f, &out.UIntValue, sizeof( float ) );
		return f;
	};
	auto set = [ & ]( unsigned i, float v ) {
		SetParameterStruct sp;
		sp.ParameterNumber = i;
		std::memcpy( &sp.NewParameterValue.UIntValue, &v, sizeof( float ) );
		FFMixed in;
		in.PointerValue = &sp;
		pm( FF_SET_PARAMETER, in, inst );
	};

	int bases[ 6 ] = { 33, 37, 41, 45, 49, 53 };
	printf( "before: " );
	for( int b : bases )
		printf( "%d=%.3f ", b, get( b ) );
	printf( "\n" );

	set( 57, 0.42f );
	printf( "after hue: " );
	for( int b : bases )
		printf( "%d=%.3f ", b, get( b ) );
	printf( "\n" );

	set( 60, 0.25f );
	printf( "after alpha: " );
	for( int b : bases )
		printf( "%d(a)=%.3f ", b, get( b + 3 ) );
	printf( "\n" );

	set( 37, 0.9f );
	printf( "UP changed, all=%.3f up=%.3f shape=%.3f\n", get( 57 ), get( 37 ), get( 53 ) );
	return 0;
}

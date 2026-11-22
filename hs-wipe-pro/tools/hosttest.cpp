#include <FFGL.h>
#include <dlfcn.h>
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl3.h>
#include <cstdio>
#include <string>

typedef FFMixed ( *PlugMainFn )( FFUInt32, FFMixed, FFInstanceID );

int main( int argc, char** argv )
{
	if( argc < 2 )
	{
		printf( "usage: hosttest <bundle exec path>\n" );
		return 2;
	}

	CGLPixelFormatAttribute attrs[] = {
		kCGLPFAOpenGLProfile, (CGLPixelFormatAttribute)kCGLOGLPVersion_GL4_Core,
		kCGLPFAColorSize, (CGLPixelFormatAttribute)24,
		(CGLPixelFormatAttribute)0
	};
	CGLPixelFormatObj pix = nullptr;
	GLint npix            = 0;
	if( CGLChoosePixelFormat( attrs, &pix, &npix ) != kCGLNoError || !pix )
	{
		printf( "no pixel format\n" );
		return 3;
	}
	CGLContextObj ctx = nullptr;
	if( CGLCreateContext( pix, nullptr, &ctx ) != kCGLNoError || !ctx )
	{
		printf( "no context\n" );
		return 3;
	}
	CGLDestroyPixelFormat( pix );
	CGLSetCurrentContext( ctx );

	void* handle = dlopen( argv[ 1 ], RTLD_NOW | RTLD_LOCAL );
	if( !handle )
	{
		printf( "dlopen failed: %s\n", dlerror() );
		return 4;
	}

	PlugMainFn plugMain = (PlugMainFn)dlsym( handle, "plugMain" );
	if( !plugMain )
	{
		printf( "plugMain not found\n" );
		return 5;
	}

	FFMixed in, out;
	in.UIntValue = 0;

	out                  = plugMain( FF_GET_INFO, in, nullptr );
	PluginInfoStruct* pi = (PluginInfoStruct*)out.PointerValue;
	if( !pi )
	{
		printf( "no plugin info\n" );
		return 6;
	}
	printf( "name      : %s\n", pi->PluginName );
	printf( "api       : %d.%d\n", pi->APIMajorVersion, pi->APIMinorVersion );
	printf( "type      : 0x%x\n", pi->PluginType );

	out.UIntValue   = 0;
	out             = plugMain( FF_GET_NUM_PARAMETERS, in, nullptr );
	unsigned int np = out.UIntValue;
	printf( "params    : %u\n", np );
	for( unsigned int i = 0; i < np; ++i )
	{
		FFMixed pin;
		pin.UIntValue  = i;
		FFMixed pout   = plugMain( FF_GET_PARAMETER_NAME, pin, nullptr );
		const char* nm = (const char*)pout.PointerValue;
		FFMixed tout   = plugMain( FF_GET_PARAMETER_TYPE, pin, nullptr );
		printf( "  [%02u] %-14s type=0x%x\n", i, nm ? nm : "?", tout.UIntValue );
	}

	FFGLViewportStruct vp = { 0, 0, 1920, 1080 };
	FFMixed vin;
	vin.PointerValue = &vp;
	FFMixed iout     = plugMain( FF_INSTANTIATE_GL, vin, nullptr );
	printf( "instantiate: %s\n", iout.PointerValue ? "OK" : "FAILED" );
	if( iout.PointerValue )
	{
		FFMixed din;
		din.PointerValue = iout.PointerValue;
		plugMain( FF_DEINSTANTIATE_GL, din, nullptr );
	}

	CGLSetCurrentContext( nullptr );
	CGLDestroyContext( ctx );
	dlclose( handle );
	return iout.PointerValue ? 0 : 1;
}

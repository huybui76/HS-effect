#include <FFGL.h>
#include <dlfcn.h>
#include <cstdio>
#include <cstring>

typedef FFMixed ( *PlugMainFn )( FFUInt32, FFMixed, FFInstanceID );

int main( int argc, char** argv )
{
	if( argc < 2 )
		return 2;
	void* h      = dlopen( argv[ 1 ], RTLD_NOW | RTLD_LOCAL );
	PlugMainFn pm = (PlugMainFn)dlsym( h, "plugMain" );
	if( !pm )
		return 3;

	FFMixed in;
	in.UIntValue = 0;
	FFMixed n    = pm( FF_GET_NUM_PARAMETERS, in, nullptr );
	for( unsigned i = 0; i < n.UIntValue; ++i )
	{
		FFMixed pin;
		pin.UIntValue = i;
		FFMixed nm    = pm( FF_GET_PARAMETER_NAME, pin, nullptr );
		FFMixed ty    = pm( FF_GET_PARAMETER_TYPE, pin, nullptr );
		FFMixed df    = pm( FF_GET_PARAMETER_DEFAULT, pin, nullptr );
		float d       = 0;
		std::memcpy( &d, &df.UIntValue, sizeof( float ) );
		printf( "%02u|%s|t=%u|d=%g\n", i, nm.PointerValue ? (const char*)nm.PointerValue : "?", ty.UIntValue, d );
	}
	return 0;
}

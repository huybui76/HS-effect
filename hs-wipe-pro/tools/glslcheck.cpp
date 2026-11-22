#include <OpenGL/OpenGL.h>
#include <OpenGL/gl3.h>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

static std::string ReadFile( const char* path )
{
	std::ifstream f( path );
	std::stringstream ss;
	ss << f.rdbuf();
	return ss.str();
}

static bool Compile( GLenum type, const std::string& src, const char* label )
{
	GLuint sh = glCreateShader( type );
	const char* p = src.c_str();
	glShaderSource( sh, 1, &p, nullptr );
	glCompileShader( sh );
	GLint ok = 0;
	glGetShaderiv( sh, GL_COMPILE_STATUS, &ok );
	GLint len = 0;
	glGetShaderiv( sh, GL_INFO_LOG_LENGTH, &len );
	std::string log( len > 1 ? len : 1, '\0' );
	glGetShaderInfoLog( sh, len, nullptr, &log[ 0 ] );
	printf( "%s: %s\n", label, ok ? "OK" : "FAILED" );
	if( !log.empty() && log[ 0 ] != '\0' )
		printf( "%s\n", log.c_str() );
	return ok != 0;
}

int main( int argc, char** argv )
{
	if( argc < 2 )
	{
		printf( "usage: glslcheck <fragment>\n" );
		return 2;
	}

	CGLPixelFormatAttribute attrs[] = {
		kCGLPFAOpenGLProfile, (CGLPixelFormatAttribute)kCGLOGLPVersion_GL4_Core,
		kCGLPFAColorSize, (CGLPixelFormatAttribute)24,
		(CGLPixelFormatAttribute)0
	};
	CGLPixelFormatObj pix   = nullptr;
	GLint npix              = 0;
	CGLError err            = CGLChoosePixelFormat( attrs, &pix, &npix );
	if( err != kCGLNoError || !pix )
	{
		printf( "no pixel format: %d\n", err );
		return 3;
	}
	CGLContextObj ctx = nullptr;
	err               = CGLCreateContext( pix, nullptr, &ctx );
	CGLDestroyPixelFormat( pix );
	if( err != kCGLNoError || !ctx )
	{
		printf( "no context: %d\n", err );
		return 3;
	}
	CGLSetCurrentContext( ctx );

	const char* vs = R"(#version 410 core
uniform vec2 maxUV;
layout( location = 0 ) in vec4 vPosition;
layout( location = 1 ) in vec2 vUV;
out vec2 i_uv;
void main(){ gl_Position = vPosition; i_uv = vUV * maxUV; }
)";

	bool ok = Compile( GL_VERTEX_SHADER, vs, "vertex" );
	ok      = Compile( GL_FRAGMENT_SHADER, ReadFile( argv[ 1 ] ), "fragment" ) && ok;

	CGLSetCurrentContext( nullptr );
	CGLDestroyContext( ctx );
	return ok ? 0 : 1;
}

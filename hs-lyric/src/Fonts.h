// HS W Lyric - embedded MSDF font data and text layout.
#pragma once

#include <OpenGL/gl3.h>
#include <dlfcn.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

namespace ly
{
struct Glyph
{
	int cp;
	float adv, qx0, qy0, qx1, qy1;
	int ax0, ay0, ax1, ay1;
};

struct Kern
{
	float a, b, v;
};

struct Font
{
	std::string name;
	int aw = 1, ah = 1;
	float pxRange = 10.0f;
	float m1 = 0.9f, m2 = -0.3f, m3 = 1.2f, m4 = 0.7f;
	std::vector< Glyph > glyphs;
	std::vector< Kern > kerns;
	GLuint tex = 0;
};

struct Quad
{
	float x0, y0, x1, y1;
	float u0, v0, u1, v1;
	float gi;   // glyph index in the word (typewriter)
	float cp;   // codepoint
	float gx;   // 0..1 gradient coordinate
};

inline std::string resourcePath()
{
	Dl_info info{};
	if( dladdr( (void*)&resourcePath, &info ) && info.dli_fname )
	{
		std::string p = info.dli_fname;
		size_t slash = p.rfind( '/' );
		if( slash != std::string::npos )
			return p.substr( 0, slash ) + "/../Resources/fonts.bin";
	}
	return "fonts.bin";
}

inline bool readFile( const std::string& path, std::vector< unsigned char >& out )
{
	FILE* f = std::fopen( path.c_str(), "rb" );
	if( !f )
		return false;
	std::fseek( f, 0, SEEK_END );
	long n = std::ftell( f );
	std::fseek( f, 0, SEEK_SET );
	if( n <= 0 )
	{
		std::fclose( f );
		return false;
	}
	out.resize( (size_t)n );
	size_t got = std::fread( out.data(), 1, out.size(), f );
	std::fclose( f );
	return got == out.size();
}

inline bool loadFonts( std::vector< Font >& fonts )
{
	std::vector< unsigned char > data;
	if( !readFile( resourcePath(), data ) )
	{
		std::fprintf( stderr, "HS W Lyric: fonts.bin not found at %s\n", resourcePath().c_str() );
		return false;
	}
	const unsigned char* p = data.data();
	const unsigned char* end = p + data.size();
	auto need = [ & ]( size_t n ) { return (size_t)( end - p ) >= n; };
	if( !need( 12 ) || std::memcmp( p, "HSLY", 4 ) != 0 )
		return false;
	p += 4;
	uint32_t version = 0, count = 0;
	std::memcpy( &version, p, 4 ); p += 4;
	std::memcpy( &count, p, 4 ); p += 4;
	if( version != 1 || count == 0 || count > 16 )
		return false;

	for( uint32_t fi = 0; fi < count; ++fi )
	{
		if( !need( 64 + 8 + 4 + 16 + 8 ) )
			return false;
		Font f;
		char name[ 65 ] = { 0 };
		std::memcpy( name, p, 64 ); p += 64;
		f.name = name;
		int32_t aw = 0, ah = 0, gc = 0, kc = 0;
		std::memcpy( &aw, p, 4 ); p += 4;
		std::memcpy( &ah, p, 4 ); p += 4;
		std::memcpy( &f.pxRange, p, 4 ); p += 4;
		std::memcpy( &f.m1, p, 4 ); p += 4;
		std::memcpy( &f.m2, p, 4 ); p += 4;
		std::memcpy( &f.m3, p, 4 ); p += 4;
		std::memcpy( &f.m4, p, 4 ); p += 4;
		std::memcpy( &gc, p, 4 ); p += 4;
		std::memcpy( &kc, p, 4 ); p += 4;
		f.aw = std::max( aw, 1 );
		f.ah = std::max( ah, 1 );
		if( gc <= 0 || gc > 2000 || kc < 0 || kc > 200000 )
			return false;
		if( !need( (size_t)gc * 40 + (size_t)kc * 12 + 4 ) )
			return false;
		f.glyphs.resize( (size_t)gc );
		for( auto& g : f.glyphs )
		{
			std::memcpy( &g, p, 40 ); p += 40;
		}
		f.kerns.resize( (size_t)kc );
		for( auto& k : f.kerns )
		{
			std::memcpy( &k, p, 12 ); p += 12;
		}
		uint32_t pngSize = 0;
		std::memcpy( &pngSize, p, 4 ); p += 4;
		if( pngSize == 0 || !need( pngSize ) )
			return false;
		int w = 0, h = 0, n = 0;
		unsigned char* rgba = stbi_load_from_memory( p, (int)pngSize, &w, &h, &n, 4 );
		p += pngSize;
		if( !rgba )
		{
			std::fprintf( stderr, "HS W BigWord: font png decode failed (%s)\n", f.name.c_str() );
			return false;
		}
		glGenTextures( 1, &f.tex );
		glBindTexture( GL_TEXTURE_2D, f.tex );
		glTexImage2D( GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba );
		glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR );
		glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR );
		glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE );
		glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE );
		glBindTexture( GL_TEXTURE_2D, 0 );
		stbi_image_free( rgba );
		fonts.push_back( std::move( f ) );
	}
	return fonts.size() == count;
}

inline int glyphIndex( const Font& f, int cp )
{
	int n = (int)f.glyphs.size();
	if( cp >= 32 && cp - 32 < n && f.glyphs[ cp - 32 ].cp == cp )
		return cp - 32;
	for( int i = 0; i < n; ++i )
		if( f.glyphs[ i ].cp == cp )
			return i;
	if( ( cp & 0xFFFFFF7F ) == 0x20 )
	{
		for( int i = 0; i < n; ++i )
			if( f.glyphs[ i ].cp == 32 )
				return i;
	}
	for( int i = 0; i < n; ++i )
		if( f.glyphs[ i ].cp == 63 )
			return i;
	return 0;
}

inline float kernValue( const Font& f, float a, float b )
{
	int lo = 0, hi = (int)f.kerns.size() - 1;
	while( lo <= hi )
	{
		int mid = ( lo + hi ) / 2;
		const Kern& k = f.kerns[ mid ];
		if( k.a == a )
		{
			if( k.b == b )
				return k.v;
			if( k.b < b )
				lo = mid + 1;
			else
				hi = mid - 1;
		}
		else if( k.a < a )
			lo = mid + 1;
		else
			hi = mid - 1;
	}
	return 0.0f;
}

// Lays out one line in em units. startX / baseline are in pixels; emScale converts em -> pixels.
inline float layoutLine( const Font& f, const std::u32string& text, std::vector< Quad >& out,
                         float startX, float baseline, float emScale, float spacingPx )
{
	float pen = startX;
	float prev = 0.0f;
	float spacingEm = spacingPx / std::max( emScale, 1e-6f );
	for( size_t i = 0; i < text.size(); ++i )
	{
		int cp = (int)text[ i ];
		int gi = glyphIndex( f, cp );
		const Glyph& g = f.glyphs[ gi ];
		if( prev != 0.0f )
			pen += kernValue( f, prev, (float)cp ) * emScale;
		if( g.ax0 < g.ax1 )
		{
			Quad q;
			q.x0 = pen + g.qx0 * emScale;
			q.y0 = baseline + g.qy0 * emScale;
			q.x1 = pen + g.qx1 * emScale;
			q.y1 = baseline + g.qy1 * emScale;
			q.u0 = (float)g.ax0 / (float)f.aw;
			q.v0 = 1.0f - (float)g.ay0 / (float)f.ah;
			q.u1 = (float)g.ax1 / (float)f.aw;
			q.v1 = 1.0f - (float)g.ay1 / (float)f.ah;
			q.gi = (float)i;
			q.cp = (float)cp;
			q.gx = 0.0f;
			out.push_back( q );
		}
		pen += ( g.adv + spacingEm ) * emScale;
		prev = (float)cp;
	}
	return pen - startX;
}

// Reference padding: the glyph quad is inset by (pxRange/2 + 2) in em,
// scaled by quadHeight / atlasRectHeightPixels.
inline void inkBoundsInk( const std::vector< Quad >& quads, const Font& f, float& x0, float& y0,
                          float& x1, float& y1 )
{
	x0 = y0 = 1e30f;
	x1 = y1 = -1e30f;
	if( quads.empty() )
	{
		x0 = y0 = x1 = y1 = 0.0f;
		return;
	}
	const Quad& q0 = quads[ 0 ];
	float quadH = q0.y1 - q0.y0;
	float rectH = std::fabs( q0.v1 - q0.v0 ) * (float)f.ah;
	float pad   = rectH > 1e-3f ? ( f.pxRange * 0.5f + 2.0f ) * quadH / rectH : 0.0f;
	for( const auto& q : quads )
	{
		x0 = std::min( x0, q.x0 + pad );
		y0 = std::min( y0, q.y0 + pad );
		x1 = std::max( x1, q.x1 - pad );
		y1 = std::max( y1, q.y1 - pad );
	}
}

inline void inkBounds( const std::vector< Quad >& quads, float& x0, float& y0, float& x1, float& y1 )
{
	x0 = y0 = 1e30f;
	x1 = y1 = -1e30f;
	for( const auto& q : quads )
	{
		x0 = std::min( x0, q.x0 );
		y0 = std::min( y0, q.y0 );
		x1 = std::max( x1, q.x1 );
		y1 = std::max( y1, q.y1 );
	}
	if( x0 > x1 )
		x0 = y0 = x1 = y1 = 0.0f;
}
} // namespace ly

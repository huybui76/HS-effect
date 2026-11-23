// HS Image Slide - media worker implementation
#include "Media.h"

#include <algorithm>
#include <chrono>
#include <cctype>
#include <cstdio>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <thread>
#include <unordered_map>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#include "stb_image.h"

#define STB_IMAGE_RESIZE_IMPLEMENTATION
#include "stb_image_resize2.h"

#ifndef HS_IMAGE_ONLY
#include "fpdfview.h"

#include <dlfcn.h>
#include <mach-o/dyld.h>
#endif
#include <sys/stat.h>

namespace fs = std::filesystem;

namespace hs
{
namespace
{
#ifndef HS_IMAGE_ONLY
// ---------------------------------------------------------------- pdfium glue
struct PdfApi
{
	void ( *InitLibraryWithConfig )( const FPDF_LIBRARY_CONFIG* ) = nullptr;
	void ( *DestroyLibrary )()                                       = nullptr;
	FPDF_DOCUMENT ( *LoadDocument )( FPDF_STRING, FPDF_BYTESTRING )  = nullptr;
	void ( *CloseDocument )( FPDF_DOCUMENT )                         = nullptr;
	int ( *GetPageCount )( FPDF_DOCUMENT )                           = nullptr;
	FPDF_BOOL ( *GetPageSizeByIndexF )( FPDF_DOCUMENT, int, FS_SIZEF* ) = nullptr;
	FPDF_PAGE ( *LoadPage )( FPDF_DOCUMENT, int )                    = nullptr;
	void ( *ClosePage )( FPDF_PAGE )                                 = nullptr;
	FPDF_BITMAP ( *Bitmap_CreateEx )( int, int, int, void*, int )    = nullptr;
	void ( *Bitmap_FillRect )( FPDF_BITMAP, int, int, int, int, FPDF_DWORD ) = nullptr;
	void ( *RenderPageBitmap )( FPDF_BITMAP, FPDF_PAGE, int, int, int, int, int, int ) = nullptr;
	void ( *Bitmap_Destroy )( FPDF_BITMAP )                          = nullptr;
	unsigned long ( *GetLastError )()                                = nullptr;
	bool ready                                                       = false;
};

PdfApi& pdfApi()
{
	static PdfApi api;
	static std::once_flag once;
	std::call_once( once, [] {
		std::vector< std::string > candidates;
		Dl_info info;
		if( dladdr( (void*)&pdfApi, &info ) && info.dli_fname )
		{
			std::string self( info.dli_fname );
			auto slash = self.find_last_of( '/' );
			if( slash != std::string::npos )
			{
				std::string dir = self.substr( 0, slash );
				candidates.push_back( dir + "/../Frameworks/libpdfium.dylib" );
				candidates.push_back( dir + "/libpdfium.dylib" );
			}
		}
		candidates.push_back( "libpdfium.dylib" );
		candidates.push_back( "/usr/local/lib/libpdfium.dylib" );

		void* h = nullptr;
		for( auto& c : candidates )
		{
			h = dlopen( c.c_str(), RTLD_NOW | RTLD_LOCAL );
			if( h )
				break;
		}
		if( !h )
			return;

		auto sym = [ & ]( const char* name ) { return dlsym( h, name ); };
		api.InitLibraryWithConfig = (decltype( api.InitLibraryWithConfig ))sym( "FPDF_InitLibraryWithConfig" );
		api.DestroyLibrary        = (decltype( api.DestroyLibrary ))sym( "FPDF_DestroyLibrary" );
		api.LoadDocument          = (decltype( api.LoadDocument ))sym( "FPDF_LoadDocument" );
		api.CloseDocument         = (decltype( api.CloseDocument ))sym( "FPDF_CloseDocument" );
		api.GetPageCount          = (decltype( api.GetPageCount ))sym( "FPDF_GetPageCount" );
		api.GetPageSizeByIndexF   = (decltype( api.GetPageSizeByIndexF ))sym( "FPDF_GetPageSizeByIndexF" );
		api.LoadPage              = (decltype( api.LoadPage ))sym( "FPDF_LoadPage" );
		api.ClosePage             = (decltype( api.ClosePage ))sym( "FPDF_ClosePage" );
		api.Bitmap_CreateEx       = (decltype( api.Bitmap_CreateEx ))sym( "FPDFBitmap_CreateEx" );
		api.Bitmap_FillRect       = (decltype( api.Bitmap_FillRect ))sym( "FPDFBitmap_FillRect" );
		api.RenderPageBitmap      = (decltype( api.RenderPageBitmap ))sym( "FPDF_RenderPageBitmap" );
		api.Bitmap_Destroy        = (decltype( api.Bitmap_Destroy ))sym( "FPDFBitmap_Destroy" );
		api.GetLastError          = (decltype( api.GetLastError ))sym( "FPDF_GetLastError" );

		api.ready = api.InitLibraryWithConfig && api.LoadDocument && api.GetPageCount &&
		            api.GetPageSizeByIndexF && api.LoadPage && api.ClosePage && api.Bitmap_CreateEx &&
		            api.Bitmap_FillRect && api.RenderPageBitmap && api.Bitmap_Destroy;
		if( api.ready )
		{
			FPDF_LIBRARY_CONFIG cfg{};
			cfg.version = 2;
			api.InitLibraryWithConfig( &cfg );
		}
	} );
	return api;
}

#endif

std::string lower( std::string s )
{
	for( auto& c : s )
		c = (char)std::tolower( (unsigned char)c );
	return s;
}

std::string extensionOf( const std::string& path )
{
	auto dot = path.find_last_of( '.' );
	if( dot == std::string::npos )
		return {};
	return lower( path.substr( dot + 1 ) );
}

void flipRows( unsigned char* data, int w, int h, int bpp )
{
	size_t stride = (size_t)w * bpp;
	std::vector< unsigned char > row( stride );
	for( int y = 0; y < h / 2; ++y )
	{
		unsigned char* a = data + (size_t)y * stride;
		unsigned char* b = data + (size_t)( h - 1 - y ) * stride;
		std::memcpy( row.data(), a, stride );
		std::memcpy( a, b, stride );
		std::memcpy( b, row.data(), stride );
	}
}

std::vector< unsigned char > blurSmall( const unsigned char* src, int w, int h, int radius )
{
	std::vector< unsigned char > tmp( (size_t)w * h * 4 ), dst( (size_t)w * h * 4 );
	int div = radius * 2 + 1;
	for( int y = 0; y < h; ++y )
		for( int x = 0; x < w; ++x )
		{
			int r = 0, g = 0, b = 0, a = 0;
			for( int k = -radius; k <= radius; ++k )
			{
				int xx = std::min( std::max( x + k, 0 ), w - 1 );
				const unsigned char* p = src + ( (size_t)y * w + xx ) * 4;
				r += p[ 0 ]; g += p[ 1 ]; b += p[ 2 ]; a += p[ 3 ];
			}
			unsigned char* o = tmp.data() + ( (size_t)y * w + x ) * 4;
			o[ 0 ] = (unsigned char)( r / div ); o[ 1 ] = (unsigned char)( g / div );
			o[ 2 ] = (unsigned char)( b / div ); o[ 3 ] = (unsigned char)( a / div );
		}
	for( int y = 0; y < h; ++y )
		for( int x = 0; x < w; ++x )
		{
			int r = 0, g = 0, b = 0, a = 0;
			for( int k = -radius; k <= radius; ++k )
			{
				int yy = std::min( std::max( y + k, 0 ), h - 1 );
				const unsigned char* p = tmp.data() + ( (size_t)yy * w + x ) * 4;
				r += p[ 0 ]; g += p[ 1 ]; b += p[ 2 ]; a += p[ 3 ];
			}
			unsigned char* o = dst.data() + ( (size_t)y * w + x ) * 4;
			o[ 0 ] = (unsigned char)( r / div ); o[ 1 ] = (unsigned char)( g / div );
			o[ 2 ] = (unsigned char)( b / div ); o[ 3 ] = (unsigned char)( a / div );
		}
	return dst;
}

void applyOrientation( const unsigned char* src, unsigned char* dst, int sw, int sh, int orient,
                       int& dw, int& dh )
{
	const int bpp = 4;
	dw            = sw;
	dh            = sh;
	if( orient == 5 || orient == 6 || orient == 7 || orient == 8 )
	{
		dw = sh;
		dh = sw;
	}
	for( int y = 0; y < dh; ++y )
	{
		for( int x = 0; x < dw; ++x )
		{
			int sx = x, sy = y;
			switch( orient )
			{
			case 2: sx = sw - 1 - x; break;
			case 3: sx = sw - 1 - x; sy = sh - 1 - y; break;
			case 4: sy = sh - 1 - y; break;
			case 5: sx = y; sy = x; break;
			case 6: sx = y; sy = sh - 1 - x; break;
			case 7: sx = sw - 1 - y; sy = sh - 1 - x; break;
			case 8: sx = sw - 1 - y; sy = x; break;
			default: break;
			}
			std::memcpy( dst + ( (size_t)y * dw + x ) * bpp, src + ( (size_t)sy * sw + sx ) * bpp, bpp );
		}
	}
}

#ifndef HS_IMAGE_ONLY
struct WorkerDoc
{
	std::string path;
	FPDF_DOCUMENT doc = nullptr;
};
#endif

struct Job
{
	enum class Kind
	{
		Scan,
		Decode,
		Close
	};
	Kind kind = Kind::Scan;
	std::shared_ptr< State > state;
	int generation = 0;
	std::string path;
	std::vector< std::string > extensions;
	bool watch = false;
	Item item;
	int longSide = 0;
	bool thumb   = false;
	State* rawState = nullptr;
};

bool hasExt( const std::string& path, const std::vector< std::string >& exts )
{
	auto e = extensionOf( path );
	for( auto& x : exts )
		if( e == x )
			return true;
	return false;
}

void postScan( const std::shared_ptr< State >& st, ScanResult r )
{
	std::lock_guard< std::mutex > lk( st->m );
	st->scans.push_back( std::move( r ) );
}

double mtimeOf( const std::string& path )
{
	std::error_code ec;
	auto t = fs::last_write_time( path, ec );
	if( ec )
		return 0;
	return (double)std::chrono::duration_cast< std::chrono::milliseconds >( t.time_since_epoch() ).count() / 1000.0;
}

void postDecode( const std::shared_ptr< State >& st, DecodeResult r )
{
	std::lock_guard< std::mutex > lk( st->m );
	st->decoded.push_back( std::move( r ) );
}
} // namespace

std::string Item::id() const
{
	if( isPdf )
		return path + "#" + std::to_string( page );
	return path;
}

std::string naturalSortKey( const std::string& name )
{
	std::string out;
	out.reserve( name.size() + 8 );
	for( size_t i = 0; i < name.size(); )
	{
		unsigned char c = (unsigned char)name[ i ];
		if( std::isdigit( c ) )
		{
			size_t j = i;
			while( j < name.size() && std::isdigit( (unsigned char)name[ j ] ) )
				++j;
			std::string digits = name.substr( i, j - i );
			size_t firstNonZero = digits.find_first_not_of( '0' );
			if( firstNonZero == std::string::npos )
				digits = "0";
			else
				digits = digits.substr( firstNonZero );
			char buf[ 32 ];
			std::snprintf( buf, sizeof( buf ), "%04zu", digits.size() );
			out += buf;
			out += digits;
			i = j;
		}
		else
		{
			out.push_back( (char)std::tolower( c ) );
			++i;
		}
	}
	return out;
}

bool isImageExtension( const std::string& ext )
{
	static const char* kExts[] = { "jpg", "jpeg", "png", "bmp", "gif", "tga", "psd" };
	for( auto* e : kExts )
		if( ext == e )
			return true;
	return false;
}

int exifOrientation( const std::string& path )
{
	std::ifstream f( path, std::ios::binary );
	if( !f )
		return 1;
	std::vector< unsigned char > buf( 256 * 1024 );
	f.read( (char*)buf.data(), (std::streamsize)buf.size() );
	buf.resize( (size_t)f.gcount() );
	if( buf.size() < 4 || buf[ 0 ] != 0xFF || buf[ 1 ] != 0xD8 )
		return 1;

	size_t p = 2;
	while( p + 4 <= buf.size() )
	{
		if( buf[ p ] != 0xFF )
			break;
		unsigned char marker = buf[ p + 1 ];
		p += 2;
		if( marker == 0xD8 || marker == 0xD9 || ( marker >= 0xD0 && marker <= 0xD7 ) )
			continue;
		if( p + 2 > buf.size() )
			break;
		size_t len = ( (size_t)buf[ p ] << 8 ) | buf[ p + 1 ];
		if( len < 2 || p + len > buf.size() )
			break;
		if( marker == 0xE1 && len >= 8 && std::memcmp( &buf[ p + 2 ], "Exif\0\0", 6 ) == 0 )
		{
			size_t tiff = p + 8;
			if( tiff + 8 > buf.size() )
				return 1;
			bool little = buf[ tiff ] == 'I' && buf[ tiff + 1 ] == 'I';
			auto u16    = [ & ]( size_t o ) -> unsigned {
                if( o + 2 > buf.size() )
                    return 0;
                return little ? (unsigned)( buf[ o ] | ( buf[ o + 1 ] << 8 ) )
                              : (unsigned)( ( buf[ o ] << 8 ) | buf[ o + 1 ] );
			};
			auto u32 = [ & ]( size_t o ) -> unsigned {
				if( o + 4 > buf.size() )
					return 0;
				return little ? (unsigned)( buf[ o ] | ( buf[ o + 1 ] << 8 ) | ( buf[ o + 2 ] << 16 ) |
				                            ( (unsigned)buf[ o + 3 ] << 24 ) )
				              : (unsigned)( ( (unsigned)buf[ o ] << 24 ) | ( buf[ o + 1 ] << 16 ) |
				                            ( buf[ o + 2 ] << 8 ) | buf[ o + 3 ] );
			};
			size_t ifd = tiff + u32( tiff + 4 );
			unsigned count = u16( ifd );
			for( unsigned i = 0; i < count; ++i )
			{
				size_t e = ifd + 2 + (size_t)i * 12;
				if( e + 12 > buf.size() )
					break;
				if( u16( e ) == 0x0112 )
				{
					unsigned v = u16( e + 8 );
					if( v >= 1 && v <= 8 )
						return (int)v;
					return 1;
				}
			}
			return 1;
		}
		p += len;
	}
	return 1;
}

struct Worker::Impl
{
	std::mutex m;
	std::condition_variable cv;
	std::deque< Job > q;
	bool quit = false;
	std::thread thread;
#ifndef HS_IMAGE_ONLY
	std::unordered_map< State*, WorkerDoc > docs;
#endif
	std::unordered_map< State*, std::pair< std::string, double > > stamps;

#ifndef HS_IMAGE_ONLY
	void closeDoc( State* s )
	{
		auto it = docs.find( s );
		if( it != docs.end() )
		{
			if( it->second.doc && pdfApi().ready )
				pdfApi().CloseDocument( it->second.doc );
			docs.erase( it );
		}
	}

	FPDF_DOCUMENT ensurePdf( const std::shared_ptr< State >& st, const std::string& path, std::string& err )
	{
		auto* api = &pdfApi();
		if( !api->ready )
		{
			err = "PDF engine missing: reinstall HS Image Slide";
			return nullptr;
		}
		auto& slot = docs[ st.get() ];
		if( slot.doc && slot.path == path )
			return slot.doc;
		if( slot.doc )
		{
			api->CloseDocument( slot.doc );
			slot.doc = nullptr;
		}
		slot.path = path;
		slot.doc  = api->LoadDocument( path.c_str(), "" );
		if( !slot.doc )
		{
			unsigned long e = api->GetLastError ? api->GetLastError() : 0;
			err             = ( e == 4 ) ? "This PDF needs a password" : "Cannot open this PDF";
			docs.erase( st.get() );
			return nullptr;
		}
		return slot.doc;
	}
#endif

	void scan( const Job& job )
	{
		ScanResult r;
		r.generation = job.generation;
		r.watch      = job.watch;
		r.path       = job.path;

		std::error_code ec;
		if( job.path.empty() || !fs::exists( job.path, ec ) )
		{
			r.ok    = false;
			r.error = "File not found";
			postScan( job.state, std::move( r ) );
			return;
		}

		auto ext = extensionOf( job.path );
		if( job.watch )
		{
			double stamp = mtimeOf( fs::path( job.path ).parent_path().string() );
			auto& prev   = stamps[ job.state.get() ];
			if( prev.first == job.path && prev.second == stamp )
			{
				r.ok = true;
				postScan( job.state, std::move( r ) );
				return;
			}
			prev = { job.path, stamp };
		}
#ifndef HS_IMAGE_ONLY
		if( ext == "pdf" )
		{
			std::string err;
			FPDF_DOCUMENT doc = ensurePdf( job.state, job.path, err );
			if( !doc )
			{
				r.ok    = false;
				r.error = err;
				postScan( job.state, std::move( r ) );
				return;
			}
			int pages = pdfApi().GetPageCount( doc );
			if( pages <= 0 )
			{
				r.ok    = false;
				r.error = "This PDF has no pages";
				postScan( job.state, std::move( r ) );
				return;
			}
			double mt = 0;
			long long sz = 0;
			if( auto t = fs::last_write_time( job.path, ec ); !ec )
				mt = (double)std::chrono::duration_cast< std::chrono::milliseconds >(
				         t.time_since_epoch() )
				         .count() /
				     1000.0;
			if( !ec )
			{
				auto s = fs::file_size( job.path, ec );
				if( !ec )
					sz = (long long)s;
			}
			std::string base = fs::path( job.path ).filename().string();
			for( int i = 0; i < pages; ++i )
			{
				FS_SIZEF size{};
				Item it;
				it.path        = job.path;
				it.name        = base;
				it.page        = i;
				it.isPdf       = true;
				it.mtime       = mt;
				it.bytes       = sz;
				it.orientation = 1;
				if( pdfApi().GetPageSizeByIndexF( doc, i, &size ) && size.width > 0 && size.height > 0 )
				{
					float longSide = std::max( size.width, size.height );
					float k        = 2048.0f / longSide;
					it.srcW        = std::max( 1, (int)std::lround( size.width * k ) );
					it.srcH        = std::max( 1, (int)std::lround( size.height * k ) );
				}
				else
				{
					it.srcW = 1000;
					it.srcH = 1414;
				}
				r.items.push_back( std::move( it ) );
			}
			r.ok = true;
			postScan( job.state, std::move( r ) );
			return;
		}

#else
		if( ext == "pdf" )
		{
			r.ok    = false;
			r.error = "This build reads pictures only";
			postScan( job.state, std::move( r ) );
			return;
		}
#endif
		// image folder
		fs::path p( job.path );
		fs::path dir = p.has_extension() ? p.parent_path() : p;
		if( dir.empty() )
			dir = ".";
		std::vector< fs::directory_entry > entries;
		for( auto it = fs::directory_iterator( dir, fs::directory_options::skip_permission_denied, ec );
		     !ec && it != fs::directory_iterator(); it.increment( ec ) )
		{
			if( !it->is_regular_file( ec ) )
				continue;
			std::string path = it->path().string();
			auto e           = extensionOf( path );
			if( !isImageExtension( e ) )
				continue;
			if( !job.extensions.empty() && !hasExt( path, job.extensions ) )
				continue;
			entries.push_back( *it );
		}
		if( ec )
		{
			r.ok    = false;
			r.error = "Cannot read this folder";
			postScan( job.state, std::move( r ) );
			return;
		}
		for( auto& e : entries )
		{
			Item it;
			it.path = e.path().string();
			it.name = e.path().filename().string();
			auto tec = std::error_code{};
			if( auto t = e.last_write_time( tec ); !tec )
				it.mtime = (double)std::chrono::duration_cast< std::chrono::milliseconds >(
				               t.time_since_epoch() )
				               .count() /
				           1000.0;
			if( auto s = e.file_size( tec ); !tec )
				it.bytes = (long long)s;
			int w = 0, h = 0, comp = 0;
			if( stbi_info( it.path.c_str(), &w, &h, &comp ) )
			{
				std::string ex = extensionOf( it.path );
				it.orientation = ( ex == "jpg" || ex == "jpeg" ) ? exifOrientation( it.path ) : 1;
				bool swap      = it.orientation >= 5 && it.orientation <= 8;
				it.srcW        = swap ? h : w;
				it.srcH        = swap ? w : h;
			}
			r.items.push_back( std::move( it ) );
		}
		std::sort( r.items.begin(), r.items.end(),
		           []( const Item& a, const Item& b ) { return a.path < b.path; } );
		if( !job.watch )
			stamps[ job.state.get() ] = { job.path, mtimeOf( dir.string() ) };
		r.ok = true;
		postScan( job.state, std::move( r ) );
	}

	void decode( const Job& job )
	{
		DecodeResult r;
		r.generation = job.generation;
		r.id         = job.item.id();
		r.bucket     = job.longSide;
		r.thumb      = job.thumb;
		r.bgra       = job.item.isPdf;
		r.srcW       = job.item.srcW;
		r.srcH       = job.item.srcH;

#ifndef HS_IMAGE_ONLY
		if( job.item.isPdf )
		{
			std::string err;
			FPDF_DOCUMENT doc = ensurePdf( job.state, job.item.path, err );
			if( !doc )
			{
				r.ok    = false;
				r.error = err;
				postDecode( job.state, std::move( r ) );
				return;
			}
			int pw = job.item.srcW, ph = job.item.srcH;
			if( pw < 1 || ph < 1 )
			{
				pw = 1000;
				ph = 1414;
			}
			int longSide = std::max( 64, job.longSide );
			double k     = (double)longSide / (double)std::max( pw, ph );
			int w        = std::max( 1, (int)std::lround( pw * k ) );
			int h        = std::max( 1, (int)std::lround( ph * k ) );
			std::vector< unsigned char > buf( (size_t)w * h * 4, 255 );
			FPDF_BITMAP bmp = pdfApi().Bitmap_CreateEx( w, h, FPDFBitmap_BGRA, buf.data(), w * 4 );
			if( !bmp )
			{
				r.ok    = false;
				r.error = "Out of memory";
				postDecode( job.state, std::move( r ) );
				return;
			}
			pdfApi().Bitmap_FillRect( bmp, 0, 0, w, h, 0xFFFFFFFF );
			FPDF_PAGE page = pdfApi().LoadPage( doc, job.item.page );
			if( !page )
			{
				pdfApi().Bitmap_Destroy( bmp );
				r.ok    = false;
				r.error = "Cannot open this PDF page";
				postDecode( job.state, std::move( r ) );
				return;
			}
			pdfApi().RenderPageBitmap( bmp, page, 0, 0, w, h, 0, 0 );
			pdfApi().ClosePage( page );
			pdfApi().Bitmap_Destroy( bmp );
			flipRows( buf.data(), w, h, 4 );
			int tl = std::min( 256, std::max( w, h ) );
			int thw = std::max( 1, (int)std::lround( w * (double)tl / std::max( w, h ) ) );
			int thh = std::max( 1, (int)std::lround( h * (double)tl / std::max( w, h ) ) );
			if( thw == w && thh == h )
				r.thumbPixels = buf;
			else
			{
				r.thumbPixels.resize( (size_t)thw * thh * 4 );
				stbir_resize_uint8_linear( buf.data(), w, h, 0, r.thumbPixels.data(), thw, thh, 0, STBIR_RGBA );
			}
			r.thumbW = thw;
			r.thumbH = thh;
			r.bgPixels = blurSmall( r.thumbPixels.data(), thw, thh, std::max( 2, thw / 20 ) );
			r.bgW      = thw;
			r.bgH      = thh;
			r.ok     = true;
			r.w      = w;
			r.h      = h;
			r.pixels = buf;
			postDecode( job.state, std::move( r ) );
			return;
		}

#else
		if( job.item.isPdf )
		{
			r.ok    = false;
			r.error = "This build reads pictures only";
			postDecode( job.state, std::move( r ) );
			return;
		}
#endif
		int w = 0, h = 0, comp = 0;
		unsigned char* data = stbi_load( job.item.path.c_str(), &w, &h, &comp, 4 );
		if( !data )
		{
			r.ok    = false;
			r.error = stbi_failure_reason() ? stbi_failure_reason() : "Cannot decode this picture";
			postDecode( job.state, std::move( r ) );
			return;
		}
		int orient = job.item.orientation ? job.item.orientation : exifOrientation( job.item.path );
		int ow = w, oh = h;
		std::vector< unsigned char > oriented;
		const unsigned char* base = data;
		if( orient != 1 )
		{
			int dw, dh;
			oriented.resize( (size_t)w * h * 4 );
			applyOrientation( data, oriented.data(), w, h, orient, dw, dh );
			ow   = dw;
			oh   = dh;
			base = oriented.data();
		}
		int longSide = std::max( 64, job.longSide );
		double k     = (double)longSide / (double)std::max( ow, oh );
		int tw       = std::max( 1, (int)std::lround( ow * k ) );
		int th       = std::max( 1, (int)std::lround( oh * k ) );
		if( tw > ow && th > oh )
		{
			tw = ow;
			th = oh;
		}
		std::vector< unsigned char > out( (size_t)tw * th * 4 );
		if( tw == ow && th == oh )
			std::memcpy( out.data(), base, out.size() );
		else
			stbir_resize_uint8_linear( base, ow, oh, 0, out.data(), tw, th, 0, STBIR_RGBA );
		stbi_image_free( data );
		flipRows( out.data(), tw, th, 4 );

		int tl = std::min( 256, std::max( tw, th ) );
		int thw = std::max( 1, (int)std::lround( tw * (double)tl / std::max( tw, th ) ) );
		int thh = std::max( 1, (int)std::lround( th * (double)tl / std::max( tw, th ) ) );
		if( thw == tw && thh == th )
			r.thumbPixels = out;
		else
		{
			r.thumbPixels.resize( (size_t)thw * thh * 4 );
			stbir_resize_uint8_linear( out.data(), tw, th, 0, r.thumbPixels.data(), thw, thh, 0, STBIR_RGBA );
		}
		r.thumbW = thw;
		r.thumbH = thh;
		r.bgPixels = blurSmall( r.thumbPixels.data(), thw, thh, std::max( 2, thw / 20 ) );
		r.bgW      = thw;
		r.bgH      = thh;

		r.ok     = true;
		r.w      = tw;
		r.h      = th;
		r.pixels = out;
		postDecode( job.state, std::move( r ) );
	}

	void loop()
	{
		for( ;; )
		{
			Job job;
			{
				std::unique_lock< std::mutex > lk( m );
				cv.wait( lk, [ & ] { return quit || !q.empty(); } );
				if( quit && q.empty() )
					break;
				job = std::move( q.front() );
				q.pop_front();
			}
			if( job.kind == Job::Kind::Close )
			{
#ifndef HS_IMAGE_ONLY
				if( job.rawState )
					closeDoc( job.rawState );
#endif
				continue;
			}
			if( !job.state )
				continue;
			if( job.generation != job.state->generation )
				continue;
			try
			{
				if( job.kind == Job::Kind::Scan )
					scan( job );
				else if( job.kind == Job::Kind::Decode )
					decode( job );
			}
			catch( ... )
			{
				if( job.kind == Job::Kind::Scan )
				{
					ScanResult r;
					r.generation = job.generation;
					r.watch      = job.watch;
					r.path       = job.path;
					r.error      = "Internal error while reading";
					postScan( job.state, std::move( r ) );
				}
				else
				{
					DecodeResult r;
					r.generation = job.generation;
					r.id         = job.item.id();
					r.bucket     = job.longSide;
					r.thumb      = job.thumb;
					r.error      = "Internal error while decoding";
					postDecode( job.state, std::move( r ) );
				}
			}
		}
#ifndef HS_IMAGE_ONLY
		std::vector< State* > all;
		for( auto& kv : docs )
			all.push_back( kv.first );
		for( auto* s : all )
			closeDoc( s );
		if( pdfApi().ready && pdfApi().DestroyLibrary )
			pdfApi().DestroyLibrary();
#endif
	}
};

Worker::Worker() :
	impl( new Impl )
{
	impl->thread = std::thread( [ this ] { impl->loop(); } );
}

Worker::~Worker()
{
	shutdown();
}

Worker& Worker::get()
{
	static Worker w;
	return w;
}

void Worker::submitScan( std::shared_ptr< State > st, int generation, const std::string& path,
                         const std::vector< std::string >& extensions, bool watch )
{
	Job j;
	j.kind       = Job::Kind::Scan;
	j.state      = std::move( st );
	j.generation = generation;
	j.path       = path;
	j.extensions = extensions;
	j.watch      = watch;
	{
		std::lock_guard< std::mutex > lk( impl->m );
		impl->q.push_back( std::move( j ) );
	}
	impl->cv.notify_one();
}

void Worker::submitDecode( std::shared_ptr< State > st, int generation, Item item, int longSide, bool thumb )
{
	Job j;
	j.kind       = Job::Kind::Decode;
	j.state      = std::move( st );
	j.generation = generation;
	j.item       = std::move( item );
	j.longSide   = longSide;
	j.thumb      = thumb;
	{
		std::lock_guard< std::mutex > lk( impl->m );
		impl->q.push_back( std::move( j ) );
	}
	impl->cv.notify_one();
}

void Worker::release( State* state )
{
	if( !state )
		return;
	Job j;
	j.kind     = Job::Kind::Close;
	j.rawState = state;
	{
		std::lock_guard< std::mutex > lk( impl->m );
		impl->q.push_back( std::move( j ) );
	}
	impl->cv.notify_one();
}

void Worker::shutdown()
{
	if( !impl || !impl->thread.joinable() )
		return;
	{
		std::lock_guard< std::mutex > lk( impl->m );
		impl->quit = true;
	}
	impl->cv.notify_all();
	impl->thread.join();
}

} // namespace hs

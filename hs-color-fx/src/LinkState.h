// HS Make Color - shared Link A-D table between the Source and the Effect.
// Both plugins map the same small POSIX shared-memory segment; the Source
// publishes what it is showing and the Effect samples it for Follow A-D.
#pragma once

#include <cstdint>
#include <cstring>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace hs
{
struct LinkSlot
{
	uint32_t seq;
	int32_t style, mode, layout, blurN, palN;
	float pal[ 24 ];
	float phase, blurT;
	float scale, angle, soft, count;
	float centerX, centerY, dirX, dirY, ext, splitX, splitY;
	float bands, blend, gap, tail, pixels, stripPos, stripSize;
	float bright, sat;
	float hueMat[ 9 ];
	float resX, resY;
};

struct LinkTable
{
	uint32_t magic;
	uint32_t version;
	LinkSlot slot[ 4 ];
};

static const uint32_t kLinkMagic = 0x48534D43u; // 'HSMC'

inline LinkTable* linkTable()
{
	static LinkTable* p = nullptr;
	if( p )
		return p;
	const size_t bytes = ( sizeof( LinkTable ) + 4095u ) & ~(size_t)4095u;
	int fd = shm_open( "/hs_make_color_link", O_CREAT | O_RDWR, 0666 );
	if( fd < 0 )
		return nullptr;
	struct stat st{};
	bool needSize = fstat( fd, &st ) != 0 || st.st_size < (off_t)bytes;
	if( needSize && ftruncate( fd, (off_t)bytes ) != 0 )
	{
		close( fd );
		shm_unlink( "/hs_make_color_link" );
		fd = shm_open( "/hs_make_color_link", O_CREAT | O_RDWR, 0666 );
		if( fd < 0 || ftruncate( fd, (off_t)bytes ) != 0 )
		{
			if( fd >= 0 )
				close( fd );
			return nullptr;
		}
	}
	void* m = mmap( nullptr, sizeof( LinkTable ), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0 );
	close( fd );
	if( m == MAP_FAILED )
		return nullptr;
	p = (LinkTable*)m;
	if( p->magic != kLinkMagic )
	{
		p->version = 1;
		p->magic   = kLinkMagic;
	}
	return p;
}

inline void linkPublish( LinkSlot& s, const LinkSlot& v )
{
	uint32_t seq = s.seq;
	s.seq        = seq | 1u; // odd = being written
	__sync_synchronize();
	// copy everything except seq so the odd marker stays in place during the copy
	const size_t off = sizeof( uint32_t );
	std::memcpy( (char*)&s + off, (const char*)&v + off, sizeof( LinkSlot ) - off );
	__sync_synchronize();
	s.seq = ( seq & ~1u ) + 2u;
}

inline bool linkRead( LinkSlot& dst, const LinkSlot& s )
{
	uint32_t a = s.seq;
	if( a == 0u || ( a & 1u ) )
		return false;
	__sync_synchronize();
	dst = s;
	__sync_synchronize();
	uint32_t b = s.seq;
	return a == b && !( b & 1u );
}
} // namespace hs

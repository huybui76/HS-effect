// HS PDF Reader - media worker (images + PDF)
#pragma once

#include <atomic>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace hs
{
enum class MediaKind
{
	Unknown,
	Image,
	Pdf
};

struct Item
{
	std::string path;
	std::string name;
	int page       = 0;
	int srcW       = 0; // displayed size after EXIF orientation
	int srcH       = 0;
	int orientation = 1;
	double mtime   = 0;
	long long bytes = 0;
	bool isPdf     = false;

	std::string id() const;
	float aspect() const
	{
		return ( srcH > 0 ) ? (float)srcW / (float)srcH : 1.0f;
	}
};

struct ScanResult
{
	int generation = 0;
	bool ok        = false;
	bool watch     = false;
	std::string path;
	std::string error;
	std::vector<Item> items;
};

struct DecodeResult
{
	int generation = 0;
	std::string id;
	int bucket     = 0; // requested long side
	int w          = 0;
	int h          = 0;
	int srcW       = 0;
	int srcH       = 0;
	bool bgra      = false;
	bool ok        = false;
	bool thumb     = false;
	std::string error;
	std::vector<unsigned char> pixels;      // full image, RGBA (images) or BGRA (PDF), bottom-left rows
	std::vector<unsigned char> thumbPixels; // 256px preview of the same page
	std::vector<unsigned char> bgPixels;    // small blurred preview for blur-fill
	int thumbW = 0, thumbH = 0;
	int bgW = 0, bgH = 0;
};

struct State
{
	std::mutex m;
	std::deque<ScanResult> scans;
	std::deque<DecodeResult> decoded;
	std::atomic<int> generation{ 0 };
};

class Worker
{
public:
	static Worker& get();

	void submitScan( std::shared_ptr<State> st, int generation, const std::string& path,
	                 const std::vector<std::string>& extensions, bool watch );
	void submitDecode( std::shared_ptr<State> st, int generation, Item item, int longSide, bool thumb );
	void release( State* state );
	void shutdown();

private:
	Worker();
	~Worker();
	Worker( const Worker& ) = delete;
	Worker& operator=( const Worker& ) = delete;

	struct Impl;
	std::unique_ptr< Impl > impl;
};

std::string naturalSortKey( const std::string& name );
int exifOrientation( const std::string& path );
bool isImageExtension( const std::string& ext );
} // namespace hs

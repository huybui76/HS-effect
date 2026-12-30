#pragma once

#include <array>
#include <chrono>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace wiper
{
enum class Direction { Auto, Up, Down, Left, Right, MirrorV, MirrorH };

struct Point { float x, y; };

struct Slice
{
    std::array<Point, 4> corners;
    Direction direction;
    bool tall;
};

struct Sequence
{
    std::string uid;
    std::string name;
    std::vector<std::vector<Slice>> steps;
};

struct ChaserMap
{
    std::vector<Sequence> sequences;
};

std::optional<ChaserMap> LoadChaserMap(const std::filesystem::path& path);
Direction ResolveDirection(const Slice& slice);
Direction TransformDirection(Direction direction, bool swapAxis, bool reverse);

class ChaserReader
{
public:
    bool Refresh(const std::string& explicitPath);
    const ChaserMap& Map() const { return map; }

private:
    std::chrono::steady_clock::time_point nextPoll{};
    std::filesystem::path loadedPath;
    std::filesystem::file_time_type loadedTime{};
    ChaserMap map;
};
}

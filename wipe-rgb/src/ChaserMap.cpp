#include "ChaserMap.h"

#include <libxml/parser.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <map>
#include <memory>
#include <regex>

namespace wiper
{
namespace
{
std::string Attr(xmlNode* node, const char* key)
{
    xmlChar* raw = xmlGetProp(node, BAD_CAST key);
    if (!raw) return {};
    std::string value(reinterpret_cast<const char*>(raw));
    xmlFree(raw);
    return value;
}

bool Named(xmlNode* node, const char* name)
{
    return node && node->type == XML_ELEMENT_NODE && xmlStrEqual(node->name, BAD_CAST name);
}

xmlNode* Child(xmlNode* node, const char* name)
{
    for (auto* child = node ? node->children : nullptr; child; child = child->next)
        if (Named(child, name)) return child;
    return nullptr;
}

using Document = std::unique_ptr<xmlDoc, decltype(&xmlFreeDoc)>;

Document Parse(const std::string& data)
{
    return Document(xmlReadMemory(data.data(), static_cast<int>(data.size()), nullptr, "UTF-8",
                        XML_PARSE_NONET | XML_PARSE_NOERROR | XML_PARSE_NOWARNING), xmlFreeDoc);
}

std::string Read(const std::filesystem::path& path, std::uintmax_t limit)
{
    std::error_code error;
    const auto size = std::filesystem::file_size(path, error);
    if (error || size > limit) return {};
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

double Number(const std::string& text)
{
    char* end = nullptr;
    const double value = std::strtod(text.c_str(), &end);
    return end != text.c_str() && std::isfinite(value) ? value : 0;
}

std::filesystem::path ActiveDocument()
{
    const char* home = std::getenv("HOME");
    if (!home) return {};
    const auto folder = std::filesystem::path(home) / "Documents/Chaser/preferences";
    auto config = Parse(Read(folder / "config.xml", 1024 * 1024));
    const auto* root = config ? xmlDocGetRootElement(config.get()) : nullptr;
    for (auto* value = root ? root->children : nullptr; value; value = value->next)
        if (Named(value, "VALUE") && Attr(value, "name") == "lastUsedFile")
            return Attr(value, "val");
    return {};
}

std::map<std::string, Direction> ReadDirections(std::string& data)
{
    // Chaser uses numeric IDs as XML attribute names in this element.
    static const std::regex element(R"(<sliceDirections\b([^>]*)/>)");
    static const std::regex entry(R"re((\d+)\s*=\s*"(\d{1,4})")re");
    std::smatch match;
    std::map<std::string, Direction> directions;
    if (!std::regex_search(data, match, element)) return directions;
    const auto attributes = match[1].str();
    for (auto item = std::sregex_iterator(attributes.begin(), attributes.end(), entry);
         item != std::sregex_iterator(); ++item)
    {
        const int directionCode = std::stoi((*item)[2].str()) / 100;
        if (directionCode <= static_cast<int>(Direction::MirrorH))
            directions.emplace((*item)[1].str(), static_cast<Direction>(directionCode));
    }
    data.erase(static_cast<std::size_t>(match.position()), static_cast<std::size_t>(match.length()));
    return directions;
}

std::optional<Slice> ReadSlice(xmlNode* node, double width, double height, Direction direction)
{
    auto* input = Child(node, "inputRect");
    if (!input || Attr(node, "enabled") == "0") return std::nullopt;
    static const std::regex number(R"([-+]?(?:\d*\.\d+|\d+\.?)(?:[eE][-+]?\d+)?)");
    const std::string path = Attr(input, "path");
    std::array<double, 8> coordinates{};
    std::size_t count = 0;
    for (auto item = std::sregex_iterator(path.begin(), path.end(), number);
         item != std::sregex_iterator() && count < coordinates.size(); ++item)
        coordinates[count++] = Number(item->str());
    if (count != coordinates.size()) return std::nullopt;

    Slice slice{};
    slice.direction = direction;
    slice.tall = std::hypot(coordinates[6] - coordinates[0], coordinates[7] - coordinates[1])
               >= std::hypot(coordinates[2] - coordinates[0], coordinates[3] - coordinates[1]);
    for (std::size_t i = 0; i < slice.corners.size(); ++i)
        slice.corners[i] = {static_cast<float>(coordinates[2 * i] / width),
                            static_cast<float>(1 - coordinates[2 * i + 1] / height)};
    const auto a = slice.corners[0], b = slice.corners[1], d = slice.corners[3];
    if (std::abs((b.x - a.x) * (d.y - a.y) - (b.y - a.y) * (d.x - a.x)) < 1e-9)
        return std::nullopt;
    return slice;
}
}

std::optional<ChaserMap> LoadChaserMap(const std::filesystem::path& path)
{
    auto data = Read(path, 8 * 1024 * 1024);
    if (data.empty()) return std::nullopt;
    const auto directions = ReadDirections(data);
    auto xml = Parse(data);
    auto* root = xml ? xmlDocGetRootElement(xml.get()) : nullptr;
    auto* screens = Child(root, "screens");
    auto* sequences = Child(root, "sequences");
    if (!Named(root, "Chaser") || !screens || !sequences) return std::nullopt;

    const double width = Number(Attr(screens, "x")), height = Number(Attr(screens, "y"));
    if (width <= 0 || height <= 0) return std::nullopt;

    std::map<std::string, Slice> slices;
    for (auto* screen = screens->children; screen; screen = screen->next)
    {
        if (!Named(screen, "screen") || Attr(screen, "enabled") == "0") continue;
        for (auto* node = screen->children; node; node = node->next)
        {
            if (!Named(node, "slice")) continue;
            auto uid = Attr(node, "uniqueId");
            const auto choice = directions.find(uid);
            if (auto slice = ReadSlice(node, width, height, choice == directions.end()
                    ? Direction::Auto : choice->second))
                slices.emplace(std::move(uid), *slice);
        }
    }

    ChaserMap result;
    for (auto* node = sequences->children; node; node = node->next)
    {
        if (!Named(node, "sequence")) continue;
        Sequence sequence{Attr(node, "uid"), Attr(node, "name"), {}};
        auto* steps = Child(node, "steps");
        if (!steps || sequence.name.empty()) continue;
        for (auto* step = steps->children; step; step = step->next)
        {
            if (!Named(step, "step")) continue;
            const int index = static_cast<int>(std::clamp(Number(Attr(step, "index")), 0.0, 4096.0));
            if (sequence.steps.size() <= static_cast<std::size_t>(index))
                sequence.steps.resize(index + 1);
            for (auto* ref = step->children; ref; ref = ref->next)
            {
                if (!Named(ref, "slice")) continue;
                auto slice = slices.find(Attr(ref, "uniqueId"));
                if (slice != slices.end()) sequence.steps[index].push_back(slice->second);
            }
        }
        if (!sequence.steps.empty()) result.sequences.push_back(std::move(sequence));
    }
    return result;
}

Direction ResolveDirection(const Slice& slice)
{
    if (slice.direction != Direction::Auto) return slice.direction;
    if (slice.tall) return Direction::Up;
    const float center = (slice.corners[0].x + slice.corners[2].x) * 0.5f;
    if (std::abs(center - 0.5f) < 0.001f) return Direction::MirrorH;
    return center < 0.5f ? Direction::Left : Direction::Right;
}

Direction TransformDirection(Direction direction, bool swapAxis, bool reverse)
{
    static constexpr std::array swapped{
        Direction::Auto, Direction::Right, Direction::Left, Direction::Down,
        Direction::Up, Direction::MirrorH, Direction::MirrorV
    };
    static constexpr std::array reversed{
        Direction::Auto, Direction::Down, Direction::Up, Direction::Right,
        Direction::Left, Direction::MirrorV, Direction::MirrorH
    };
    if (swapAxis) direction = swapped[static_cast<int>(direction)];
    if (reverse) direction = reversed[static_cast<int>(direction)];
    return direction;
}

bool ChaserReader::Refresh(const std::string& explicitPath)
{
    const auto now = std::chrono::steady_clock::now();
    if (now < nextPoll) return false;
    nextPoll = now + std::chrono::milliseconds(180);

    const auto path = explicitPath.empty() ? ActiveDocument() : std::filesystem::path(explicitPath);
    if (path.empty()) return false;
    std::error_code error;
    const auto time = std::filesystem::last_write_time(path, error);
    if (error || (path == loadedPath && time == loadedTime)) return false;

    auto candidate = LoadChaserMap(path);
    if (!candidate || candidate->sequences.empty()) return false;
    map = std::move(*candidate);
    loadedPath = path;
    loadedTime = time;
    return true;
}
}

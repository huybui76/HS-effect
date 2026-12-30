#include <FFGLSDK.h>
#include "ChaserMap.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <numeric>
#include <utility>

using namespace ffglqs;
using namespace wiper;

namespace
{
using Clock = std::chrono::steady_clock;
enum Parameter : unsigned
{
    Pattern, MapFile, Drive, Progress, Next, Seconds, Span, Lead, Repeats,
    Curve, Feather, Fit, Heading, Reverse, Alternate, AxisSwap, TrailLength,
    TwoColors, OutHue, OutSat, OutValue, OutAlpha, BackHue, BackSat, BackValue, BackAlpha, AutoReverse
};
enum DriveMode { Timeline, OneShot, FreeRun };

PluginInfo Info()
{
    PluginInfo info("WRGB", "Wipe RGB");
    info.description = "Direction-aware wipes following a local Chaser document.";
    info.about = "Wipe RGB, a standalone FFGL effect for macOS.";
    info.majorVersion = 1;
    info.minorVersion = 6;
    return info;
}

constexpr auto kVertex = R"(
#version 410 core
layout(location = 0) in vec4 vPosition;
layout(location = 1) in vec2 vUV;
uniform vec4 topEdge;
uniform vec4 bottomEdge;
out vec2 localUV;
out vec2 canvasUV;

void main()
{
    localUV = vec2(vUV.x, 1.0 - vUV.y);
    vec2 top = mix(topEdge.xy, topEdge.zw, localUV.x);
    vec2 bottom = mix(bottomEdge.xy, bottomEdge.zw, localUV.x);
    canvasUV = mix(top, bottom, localUV.y);
    gl_Position = vec4(canvasUV * 2.0 - 1.0, 0.0, 1.0);
}
)";

constexpr auto kFragment = R"(
in vec2 localUV;
in vec2 canvasUV;
uniform vec2 maxUV;
uniform float front;
uniform float trailLength;
uniform float featherSize;
uniform int heading;
uniform bool reverseMirror;
uniform bool fitToSlice;
uniform bool customColor;
uniform vec4 wipeColor;
out vec4 color;

void main()
{
    float distanceToStart = localUV.x;
    if (heading == 1) distanceToStart = 1.0 - localUV.y;
    if (heading == 2) distanceToStart = localUV.y;
    if (heading == 3) distanceToStart = 1.0 - localUV.x;
    if (heading == 5) distanceToStart = abs(2.0 * localUV.y - 1.0);
    if (heading == 6) distanceToStart = abs(2.0 * localUV.x - 1.0);
    if (reverseMirror) distanceToStart = 1.0 - distanceToStart;

    float distanceBehind = front - distanceToStart;
    float soft = max(featherSize, max(0.5 * fwidth(distanceToStart), 0.00001));
    // Same head and tail profile as the straight sweep in HS Wipe Pro 1.
    float head = smoothstep(-soft, 0.0, distanceBehind);
    float tail = 1.0 - smoothstep(0.0, trailLength, distanceBehind);
    float mask = head * pow(tail, 0.8);
    if (customColor) mask *= wipeColor.a;
    if (!fitToSlice) {
        color = vec4((customColor ? wipeColor.rgb : vec3(1.0)) * mask, mask);
        return;
    }
    vec2 sampledUV = vec2(localUV.x, 1.0 - localUV.y);
    vec4 pixel = texture(inputTexture, sampledUV * maxUV);
    float opacity = pixel.a * mask;
    color = vec4((customColor ? wipeColor.rgb : pixel.rgb) * opacity, opacity);
}
)";

constexpr auto kCompositeVertex = R"(
#version 410 core
layout(location = 0) in vec4 vPosition;
layout(location = 1) in vec2 vUV;
out vec2 uv;
void main() { gl_Position = vPosition; uv = vUV; }
)";

constexpr auto kCompositeFragment = R"(
#version 410 core
in vec2 uv;
uniform sampler2D image;
uniform sampler2D sourceImage;
uniform vec2 sourceMax;
uniform bool canvasMask;
uniform bool coloredMask;
out vec4 color;
void main()
{
    vec4 pixel = texture(image, uv);
    if (canvasMask) {
        vec4 source = texture(sourceImage, uv * sourceMax);
        if (coloredMask) { color = pixel * source.a; return; }
        float opacity = source.a * pixel.r;
        color = vec4(source.rgb * opacity, opacity);
    } else color = pixel;
}
)";

const Sequence kFallback{
    {}, "Full Canvas", {{Slice{{Point{0, 1}, Point{1, 1}, Point{1, 0}, Point{0, 0}},
                                   Direction::MirrorH, false}}}
};

std::shared_ptr<ParamOption> Choice(const char* name, std::initializer_list<const char*> labels)
{
    std::vector<ParamOption::Option> options;
    for (const char* label : labels)
        options.push_back({label, static_cast<float>(options.size())});
    return ParamOption::Create(name, std::move(options));
}

float Shape(float progress, int curve)
{
    const float p = std::clamp(progress, 0.0f, 1.0f);
    switch (curve)
    {
        case 1: return p * p * (3 - 2 * p);
        case 2: return p * p;
        case 3: return 1 - (1 - p) * (1 - p);
        default: return p;
    }
}
}

class Wiper final : public Effect
{
public:
    Wiper();
    FFResult Init() override;
    void Clean() override;
    FFResult Connect() override;
    FFResult Disconnect() override;
    FFResult SetFloatParameter(unsigned index, float value) override;
    void Update() override;
    FFResult Render(ProcessOpenGLStruct* inputs) override;

private:
    struct Event { std::size_t step; Clock::time_point start; float duration; };
    struct FrameStep { const std::vector<Slice>* slices; std::size_t index; float progress; bool returning = false; };

    void RefreshPatternList(bool notify);
    void UpdateVisibility(bool notify);
    int Option(unsigned index) { return static_cast<int>(GetFloatParameter(index)); }
    const Sequence& CurrentPattern();
    std::vector<FrameStep> Frame(const Sequence& sequence);
    bool PrepareBuffer(GLsizei width, GLsizei height);
    void DrawStep(const FrameStep& step);

    ChaserReader reader;
    std::vector<std::string> patternIds;
    std::deque<Event> events;
    std::size_t nextStep = 0;
    Clock::time_point start = Clock::now();
    GLuint buffer = 0;
    GLuint texture = 0;
    bool maskBuffer = false;
    GLsizei bufferWidth = 0;
    GLsizei bufferHeight = 0;
    ffglex::FFGLShader composite;
};

Wiper::Wiper()
{
    AddParam(Choice("Chase Pattern", {"Full Canvas"}));
    AddParam(ParamText::create("Chaser File"));
    AddParam(Choice("Playback", {"Timeline", "One Shot", "Free Run"}));
    AddParam(Param::Create("Progress", 0.0f));
    AddParam(ParamTrigger::Create("Next Wipe"));
    AddParam(ParamRange::Create("Cycle Seconds", 1.3f, {0.05f, 20.0f}));
    AddParam(ParamRange::Create("Wipe Span", 1.0f, {0.05f, 2.0f}));
    AddParam(Param::Create("Step Lead", 0.0f));
    AddParam(ParamRange::CreateInteger("Repetitions", 1, {1.0f, 16.0f}));
    AddParam(Choice("Edge Curve", {"Linear", "Smooth", "Ease In", "Ease Out"}));
    AddParam(ParamRange::Create("Feather", 0.05f, {0.0f, 0.5f}));
    AddParam(Choice("Slice Sampling", {"Canvas Mask", "Fit in Slice"}));
    AddParam(Choice("Direction Link", {"Chaser", "Up", "Down", "Left", "Right",
                                       "Center Vert", "Center Horiz"}));
    AddParam(ParamBool::Create("Reverse"));
    AddParam(ParamBool::Create("Alternate"));
    AddParam(ParamBool::Create("Swap Axis"));
    AddParam(ParamRange::Create("Trail Length", 0.6f, {0.01f, 1.0f}));

    AddParam(ParamBool::Create("Two Colors"));
    auto color = [this](const std::string& name, float hue, float sat) {
        AddParam(Param::Create(name, FF_TYPE_HUE, hue));
        AddParam(Param::Create(name + " Sat", FF_TYPE_SATURATION, sat));
        AddParam(Param::Create(name + " Bri", FF_TYPE_BRIGHTNESS, 1.f));
        AddParam(Param::Create(name + " Alpha", FF_TYPE_ALPHA, 1.f));
    };
    color("Out Color", 0.05f / 6.f, 1.f);
    color("Return Color", (4.f - 0.295f / 0.86f) / 6.f, 0.86f);
    AddParam(ParamBool::Create("Auto Reverse"));

    if (reader.Refresh({})) RefreshPatternList(false);
    UpdateVisibility(false);
    vertexShaderCode = kVertex;
    SetFragmentShader(kFragment);
}

void Wiper::RefreshPatternList(bool notify)
{
    const auto& sequences = reader.Map().sequences;
    if (sequences.empty()) return;

    auto choice = GetParamOption("Chase Pattern");
    const int previous = Option(Pattern);
    const bool hadSelection = previous >= 0 && static_cast<std::size_t>(previous) < patternIds.size();
    const std::string previousId = hadSelection ? patternIds[previous] : std::string();
    std::vector<std::string> names, ids;
    std::vector<ParamOption::Option> options;
    std::vector<float> values;
    for (const auto& sequence : sequences)
    {
        const auto index = static_cast<float>(names.size());
        names.push_back(sequence.name);
        ids.push_back(sequence.uid);
        values.push_back(index);
        options.push_back({sequence.name, index});
    }
    if (ids == patternIds && std::equal(names.begin(), names.end(), choice->options.begin(),
            [](const auto& name, const auto& item) { return name == item.name; })) return;

    const auto existing = std::find(ids.begin(), ids.end(), previousId);
    const int selected = existing == ids.end() ? 0 : static_cast<int>(existing - ids.begin());
    patternIds = std::move(ids);
    choice->options = std::move(options);
    choice->SetValue(static_cast<float>(selected));
    SetParamElements(Pattern, std::move(names), values, notify);
    if (notify && selected != previous) RaiseParamEvent(Pattern, FF_EVENT_FLAG_VALUE);
    events.clear();
    nextStep = 0;
}

void Wiper::UpdateVisibility(bool notify)
{
    const int mode = Option(Drive);
    SetParamVisibility(Progress, mode == Timeline, notify);
    SetParamVisibility(Next, mode == OneShot, notify);
    SetParamVisibility(Seconds, mode != Timeline, notify);
    SetParamVisibility(Lead, mode != OneShot, notify);
    SetParamVisibility(Repeats, mode != OneShot, notify);
}

FFResult Wiper::SetFloatParameter(unsigned index, float value)
{
    if (index >= params.size() || !std::isfinite(value)) return FF_FAIL;
    if (params[index]->GetType() == FF_TYPE_OPTION)
    {
        const auto& choice = static_cast<const ParamOption&>(*params[index]);
        if (value < 0 || value >= choice.options.size() || value != std::floor(value))
            return FF_FAIL;
    }

    const bool changed = GetFloatParameter(index) != value;
    const auto result = Plugin::SetFloatParameter(index, value);
    if (changed && (index == Drive || index == Pattern))
    {
        Connect();
        if (index == Drive) UpdateVisibility(true);
    }
    return result;
}

FFResult Wiper::Connect()
{
    events.clear();
    nextStep = 0;
    start = Clock::now();
    return FF_SUCCESS;
}

FFResult Wiper::Disconnect()
{
    events.clear();
    return FF_SUCCESS;
}

void Wiper::Update()
{
    if (reader.Refresh(GetParamText("Chaser File")->text)) RefreshPatternList(true);
}

const Sequence& Wiper::CurrentPattern()
{
    const auto& sequences = reader.Map().sequences;
    const auto index = static_cast<std::size_t>(Option(Pattern));
    return index < sequences.size() ? sequences[index] : kFallback;
}

std::vector<Wiper::FrameStep> Wiper::Frame(const Sequence& sequence)
{
    std::vector<FrameStep> frame;
    const auto& steps = sequence.steps;
    if (steps.empty()) return frame;
    const auto now = Clock::now();
    const float seconds = std::max(0.05f, GetFloatParameter(Seconds));
    const float duration = std::clamp(GetFloatParameter(Span), 0.05f, 2.0f);

    const bool bounce = GetFloatParameter(AutoReverse) > 0;
    if (Option(Drive) == OneShot)
    {
        if (GetFloatParameter(Next) > 0)
        {
            if (events.size() == 64) events.pop_front();
            events.push_back({nextStep % steps.size(), now, seconds * duration});
            ++nextStep;
        }
        events.erase(std::remove_if(events.begin(), events.end(), [&](const auto& item) {
            return std::chrono::duration<float>(now - item.start).count() >= item.duration;
        }), events.end());
        for (const auto& event : events)
            if (event.step < steps.size())
            {
                const float phase = std::chrono::duration<float>(now - event.start).count() / event.duration;
                const bool back = bounce && phase >= .5f;
                frame.push_back({&steps[event.step], event.step,
                    bounce ? 2 * phase - float(back) : phase, back});
            }
        return frame;
    }

    const float stride = 1 - 0.95f * std::clamp(GetFloatParameter(Lead), 0.0f, 1.0f);
    const float cycleLength = stride * static_cast<float>(steps.size() - 1) + std::max(1.0f, duration);
    const float rawPhase = Option(Drive) == FreeRun
        ? std::fmod(std::chrono::duration<float>(now - start).count() / seconds, 1.0f)
        : std::clamp(GetFloatParameter(Progress), 0.0f, 1.0f);
    const int repeats = std::clamp(static_cast<int>(std::lround(GetFloatParameter(Repeats))), 1, 16);
    const float phase = rawPhase == 1 ? 1.f : std::fmod(rawPhase * repeats, 1.0f);
    const bool back = bounce && phase >= .5f;
    const float leg = bounce ? 2 * phase - float(back) : phase;
    const float cycle = leg * (bounce ? stride * float(steps.size()-1) + duration : cycleLength);
    for (std::size_t i = 0; i < steps.size(); ++i)
    {
        const float elapsed = cycle - stride * static_cast<float>(i);
        const bool last = i + 1 == steps.size();
        if (elapsed >= 0 && (elapsed < duration || (last && rawPhase == 1 && duration >= 1)))
        {
            const auto index = back ? steps.size()-1-i : i;
            frame.push_back({&steps[index], index, elapsed / duration, back});
        }
    }
    return frame;
}

FFResult Wiper::Init()
{
    return composite.Compile(kCompositeVertex, kCompositeFragment) ? FF_SUCCESS : FF_FAIL;
}

void Wiper::Clean()
{
    composite.FreeGLResources();
    if (buffer) glDeleteFramebuffers(1, &buffer);
    if (texture) glDeleteTextures(1, &texture);
    texture = buffer = 0;
    bufferWidth = bufferHeight = 0;
}

bool Wiper::PrepareBuffer(GLsizei width, GLsizei height)
{
    if (!buffer) glGenFramebuffers(1, &buffer);
    if (!texture)
    {
        glGenTextures(1, &texture);
        ffglex::Scoped2DTextureBinding bind(texture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    if (!buffer || !texture) return false;
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, buffer);
    const bool mask = Option(Fit) == 0 && !Option(TwoColors);
    if (width != bufferWidth || height != bufferHeight || mask != maskBuffer)
    {
        ffglex::Scoped2DTextureBinding bind(texture);
        glTexImage2D(GL_TEXTURE_2D, 0, mask ? GL_R8 : GL_RGBA8, width, height, 0, mask ? GL_RED : GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
        if (glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) return false;
        maskBuffer = mask;
        bufferWidth = width;
        bufferHeight = height;
    }
    return true;
}

void Wiper::DrawStep(const FrameStep& frame)
{
    const bool reverse = ((GetFloatParameter(Reverse) > 0) != frame.returning) !=
                          (GetFloatParameter(Alternate) > 0 && frame.index % 2);
    const bool swap = GetFloatParameter(AxisSwap) > 0;
    const auto localDirection = static_cast<Direction>(Option(Heading));
    const float progress = Shape(frame.progress, Option(Curve));
    if (progress <= 0.0f || progress >= 1.0f) return;
    const float trailLength = std::clamp(GetFloatParameter(TrailLength), 0.01f, 1.0f);
    const float feather = std::clamp(GetFloatParameter(Feather), 0.0f, 0.5f);
    const unsigned base = reverse ? BackHue : OutHue;
    const float hue = GetFloatParameter(base) * 6.f;
    const float sat = GetFloatParameter(base+1);
    const float value = GetFloatParameter(base+2);
    const auto channel = [=](float offset) {
        const float k = std::fmod(hue + offset, 6.f);
        return value * (1.f - sat * std::clamp(std::min(k, 4.f-k), 0.f, 1.f));
    };
    shader.Set("wipeColor", channel(5), channel(3), channel(1), GetFloatParameter(base+3));
    shader.Set("featherSize", feather);
    shader.Set("trailLength", trailLength);
    // The head travels past the far edge until the entire tail has left the slice.
    shader.Set("front", progress * (1 + trailLength + feather));
    for (const auto& slice : *frame.slices)
    {
        const auto direction = TransformDirection(localDirection == Direction::Auto
            ? ResolveDirection(slice) : localDirection, swap, reverse);
        shader.Set("heading", static_cast<int>(direction));
        shader.Set("reverseMirror", reverse &&
            (direction == Direction::MirrorH || direction == Direction::MirrorV) ? 1 : 0);
        const auto& p = slice.corners;
        shader.Set("topEdge", p[0].x, p[0].y, p[1].x, p[1].y);
        shader.Set("bottomEdge", p[3].x, p[3].y, p[2].x, p[2].y);
        quad.Draw();
    }
}

FFResult Wiper::Render(ProcessOpenGLStruct* inputs)
{
    if (!inputs || !inputs->numInputTextures || !inputs->inputTextures[0]) return FF_FAIL;

    GLint viewport[4], framebuffer;
    glGetIntegerv(GL_VIEWPORT, viewport);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &framebuffer);
    if (viewport[2] <= 0 || viewport[3] <= 0) return FF_FAIL;
    const auto steps = Frame(CurrentPattern());
    if (std::none_of(steps.begin(), steps.end(), [](const FrameStep& step) {
        return step.progress > 0 && step.progress < 1 && !step.slices->empty();
    })) {
        const GLfloat empty[4]{};
        glClearBufferfv(GL_COLOR, 0, empty);
        return FF_SUCCESS;
    }
    const double scale = std::min({1.0, 4096.0 / viewport[2], 2160.0 / viewport[3]});
    const auto size = [scale](int n) { return std::max(1, int(std::lround(n * scale))); };
    if (!PrepareBuffer(size(viewport[2]), size(viewport[3])))
    {
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, framebuffer);
        return FF_FAIL;
    }

    GLint sourceRGB, destRGB, sourceAlpha, destAlpha, equationRGB, equationAlpha;
    glGetIntegerv(GL_BLEND_SRC_RGB, &sourceRGB);
    glGetIntegerv(GL_BLEND_DST_RGB, &destRGB);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &sourceAlpha);
    glGetIntegerv(GL_BLEND_DST_ALPHA, &destAlpha);
    glGetIntegerv(GL_BLEND_EQUATION_RGB, &equationRGB);
    glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &equationAlpha);
    const bool blend = glIsEnabled(GL_BLEND);
    const bool scissor = glIsEnabled(GL_SCISSOR_TEST);
    glDisable(GL_SCISSOR_TEST);
    glViewport(0, 0, bufferWidth, bufferHeight);
    const GLfloat clear[4]{};
    glClearBufferfv(GL_COLOR, 0, clear);
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

    ffglex::ScopedSamplerActivation unit(0);
    {
        const auto& input = *inputs->inputTextures[0];
        ffglex::Scoped2DTextureBinding bind(input.Handle);
        const auto maxUV = GetMaxGLTexCoords(input);
        shader.Set("inputTexture", 0);
        shader.Set("maxUV", maxUV.s, maxUV.t);
        shader.Set("fitToSlice", Option(Fit));
        shader.Set("customColor", Option(TwoColors));
        for (const auto& step : steps) DrawStep(step);
    }

    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, framebuffer);
    glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
    if (scissor) glEnable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    {
        ffglex::ScopedShaderBinding bindShader(composite.GetGLID());
        ffglex::Scoped2DTextureBinding bindTexture(texture);
        composite.Set("image", 0);
        composite.Set("canvasMask", Option(Fit) ? 0 : 1);
        composite.Set("coloredMask", Option(TwoColors));
        ffglex::ScopedSamplerActivation sourceUnit(1);
        const auto& input = *inputs->inputTextures[0];
        ffglex::Scoped2DTextureBinding sourceTexture(input.Handle);
        const auto maxUV = GetMaxGLTexCoords(input);
        composite.Set("sourceImage", 1);
        composite.Set("sourceMax", maxUV.s, maxUV.t);
        quad.Draw();
    }
    glBlendEquationSeparate(equationRGB, equationAlpha);
    glBlendFuncSeparate(sourceRGB, destRGB, sourceAlpha, destAlpha);
    if (blend) glEnable(GL_BLEND);
    return FF_SUCCESS;
}

static PluginInstance instance = Effect::CreatePlugin<Wiper>(Info());

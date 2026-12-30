#include <FFGL.h>
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl3.h>
#include <dlfcn.h>

#include <array>
#include <algorithm>
#include <cmath>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <vector>

using Entry = FFMixed (*)(FFUInt32, FFMixed, FFInstanceID);
using namespace std::chrono_literals;
constexpr int kWidth = 320, kHeight = 160;

void Require(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

void WriteMap(const std::filesystem::path& path, int heading)
{
    auto temp = path;
    temp += ".tmp";
    std::ofstream file(temp);
    file << R"(<Chaser><screens x="320" y="160"><screen enabled="1">
<slice uniqueId="1" enabled="1"><inputRect path="m 0 0 l 320 0 320 160 0 160 z"/></slice>
</screen></screens><sequences><sequence name="Full" uid="test"><steps><step index="0">
<slice uniqueId="1"/></step></steps></sequence></sequences><sliceDirections 1=")"
         << heading * 100 << R"("/></Chaser>)";
    file.close();
    std::filesystem::rename(temp, path);
}

int main(int argc, char** argv)
try
{
    Require(argc == 3, "Usage: render <plugin binary> <temporary map path>");
    const CGLPixelFormatAttribute attrs[]{
        kCGLPFAOpenGLProfile, static_cast<CGLPixelFormatAttribute>(kCGLOGLPVersion_GL4_Core),
        static_cast<CGLPixelFormatAttribute>(0)
    };
    CGLPixelFormatObj format{};
    GLint formats{};
    Require(CGLChoosePixelFormat(attrs, &format, &formats) == kCGLNoError, "CGL pixel format");
    CGLContextObj context{};
    Require(CGLCreateContext(format, nullptr, &context) == kCGLNoError, "CGL context");
    CGLDestroyPixelFormat(format);
    CGLSetCurrentContext(context);

    GLuint fbo{};
    std::array<GLuint, 2> textures{};
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glGenTextures(textures.size(), textures.data());
    constexpr std::array<unsigned char, 4> inputColor{80, 144, 220, 255};
    std::vector<unsigned char> pixels(kWidth * kHeight * 4);
    for (std::size_t i = 0; i < pixels.size(); i += inputColor.size())
        std::copy(inputColor.begin(), inputColor.end(), pixels.begin() + i);
    for (unsigned i = 0; i < textures.size(); ++i)
    {
        glBindTexture(GL_TEXTURE_2D, textures[i]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kWidth, kHeight, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                     i == 0 ? pixels.data() : nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, textures[1], 0);
    Require(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE, "framebuffer");
    glViewport(0, 0, kWidth, kHeight);

    void* library = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    if (!library) throw std::runtime_error(dlerror());
    const auto entry = reinterpret_cast<Entry>(dlsym(library, "plugMain"));
    Require(entry != nullptr, "FFGL entry");
    FFGLViewportStruct viewport{0, 0, kWidth, kHeight};
    FFMixed arg{};
    arg.PointerValue = &viewport;
    const FFMixed instance = entry(FF_INSTANTIATE_GL, arg, nullptr);
    Require(instance.PointerValue && instance.UIntValue != FF_FAIL, "GL plugin instantiate");

    auto set = [&](unsigned index, FFMixed value) {
        SetParameterStruct parameter{index, value};
        FFMixed input{};
        input.PointerValue = &parameter;
        Require(entry(FF_SET_PARAMETER, input, instance.PointerValue).UIntValue == FF_SUCCESS,
                "set FFGL parameter");
    };
    auto number = [&](unsigned index, float value) {
        FFMixed arg{};
        std::memcpy(&arg.UIntValue, &value, sizeof(value));
        set(index, arg);
    };
    FFGLTextureStruct video{kWidth, kHeight, kWidth, kHeight, textures[0]};
    auto* input = &video;
    ProcessOpenGLStruct frame{1, &input, fbo};
    auto render = [&] {
        FFMixed arg{};
        arg.PointerValue = &frame;
        Require(entry(FF_PROCESS_OPENGL, arg, instance.PointerValue).UIntValue == FF_SUCCESS,
                "render FFGL frame");
        Require(glGetError() == GL_NO_ERROR, "OpenGL error");
    };
    auto pixel = [](int x, int y) {
        std::array<unsigned char, 4> rgba{};
        glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
        return rgba;
    };
    auto alpha = [&](int x, int y) { return pixel(x, y)[3]; };

    const auto fixture = std::filesystem::path(argv[2]);
    WriteMap(fixture, 6);
    FFMixed path{};
    path.PointerValue = argv[2];
    set(1, path);
    number(3, 0.35f);
    std::this_thread::sleep_for(220ms);
    render();
    const auto head = pixel(251, 80);
    Require(head[3] >= 254, "the wipe head should be fully opaque");
    for (int channel = 0; channel < 3; ++channel)
        Require(std::abs(int(head[channel]) - inputColor[channel]) <= 1,
                "the head should preserve the source color");
    for (const int x : {160, 175, 192, 208, 224, 240, 251, 254, 258, 263})
    {
        const double local = std::abs(2.0 * (x + 0.5) / kWidth - 1.0);
        const double behind = 0.35 * 1.65 - local;
        const auto smooth = [](double t) { t = std::clamp(t, 0.0, 1.0); return t*t*(3-2*t); };
        const double expected = 255 * smooth((behind + 0.05) / 0.05) *
                                std::pow(1.0 - smooth(behind / 0.6), 0.8);
        Require(std::abs(alpha(x, 80) - expected) <= 1.1, "head/soft tail must match HS profile");
        Require(std::abs(int(alpha(x, 80)) - alpha(kWidth-x-1, 80)) <= 1, "mirror asymmetry");
    }
    Require(alpha(20, 80) == 0 && alpha(300, 80) == 0, "the area ahead must stay clear");

    number(3, 0.82f);
    render();
    Require(alpha(160, 80) == 0 && alpha(305, 80) > 40 && alpha(14, 80) > 40,
            "the tail continues beyond the sides after the heads leave");
    number(3, 1.0f);
    render();
    Require(alpha(160, 80) == 0 && alpha(319, 80) == 0, "the entire sweep clears at the end");

    number(17,1); number(26,1);
    for (int fit : {0,1}) {
        number(11,fit);
        number(3,.175f); render();
        Require(pixel(251,80)[0]>=253 && pixel(251,80)[2]<2 && pixel(208,80)[0]<200, "red outward fade");
        number(3,.5f); render();
        for (int x=0;x<320;x++) Require(alpha(x,80)==0, "no tail at turnaround");
        number(3,.675f); render();
        Require(pixel(228,80)[2]>=250 && pixel(228,80)[0]<40 && pixel(280,80)[2]<200, "blue inward fade");
        number(13,1); number(3,.175f); render();
        Require(pixel(228,80)[2]>=250, "manual reverse starts inward");
        number(13,0);
    }
    number(11,0); number(17,0); number(26,0);
    number(16, 0.35f);
    number(3, 0.4f);
    render();
    Require(alpha(160, 80) == 0 && alpha(223, 80) > 130 && alpha(270, 80) == 0,
            "shorter trail narrows the moving gradient");
    number(16, 0.6f);
    number(3, 0.2f);

    struct Probe { int heading, litX, litY, darkX, darkY; };
    for (const auto test : std::array<Probe, 5>{{
        {1, 160, 20, 160, 140}, {2, 160, 140, 160, 20}, {3, 300, 80, 20, 80},
        {4, 20, 80, 300, 80}, {5, 30, 88, 30, 140}
    }})
    {
        WriteMap(fixture, test.heading);
        std::this_thread::sleep_for(220ms);
        render();
        std::cout << "Reload direction " << test.heading << ": "
                  << int(alpha(test.litX, test.litY)) << ", "
                  << int(alpha(test.darkX, test.darkY)) << '\n';
        Require(alpha(test.litX, test.litY) > 150 && alpha(test.darkX, test.darkY) < 10,
                "Chaser direction edits must affect a live instance");
    }
    number(15, 1);
    render();
    Require(alpha(175, 140) > 150 && alpha(20, 80) < 10, "swap mirror axes");
    number(15, 0);
    number(13, 1);
    render();
    Require(alpha(160, 150) > 150 && alpha(160, 80) < 10, "reverse mirrored direction");
    number(13, 0);

    number(2, 1);
    number(5, 0.2f);
    render();
    Require(alpha(160, 80) == 0, "one shot is clear before trigger");
    number(4, 1);
    render();
    std::this_thread::sleep_for(70ms);
    render();
    Require(alpha(160, 112) > 35, "one shot expands after trigger");
    std::this_thread::sleep_for(150ms);
    render();
    Require(alpha(160, 80) == 0, "one shot clears once finished");

    entry(FF_DEINSTANTIATE_GL, {}, instance.PointerValue);
    glDeleteTextures(textures.size(), textures.data());
    glDeleteFramebuffers(1, &fbo);
    dlclose(library);
    CGLSetCurrentContext(nullptr);
    CGLDestroyContext(context);
    std::cout << "Passed HS head/color profile, trailing fade, direction reload, reverse, swap and trigger.\n";
    return 0;
}
catch (const std::exception& error)
{
    std::cerr << error.what() << "\n";
    return 1;
}

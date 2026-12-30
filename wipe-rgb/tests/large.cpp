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
constexpr int kWidth = 8956, kHeight = 2142;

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

    for(int mode : {0,1,0}) {
        number(11, float(mode));
        render(); glFinish();
        auto start = std::chrono::steady_clock::now();
        for (int i=0;i<60;i++) { number(3, .22f + .005f*i); render(); }
        glFinish();
        double ms = std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()/60;
        std::cout << mode << " ms/frame " << ms << std::endl;
        for(int x=0;x<4478;x+=103){
            auto p=pixel(x,1071);
            Require(std::abs(int(p[3])-alpha(8955-x,1071))<=2,"asymmetric");
            Require(std::abs(p[0]-80*p[3]/255.)<=2,"RGB fade");
        }
        Require(alpha(680,1071)>180 && alpha(4478,1071)==0,"outward wipe");
    }
    entry(FF_DEINSTANTIATE_GL, {}, instance.PointerValue);
    glDeleteTextures(textures.size(), textures.data());
    glDeleteFramebuffers(1, &fbo);
    dlclose(library);
    CGLSetCurrentContext(nullptr);
    CGLDestroyContext(context);
    std::cout << "Passed large composition checks.\n";
    return 0;
}
catch (const std::exception& error)
{
    std::cerr << error.what() << "\n";
    return 1;
}

#include <AudioToolbox/AudioToolbox.h>
#include <CoreFoundation/CoreFoundation.h>

#include <cstdio>
#include <cstring>
#include <memory>
#include <type_traits>

namespace
{
int reportError(const char* operation, OSStatus status)
{
    std::fprintf(stderr, "%s failed (OSStatus %d)\n", operation, static_cast<int>(status));
    return 1;
}
} // namespace

int main(int argc, char** argv)
{
    if (argc != 2)
        return reportError("Expected the path to the built AU bundle", -1);

    const auto* path = reinterpret_cast<const UInt8*>(argv[1]);
    auto url = CFURLCreateFromFileSystemRepresentation(nullptr, path, std::strlen(argv[1]), true);
    if (url == nullptr)
        return reportError("Open AU bundle path", -1);

    std::unique_ptr<std::remove_pointer_t<CFBundleRef>, decltype(&CFRelease)> bundle(CFBundleCreate(nullptr, url),
                                                                                     &CFRelease);
    CFRelease(url);
    if (bundle == nullptr)
        return reportError("Open AU bundle", -1);

    auto components =
        static_cast<CFArrayRef>(CFBundleGetValueForInfoDictionaryKey(bundle.get(), CFSTR("AudioComponents")));
    if (components == nullptr || CFArrayGetCount(components) != 1)
        return reportError("Read AU components from Info.plist", -1);

    auto info = static_cast<CFDictionaryRef>(CFArrayGetValueAtIndex(components, 0));
    auto factoryName = static_cast<CFStringRef>(CFDictionaryGetValue(info, CFSTR("factoryFunction")));
    if (factoryName == nullptr)
        return reportError("Read AU factory name", -1);

    auto factory =
        reinterpret_cast<AudioComponentFactoryFunction>(CFBundleGetFunctionPointerForName(bundle.get(), factoryName));
    if (factory == nullptr)
        return reportError("Load AU factory", -1);

    // The AU subtype is Hrb2 and the manufacturer is LDSP.
    AudioComponentDescription description{kAudioUnitType_Effect, 0x48726232, 0x4c445350, 0, 0};
    auto component = AudioComponentRegister(&description, CFSTR("Rebirberator 2 Smoke Test"), 1, factory);
    if (component == nullptr)
        return reportError("Register AU in test process", -1);

    AudioComponentInstance instance = nullptr;
    auto status = AudioComponentInstanceNew(component, &instance);
    if (status != noErr)
        return reportError("Instantiate AU", status);

    status = AudioUnitInitialize(instance);
    if (status != noErr)
    {
        AudioComponentInstanceDispose(instance);
        return reportError("Initialize AU", status);
    }

    status = AudioUnitUninitialize(instance);
    const auto disposeStatus = AudioComponentInstanceDispose(instance);
    if (status != noErr)
        return reportError("Uninitialize AU", status);
    if (disposeStatus != noErr)
        return reportError("Dispose AU", disposeStatus);

    std::puts("Rebirberator 2 AU loaded and initialized.");
    return 0;
}

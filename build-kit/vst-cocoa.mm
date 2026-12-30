// Build on macOS:
// clang++ -std=c++17 -O2 -I "$VST3_SDK" vst-cocoa.mm -framework Cocoa -framework QuartzCore -o vst-cocoa
// ./vst-cocoa /absolute/path/to/Atlas.vst3       (150-device bundle)
// ./vst-cocoa /absolute/path/to/single.vst3 42   (single device, 1..150)
// Does not activate the application, show a window, or require an audio device.
#import <Cocoa/Cocoa.h>
#import <QuartzCore/QuartzCore.h>
#include "pluginterfaces/base/ipluginbase.h"
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace Steinberg;
using namespace Steinberg::Vst;
static int device;
#define REQUIRE(cond) do { if (!(cond)) { \
    std::fprintf(stderr, "FAIL Atlas %03d at line %d: %s\n", device, __LINE__, #cond); \
    std::exit(1); \
} } while(false)

struct Host final : IComponentHandler, IPlugFrame {
    uint32 refs = 1;
    int active = -1;
    int edits = 0;
    ParamID lastParam = 0;
    double lastValue = 0;
    tresult PLUGIN_API queryInterface(const TUID iid, void** out) override {
        if (!std::memcmp(iid, IComponentHandler_iid, 16) || !std::memcmp(iid, FUnknown_iid, 16))
            *out = static_cast<IComponentHandler*>(this);
        else if (!std::memcmp(iid, IPlugFrame_iid, 16))
            *out = static_cast<IPlugFrame*>(this);
        else {
            *out = nullptr;
            return kNoInterface;
        }
        addRef();
        return kResultOk;
    }
    uint32 PLUGIN_API addRef() override { return ++refs; }
    uint32 PLUGIN_API release() override { REQUIRE(refs > 1); return --refs; }
    tresult PLUGIN_API beginEdit(ParamID p) override {
        REQUIRE([NSThread isMainThread] && active == -1);
        active = static_cast<int>(p);
        return kResultOk;
    }
    tresult PLUGIN_API performEdit(ParamID p, ParamValue v) override {
        REQUIRE([NSThread isMainThread] && static_cast<int>(p) == active && v >= 0 && v <= 1);
        lastParam = p;
        lastValue = v;
        ++edits;
        return kResultOk;
    }
    tresult PLUGIN_API endEdit(ParamID p) override {
        REQUIRE([NSThread isMainThread] && static_cast<int>(p) == active);
        active = -1;
        return kResultOk;
    }
    tresult PLUGIN_API restartComponent(int32) override { return kResultOk; }
    tresult PLUGIN_API resizeView(IPlugView*, ViewRect*) override { return kResultFalse; }
};

static void mouse(NSView* child, NSEventType type, int x, int y, bool fine = false) {
    NSPoint local = NSMakePoint(x, [child isFlipped] ? y : NSHeight([child bounds]) - y);
    NSPoint location = [child convertPoint:local toView:nil];
    static NSInteger serial = 0;
    NSEventModifierFlags flags = fine ? NSEventModifierFlagShift : static_cast<NSEventModifierFlags>(0);
    NSEvent* event = [NSEvent mouseEventWithType:type location:location modifierFlags:flags
        timestamp:[[NSProcessInfo processInfo] systemUptime] windowNumber:[[child window] windowNumber]
        context:nil eventNumber:++serial clickCount:1 pressure:1.0];
    REQUIRE(event != nil);
    switch (type) {
        case NSEventTypeMouseMoved: [child mouseMoved:event]; break;
        case NSEventTypeLeftMouseDown: [child mouseDown:event]; break;
        case NSEventTypeLeftMouseDragged: [child mouseDragged:event]; break;
        case NSEventTypeLeftMouseUp: [child mouseUp:event]; break;
        case NSEventTypeRightMouseDown: [child rightMouseDown:event]; break;
        default: REQUIRE(false);
    }
}

static void checkEditor(IPluginFactory* factory, int index, NSView* parent) {
    PClassInfo info{};
    REQUIRE(factory->getClassInfo(index, &info) == kResultOk);
    const TUID expected = INLINE_UID(0x41544C53, 0x53544552, 0x454F3031, (0x00010000 | device));
    REQUIRE(!std::memcmp(info.cid, expected, sizeof(TUID)));
    Host host;
    void* obj = nullptr;
    REQUIRE(factory->createInstance(info.cid, IComponent_iid, &obj) == kResultOk && obj);
    auto component = static_cast<IComponent*>(obj);
    REQUIRE(component->initialize(static_cast<IComponentHandler*>(&host)) == kResultOk);
    obj = nullptr;
    REQUIRE(component->queryInterface(IEditController_iid, &obj) == kResultOk && obj);
    auto controller = static_cast<IEditController*>(obj);
    REQUIRE(controller->setComponentHandler(&host) == kResultOk);
    auto view = controller->createView(ViewType::kEditor);
    REQUIRE(view && view->isPlatformTypeSupported(kPlatformTypeNSView) == kResultTrue);
    REQUIRE(view->isPlatformTypeSupported("X11EmbedWindowID") == kResultFalse);
    REQUIRE(view->setFrame(&host) == kResultOk);
    ViewRect rect{};
    REQUIRE(view->getSize(&rect) == kResultOk && rect.getWidth() == 752 && rect.getHeight() == 346);
    REQUIRE(view->canResize() == kResultFalse && view->onSize(&rect) == kResultOk);
    REQUIRE(view->attached(nullptr, kPlatformTypeNSView) == kResultFalse);
    REQUIRE([[parent subviews] count] == 0);
    auto attach = [&] {
        REQUIRE(view->attached((void*)parent, kPlatformTypeNSView) == kResultOk);
        REQUIRE([[parent subviews] count] == 1);
        NSView* child = [[parent subviews] firstObject];
        REQUIRE(![child isHidden] && NSWidth([child bounds]) == 752 && NSHeight([child bounds]) == 346);
        REQUIRE([child wantsLayer] && [[child layer] contents]);
        return child;
    };
    NSView* child = attach();
    REQUIRE(view->attached((void*)parent, kPlatformTypeNSView) == kResultFalse);
    auto value = [&](ParamID p) {return controller->getParamNormalized(p);};
    auto near = [](double a, double b) {return std::abs(a-b) < 0.00001;};
    mouse(child, NSEventTypeMouseMoved, 716, 18);
    REQUIRE(value(5) == 0 && host.edits == 0);
    for (int i = 0; i < 2; ++i) {
        mouse(child, NSEventTypeLeftMouseDown, 716, 18);
        mouse(child, NSEventTypeLeftMouseUp, 716, 18);
        REQUIRE(value(5) == 1-i && host.lastParam == 5 && host.lastValue == value(5));
    }
    double before = value(0);
    int sign = before > 0.5 ? -1 : 1;
    mouse(child, NSEventTypeLeftMouseDown, 356, 252);
    mouse(child, NSEventTypeLeftMouseDragged, 356, 252 - sign*24, true);
    REQUIRE(near(value(0),before + sign*24./1200.));
    mouse(child, NSEventTypeLeftMouseDragged, 356, 252 - sign*24);
    mouse(child, NSEventTypeLeftMouseUp, 356, 252 - sign*24);
    REQUIRE(near(value(0),before + sign*24./158.) && host.lastParam == 0 && host.active == -1);
    mouse(child, NSEventTypeRightMouseDown, 356, 252);
    REQUIRE(near(value(0),before));
    double root = value(12);
    mouse(child, NSEventTypeMouseMoved, 470, 330);
    sign = root > 0.5 ? -1 : 1;
    REQUIRE(view->onWheel(sign) == kResultTrue && near(value(12),root + sign/127.));
    mouse(child, NSEventTypeRightMouseDown, 470, 330);
    REQUIRE(near(value(12), root) && host.active == -1 && host.edits >= 7);
    // Host automation must repaint without mouse events or an X11 run loop.
    id old = [[[child layer] contents] retain];
    REQUIRE(controller->setParamNormalized(5,1) == kResultOk);
    [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.075]];
    REQUIRE([[child layer] contents] && [[child layer] contents] != old);
    [old release];
    REQUIRE(controller->setParamNormalized(5,0) == kResultOk);
    REQUIRE(view->removed() == kResultOk && [[parent subviews] count] == 0);
    attach();
    REQUIRE(view->removed() == kResultOk && [[parent subviews] count] == 0);
    REQUIRE(view->setFrame(nullptr) == kResultOk);
    view->release();
    REQUIRE(controller->setComponentHandler(nullptr) == kResultOk);
    controller->release();
    REQUIRE(component->terminate() == kResultOk);
    component->release();
    REQUIRE(host.refs == 1);
    std::printf("PASS %03d Cocoa VST3 NSView edits=%d %s\n", device, host.edits, info.name);
    std::fflush(stdout);
}

int main(int argc, char** argv) {
    @autoreleasepool {
        REQUIRE(argc == 2 || argc == 3);
        const int single = argc == 3 ? std::atoi(argv[2]) : 0;
        REQUIRE(argc == 2 || (single >= 1 && single <= 150));
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyProhibited];
        NSURL* url = [NSURL fileURLWithPath:[NSString stringWithUTF8String:argv[1]] isDirectory:YES];
        CFBundleRef bundle = CFBundleCreate(nullptr, (CFURLRef)url);
        REQUIRE(bundle && CFBundleLoadExecutable(bundle));
        auto entry = reinterpret_cast<bool (*)(CFBundleRef)>(CFBundleGetFunctionPointerForName(bundle, CFSTR("bundleEntry")));
        auto leave = reinterpret_cast<bool (*)()>(CFBundleGetFunctionPointerForName(bundle, CFSTR("bundleExit")));
        auto factoryFunc = reinterpret_cast<IPluginFactory* (*)()>(CFBundleGetFunctionPointerForName(bundle, CFSTR("GetPluginFactory")));
        REQUIRE(entry && leave && factoryFunc && entry(bundle));
        auto factory = factoryFunc();
        REQUIRE(factory && factory->countClasses() == (single ? 1 : 150));
        NSWindow* window = [[NSWindow alloc] initWithContentRect:NSMakeRect(-2048,-2048,752,346)
            styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO];
        [window setReleasedWhenClosed:NO];
        REQUIRE([window contentView]);
        for (int i=0; i < factory->countClasses(); ++i) {
            @autoreleasepool {
                device = single ? single : i+1;
                checkEditor(factory, i, [window contentView]);
            }
        }
        [window close];
        [window release];
        factory->release();
        REQUIRE(leave());
        CFRelease(bundle);
    }
    return 0;
}

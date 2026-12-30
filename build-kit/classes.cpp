// Linux VST3 class inventory. Compare the output from one suite with the
// concatenated output from its individual bundles in numeric order.
#include "pluginterfaces/base/ipluginbase.h"
#include <cstdio>
#include <dlfcn.h>

using namespace Steinberg;

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    for (int i = 1; i < argc; ++i) {
        void *module = dlopen(argv[i], RTLD_NOW | RTLD_LOCAL);
        if (!module) {
            std::fprintf(stderr, "%s\n", dlerror());
            return 1;
        }
        auto enter = reinterpret_cast<bool (*)(void *)>(dlsym(module, "ModuleEntry"));
        auto leave = reinterpret_cast<bool (*)()>(dlsym(module, "ModuleExit"));
        auto get = reinterpret_cast<IPluginFactory *(*)()>(dlsym(module, "GetPluginFactory"));
        if (!enter || !leave || !get || !enter(module)) return 1;
        IPluginFactory *factory = get();
        if (!factory || factory->countClasses() < 1) return 1;
        for (int32 n = 0; n < factory->countClasses(); ++n) {
            PClassInfo info{};
            if (factory->getClassInfo(n, &info) != kResultOk) return 1;
            for (unsigned char c : info.cid) std::printf("%02x", unsigned(c));
            std::printf("\t%.*s\n", int(sizeof info.name), info.name);
        }
        factory->release();
        if (!leave() || dlclose(module)) return 1;
    }
}

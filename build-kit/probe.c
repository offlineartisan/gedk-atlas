// cc -std=c11 -O2 probe.c -o probe -lm -ldl  (omit -ldl on macOS)
// cc -std=c11 -O2 -DATLAS_GUI probe.c -o probe-x11 -lm -ldl -lX11
// xvfb-run -a -s "-screen 0 1024x768x24" ./probe-x11 /absolute/path/to/atlas.clap 1
// clang -x objective-c -std=c11 -O2 -DATLAS_GUI probe.c -o probe-cocoa -framework Cocoa -framework QuartzCore -lm
// ./probe /absolute/path/to/binary 1 [version]
// Use Contents/MacOS/<executable> on macOS. One process per library.
#include <dlfcn.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __APPLE__
#define API "cocoa"
#else
#define API "x11"
#endif
#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "FAIL %s at line %d: %s\n",argv[1], __LINE__, #expr); return 1; } } while (0)

// Minimal prefixes of the CLAP v1 ABI. No SDK or platform headers required.
typedef uint32_t U;
typedef struct { U major, minor, revision; } Version;
typedef struct { Version version; bool (*init)(const char*); void (*deinit)(void); const void* (*factory)(const char*); } Entry;
typedef struct { Version abi; const char *id, *name, *vendor, *url, *manual, *support, *version, *description, *const *features; } Desc;
typedef const struct Host H;
struct Host {
    Version version; void *data; const char *name, *vendor, *url, *release;
    const void* (*ext)(H*,const char*);
    void (*restart)(H*), (*process)(H*), (*callback)(H*);
};
typedef struct { U size,time; uint16_t space,type; U flags; } Header;
typedef struct { Header header; uint16_t port; uint8_t data[3]; } Midi;
typedef struct { Header header; U id; void *cookie; int32_t note; int16_t port,channel,key; double value; } Change;
typedef const struct Inputs I;
struct Inputs { void *ctx; U (*count)(I*); const Header *(*get)(I*,U); };
typedef const struct Outputs O;
struct Outputs { void *ctx; bool (*push)(O*,const Header*); };
typedef struct { float **f; double **d; U channels, latency; uint64_t mask; } Buffer;
typedef struct { int64_t time; U frames; const void *transport; const Buffer *in; Buffer *out; U nin,nout; I *input; O *output; } Process;
typedef const struct Plugin P;
struct Plugin {
    const Desc *desc; void *data;
    bool (*init)(P*); void (*destroy)(P*);
    bool (*activate)(P*,double,U,U); void (*deactivate)(P*);
    bool (*start)(P*); void (*stop)(P*), (*reset)(P*);
    int32_t (*process)(P*,const Process*);
    const void *(*ext)(P*,const char*);
};
typedef const struct Factory F;
struct Factory { U (*count)(F*); const Desc *(*desc)(F*,U); P *(*create)(F*,H*,const char*); };
typedef struct { U id; char name[256]; U flags,channels; const char *type; U pair; } AudioPort;
typedef struct { U id,supported,preferred; char name[256]; } NotePort;
typedef struct { U (*count)(P*,bool); bool (*get)(P*,U,bool,AudioPort*); } Audio;
typedef struct { U (*count)(P*,bool); bool (*get)(P*,U,bool,NotePort*); } Notes;
typedef struct { U id,flags; void *cookie; char name[256],module[1024]; double min,max,def; } Param;
typedef struct {
    U (*count)(P*); bool (*info)(P*,U,Param*), (*value)(P*,U,double*);
    bool (*text)(P*,U,double,char*,U), (*parse)(P*,U,const char*,double*);
    void (*flush)(P*,I*,O*);
} Params;
typedef const struct Reader R;
struct Reader { void *ctx; int64_t (*read)(R*,void*,uint64_t); };
typedef const struct Writer W;
struct Writer { void *ctx; int64_t (*write)(W*,const void*,uint64_t); };
typedef struct { bool (*save)(P*,W*), (*load)(P*,R*); } State;
typedef struct { const char *api; union { uint64_t x11; void *cocoa; } handle; } ClapWindow;
typedef struct {
    bool (*supported)(P*,const char*,bool), (*preferred)(P*,const char**,bool*), (*create)(P*,const char*,bool);
    void (*destroy)(P*); bool (*scale)(P*,double), (*size)(P*,U*,U*);
    bool (*resizable)(P*), (*hints)(P*,void*), (*adjust)(P*,U*,U*), (*set_size)(P*,U,U);
    bool (*parent)(P*,const ClapWindow*), (*transient)(P*,const ClapWindow*);
    void (*title)(P*,const char*);
    bool (*show)(P*), (*hide)(P*);
} Gui;

#ifdef ATLAS_GUI
#ifdef __APPLE__
#import <Cocoa/Cocoa.h>
#import <QuartzCore/QuartzCore.h>
#else
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#endif

typedef struct { void (*tick)(P*,U); } PluginTimer;
typedef struct { bool (*start)(H*,U,U*), (*cancel)(H*,U); } HostTimer;
static U timer_id;
static bool start_timer(H *h,U period,U *out) {
    (void)h;
    if (!period || !out || timer_id) return false;
    *out=timer_id=73;
    return true;
}
static bool cancel_timer(H *h,U timer) {
    (void)h;
    if (!timer_id || timer_id!=timer) return false;
    timer_id=0;
    return true;
}
static const void *host_ext(H *h,const char *name) {
    (void)h;
    static const HostTimer timer={start_timer,cancel_timer};
    return !strcmp(name,"clap.timer-support") ? &timer : NULL;
}
enum Gesture { Hover, Press, Drag, Release, WheelUp, WheelDown, RightDown, RightUp };
typedef struct {
    P *p;
    const PluginTimer *timer;
#ifdef __APPLE__
    NSWindow *window;
    NSView *child;
#else
    Display *display;
    Window parent,child;
#endif
} Surface;

#ifdef __APPLE__
// AppKit's public mouse-event factory excludes scroll events. Supply wheel
// delta and forward window, coordinates and modifiers to a real mouse event.
@interface AtlasWheel : NSProxy { @public NSEvent *base; CGFloat step; }
@end
@implementation AtlasWheel
- (NSEventType)type { return NSEventTypeScrollWheel; }
- (NSPoint)locationInWindow { return [base locationInWindow]; }
- (NSEventModifierFlags)modifierFlags { return [base modifierFlags]; }
- (CGFloat)deltaY { return step; }
- (CGFloat)scrollingDeltaY { return step; }
- (BOOL)hasPreciseScrollingDeltas { return NO; }
- (NSMethodSignature *)methodSignatureForSelector:(SEL)s { return [base methodSignatureForSelector:s]; }
- (void)forwardInvocation:(NSInvocation *)inv { [inv invokeWithTarget:base]; }
@end
static bool send_input(Surface *s, enum Gesture action,int x,int y) {
    NSView *child=s->child;
    NSPoint point=NSMakePoint(x,[child isFlipped] ? y : NSHeight([child bounds])-y);
    point=[child convertPoint:point toView:nil];
    const NSEventType types[] = {
        NSEventTypeMouseMoved, NSEventTypeLeftMouseDown, NSEventTypeLeftMouseDragged,
        NSEventTypeLeftMouseUp, NSEventTypeMouseMoved, NSEventTypeMouseMoved,
        NSEventTypeRightMouseDown, NSEventTypeRightMouseUp
    };
    static NSInteger serial;
    NSEvent *e=[NSEvent mouseEventWithType:types[action] location:point modifierFlags:0
        timestamp:[[NSProcessInfo processInfo] systemUptime] windowNumber:[s->window windowNumber]
        context:nil eventNumber:++serial clickCount:1 pressure:action==Release ? 0.0 : 1.0];
    if (!e) return false;
    switch (action) {
        case Hover: [child mouseMoved:e]; break;
        case Press: [child mouseDown:e]; break;
        case Drag: [child mouseDragged:e]; break;
        case Release: [child mouseUp:e]; break;
        case RightDown: [child rightMouseDown:e]; break;
        case RightUp: [child rightMouseUp:e]; break;
        case WheelUp: case WheelDown: {
            AtlasWheel *wheel=[AtlasWheel alloc];
            wheel->base=e;
            wheel->step=action==WheelUp ? 1.0 : -1.0;
            [child scrollWheel:(NSEvent *)wheel];
            [wheel release];
            break;
        }
    }
    return true;
}
#else
static bool send_input(Surface *s,enum Gesture action,int x,int y) {
    Display *d=s->display;
    XEvent ev={0};
    long mask;
    if (action==Hover || action==Drag) {
        mask=PointerMotionMask;
        ev.xmotion=(XMotionEvent){.type=MotionNotify,.display=d,.window=s->child,
            .root=DefaultRootWindow(d),.x=x,.y=y,.x_root=x,.y_root=y,
            .state=action==Drag ? Button1Mask : 0,.same_screen=True};
    } else {
        bool up=(action==Release || action==RightUp);
        mask=up ? ButtonReleaseMask : ButtonPressMask;
        unsigned button=(action==RightDown || action==RightUp) ? 3 :
            action==WheelUp ? 4 : action==WheelDown ? 5 : 1;
        ev.xbutton=(XButtonEvent){.type=up ? ButtonRelease : ButtonPress,
            .display=d,.window=s->child,.root=DefaultRootWindow(d),
            .x=x,.y=y,.x_root=x,.y_root=y,.button=button,
            .state=up ? (button==3 ? Button3Mask : Button1Mask) : 0,.same_screen=True};
    }
    if (!XSendEvent(d,s->child,False,mask,&ev)) return false;
    if (action==WheelUp || action==WheelDown) {
        ev.xbutton.type=ButtonRelease;
        ev.xbutton.state=action==WheelUp ? Button4Mask : Button5Mask;
        if (!XSendEvent(d,s->child,False,ButtonReleaseMask,&ev)) return false;
    }
    XSync(d,False);
    s->timer->tick(s->p,timer_id);
    return true;
}
#endif

static int native_test(P *p,const Gui *gui,const Params *params,char **argv) {
    Surface s={.p=p,.timer=p->ext(p,"clap.timer-support")};
    CHECK(gui->parent && gui->show && gui->hide);
    ClapWindow parent={.api=API};
#ifdef __APPLE__
    s.window=[[NSWindow alloc] initWithContentRect:NSMakeRect(-2048,-2048,752,346)
        styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO];
    [s.window setReleasedWhenClosed:NO];
    [s.window setAcceptsMouseMovedEvents:YES];
    NSView *root=[s.window contentView];
    CHECK(root && ![[root subviews] count]);
    parent.handle.cocoa=(void *)root;
#else
    Display *d=s.display=XOpenDisplay(NULL);
    CHECK(d);
    s.parent=XCreateSimpleWindow(d,DefaultRootWindow(d),0,0,752,346,0,0,0);
    XMapWindow(d,s.parent);
    XSync(d,False);
    parent.handle.x11=s.parent;
#endif
    CHECK(gui->parent(p,&parent) && gui->show(p));
#ifdef __APPLE__
    // Cocoa owns its NSTimer and handles mouse events synchronously.
    [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.025]];
    CHECK([[root subviews] count]==1);
    s.child=[[root subviews] firstObject];
    CHECK(![s.child isHidden] && NSWidth([s.child bounds])==752 && NSHeight([s.child bounds])==346);
    CHECK([s.child wantsLayer] && [[s.child layer] contents]);
#else
    CHECK(timer_id && s.timer && s.timer->tick);
    s.timer->tick(p,timer_id);
    Window root,owner,*children=NULL;
    unsigned nchildren;
    CHECK(XQueryTree(d,s.parent,&root,&owner,&children,&nchildren) && nchildren==1);
    s.child=children[0];
    XFree(children);
    XWindowAttributes attr;
    CHECK(XGetWindowAttributes(d,s.child,&attr) && attr.map_state==IsViewable && attr.width==752 && attr.height==346);
    XImage *img=XGetImage(d,s.child,0,0,512,320,AllPlanes,ZPixmap);
    CHECK(img);
    bool painted=false;
    for (int y=1;y<img->height && !painted;y+=5)
        for (int x=1;x<img->width;x+=5)
            if (XGetPixel(img,x,y)!=XGetPixel(img,0,0)) { painted=true; break; }
    XDestroyImage(img);
    CHECK(painted);
#endif
    double before,v,after;
    CHECK(params->value(p,5,&before) && before==0);
    CHECK(send_input(&s,Hover,716,18) && params->value(p,5,&v) && v==before);
    for (int i=0;i<2;++i) {
        CHECK(send_input(&s,Press,716,18));
        CHECK(send_input(&s,Release,716,18));
        CHECK(params->value(p,5,&v) && v==1-i);
    }
    CHECK(params->value(p,0,&before) && isfinite(before));
    int direction=before>0.5 ? -1 : 1;
    int endY=252-24*direction;
    CHECK(send_input(&s,Hover,356,252) && send_input(&s,Press,356,252));
    CHECK(send_input(&s,Drag,356,endY) && send_input(&s,Release,356,endY));
    CHECK(params->value(p,0,&after) && fabs(after-before-direction*24.0/158.0)<1e-5);
    CHECK(send_input(&s,Hover,356,252) && params->value(p,0,&v) && v==after);
    CHECK(send_input(&s,WheelUp,356,252) && params->value(p,0,&v) && fabs(v-after-0.02)<1e-5);
    CHECK(send_input(&s,WheelDown,356,252) && params->value(p,0,&v) && fabs(v-after)<1e-5);
    CHECK(send_input(&s,RightDown,356,252) && send_input(&s,RightUp,356,252));
    CHECK(params->value(p,0,&v) && fabs(v-before)<1e-5);
    // The root key field uses normalized 0..1 values, one step per semitone.
    CHECK(params->value(p,12,&before) && isfinite(before));
    direction=before>0.5 ? -1 : 1;
    CHECK(send_input(&s,Hover,470,330) && send_input(&s,direction==1 ? WheelUp : WheelDown,470,330));
    CHECK(params->value(p,12,&after) && fabs(after-before-direction/127.0)<1e-5);
    CHECK(send_input(&s,Press,470,330) && send_input(&s,Drag,470,312) && send_input(&s,Release,470,312));
    CHECK(params->value(p,12,&v) && fabs(v-round(fmin(1.0,after+18.0/158.0)*127.0)/127.0)<1e-5);
    CHECK(send_input(&s,RightDown,470,330) && send_input(&s,RightUp,470,330));
    CHECK(params->value(p,12,&v) && fabs(v-before)<1e-5);
    CHECK(gui->hide(p));
#ifdef __APPLE__
    CHECK([s.child isHidden]);
#endif
    gui->destroy(p);
    CHECK(timer_id==0);
#ifdef __APPLE__
    CHECK(![[root subviews] count]);
    [s.window close];
    [s.window release];
#else
    XDestroyWindow(d,s.parent);
    XCloseDisplay(d);
#endif
    return 0;
}
#else
static const void *host_ext(H *h,const char *name) { (void)h; (void)name; return NULL; }
#endif

static void noop(H *h) { (void)h; }
static U count(I *list) { return list->ctx != NULL; }
static const Header *get(I *list,U i) { return i == 0 ? list->ctx : NULL; }
static bool push(O *list,const Header *e) {
    if (!e || e->size < sizeof(Header)) return false;
    if (!e->space && (e->type == 10 || e->type < 2)) ++*(U*)list->ctx;
    return true;
}
typedef struct { uint8_t *p; size_t length,pos; } Blob;
static int64_t save(W *w,const void *src,uint64_t n) {
    Blob *b = w->ctx;
    if (n > 64*1024*1024 - b->length) return -1;
    uint8_t *next = realloc(b->p,b->length+n);
    if (!next) return -1;
    b->p = next;
    memcpy(b->p+b->length,src,n);
    b->length += n;
    return n;
}
static int64_t load(R *r,void *dst,uint64_t n) {
    Blob *b = r->ctx;
    if (n > b->length-b->pos) n = b->length-b->pos;
    memcpy(dst,b->p+b->pos,n);
    b->pos += n;
    return n;
}

static int run_probe(int argc,char **argv) {
    if (argc != 3 && argc != 4) {
        fprintf(stderr,"usage: %s binary device_number [version]\n",argv[0]); return 2;
    }
    char *end;
    long id = strtol(argv[2],&end,10);
    CHECK(!*end && id >= 1 && id <= 150);
    const char *version = argc == 4 ? argv[3] : "0.5.1";
    char prefix[80];
    snprintf(prefix,sizeof(prefix),"com.offlineartisan.atlas-%03ld-",id);
    void *lib = dlopen(argv[1],RTLD_LOCAL|RTLD_NOW);
    if (!lib) { fprintf(stderr,"FAIL %s: %s\n",argv[1],dlerror()); return 1; }
    const Entry *entry = dlsym(lib,"clap_entry");
    CHECK(entry && entry->version.major == 1 && entry->init(argv[1]));
    F *f = entry->factory("clap.plugin-factory");
    CHECK(f && f->count(f) == 1 && !f->desc(f,1));
    const Desc *d = f->desc(f,0);
    CHECK(d && d->abi.major == 1 && d->name && *d->name && d->id && !strncmp(d->id,prefix,strlen(prefix)));
    CHECK(d->version && !strcmp(d->version,version));
    H h = {{1,2,0},NULL,"Atlas QA","Offline Artisan","https://github.com/offlineartisan","1",host_ext,noop,noop,noop};
    P *p = f->create(f,&h,d->id);
    CHECK(p && p->desc && !strcmp(p->desc->id,d->id) && p->init(p));
    const Audio *audio = p->ext(p,"clap.audio-ports");
    const Notes *notes = p->ext(p,"clap.note-ports");
    const Params *params = p->ext(p,"clap.params");
    const State *state = p->ext(p,"clap.state");
    const Gui *gui = p->ext(p,"clap.gui");
    CHECK(audio && notes && params && state && gui);
    U nin = audio->count(p,true), nout = audio->count(p,false), midiout = notes->count(p,false);
    CHECK(nin <= 1 && nout == 1 && notes->count(p,true) == 1 && midiout <= 1);
    for (int in=0; in<=1; ++in) {
        AudioPort ap = {0}; NotePort np = {0};
        if (!in || nin) CHECK(audio->get(p,0,in,&ap) && ap.channels == 2 && ap.type && !strcmp(ap.type,"stereo"));
        if (in || midiout) CHECK(notes->get(p,0,in,&np) && (np.supported & 2));
    }
    const char *preferred = NULL;
    bool floating = true;
    U w=0,height=0;
    CHECK(gui->preferred(p,&preferred,&floating) && preferred && !strcmp(preferred,API) && !floating);
    CHECK(gui->supported(p,API,false) && gui->create(p,API,false));
    CHECK(gui->size(p,&w,&height) && w == 752 && height == 346);
#ifdef ATLAS_GUI
    if (native_test(p,gui,params,argv)) return 1;
#else
    gui->destroy(p);
#endif

    enum { N=13, Frames=512, Blocks=32 };
    CHECK(params->count(p) == N);
    Param param[N];
    double initial[N];
    U nAuto=0, events=0;
    O out = {&events,push};
    struct Inputs input = {NULL,count,get};
    Blob b = {0};
    W writer = {&b,save}; R reader = {&b,load};
    CHECK(state->save(p,&writer) && b.length);
    for (U i=0; i<N; ++i) {
        Param *a = &param[i];
        char label[256] = {0};
        CHECK(params->info(p,i,a) && a->name[0] && isfinite(a->min) && isfinite(a->max) && a->min < a->max);
        for (U j=0; j<i; ++j) CHECK(param[j].id != a->id);
        CHECK(params->value(p,a->id,&initial[i]) && initial[i] >= a->min && initial[i] <= a->max);
        CHECK(fabs(initial[i]-a->def) < 1e-5);
        CHECK(params->text(p,a->id,initial[i],label,sizeof(label)) && *label);
        if ((a->flags & 32) && !(a->flags & 4)) ++nAuto;
        double v = initial[i] > (a->min+a->max)/2 ? a->min : a->max;
        Change change = {{sizeof(Change),0,0,5,0},a->id,a->cookie,-1,-1,-1,-1,v};
        input.ctx = &change;
        params->flush(p,&input,&out);
        double actual;
        CHECK(params->value(p,a->id,&actual) && fabs(actual-v)<1e-5);
    }
    if (strcmp(version,"0.3.0") != 0) CHECK(nAuto == N);
    input.ctx=NULL;
    CHECK(state->load(p,&reader));
    free(b.p);
    for (U i=0;i<N;++i) {
        double v;
        CHECK(params->value(p,param[i].id,&v) && fabs(v-initial[i])<1e-5);
    }
    CHECK(p->activate(p,48000,1,Frames));
    p->reset(p);
    CHECK(p->start(p));
    float left[Frames],right[Frames],ol[Frames],oright[Frames];
    float *src[] = {left,right}, *dst[] = {ol,oright};
    Buffer a = {src,NULL,2,0,0}, z = {dst,NULL,2,0,0};
    Process block = {0,Frames,NULL,nin ? &a:NULL,&z,nin,1,&input,&out};
    Midi midi = {{sizeof(Midi),0,0,10,0},0,{0x90,60,110}};
    double l=0,r=0;
    for (int j=0; j<Blocks; ++j) {
        midi.data[0] = j == Blocks-2 ? 0x80 : 0x90;
        input.ctx = (j == 0 || j == Blocks-2) ? &midi : NULL;
        for (int i=0;i<Frames;++i) {
            double t=(block.time+i)*6.283185307179586/48000;
            left[i]=0.25*sin(220*t); right[i]=0.22*sin(331*t);
            ol[i]=oright[i]=NAN;
        }
        CHECK(p->process(p,&block)>0);
        for (int i=0;i<Frames;++i) {
            CHECK(isfinite(ol[i]) && isfinite(oright[i]));
            l=fmax(l,fabs(ol[i])); r=fmax(r,fabs(oright[i]));
        }
        block.time += Frames;
    }
    p->stop(p);
    p->deactivate(p);
    CHECK(!midiout || events>0);
    CHECK((l>1e-8 && r>1e-8) || (midiout && events));
    p->destroy(p);
    printf("PASS %s %s "
#ifdef ATLAS_GUI
           "native=hover,bypass,drag,wheel,reset,key "
#endif
           "gui=%s:%ux%u params=%u automatable=%u state=%zu audio=%u->2 peaks=%.6g,%.6g midiOut=%u events=%u\n",
           d->id,d->version,API,w,height,N,nAuto,b.length,nin*2,l,r,midiout,events);
    entry->deinit();
    dlclose(lib);
    return 0;
}


int main(int argc,char **argv) {
#if defined(ATLAS_GUI) && defined(__APPLE__)
    @autoreleasepool {
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyProhibited];
        return run_probe(argc,argv);
    }
#else
    return run_probe(argc,argv);
#endif
}

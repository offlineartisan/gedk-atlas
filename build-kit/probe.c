// cc -std=c11 -O2 probe.c -o probe -lm -ldl  (omit -ldl on macOS)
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
typedef struct {
    bool (*supported)(P*,const char*,bool), (*preferred)(P*,const char**,bool*), (*create)(P*,const char*,bool);
    void (*destroy)(P*); bool (*scale)(P*,double), (*size)(P*,U*,U*);
} Gui;

static const void *noext(H *h,const char *id) { (void)h; (void)id; return NULL; }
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

int main(int argc,char **argv) {
    if (argc != 3 && argc != 4) {
        fprintf(stderr,"usage: %s binary device_number [version]\n",argv[0]); return 2;
    }
    char *end;
    long id = strtol(argv[2],&end,10);
    CHECK(!*end && id >= 1 && id <= 150);
    const char *version = argc == 4 ? argv[3] : "0.4.0";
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
    H h = {{1,2,0},NULL,"Atlas QA","Offline Artisan","https://github.com/offlineartisan","1",noext,noop,noop,noop};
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
    gui->destroy(p);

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
    printf("PASS %s %s gui=%s:%ux%u params=%u automatable=%u state=%zu audio=%u->2 peaks=%.6g,%.6g midiOut=%u events=%u\n",
           d->id,d->version,API,w,height,N,nAuto,b.length,nin*2,l,r,midiout,events);
    entry->deinit();
    dlclose(lib);
    return 0;
}

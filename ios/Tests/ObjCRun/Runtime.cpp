// SPDX-License-Identifier: GPL-3.0-or-later
// A small Objective-C runtime for one Linux test (Tests/ComputersGlueTest.mm): enough to run Sources/Computers.mm compiled by
// Clang for the gnustep-1.9 ABI with ARC and blocks on x86-64. Ours, written from the compiler's output; not GNUstep's and not
// Apple's. An unknown message, class or block feature ends the program and says its name. It never enters the app.
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>
#if !defined(__x86_64__) || !defined(__linux__)
#error This test runtime sends messages on x86-64 Linux only
#endif
struct Selector { const char *name,*types; };
struct Method { const char *name,*types; void* call; };
struct Methods { Methods* next; int count; Method list[1]; };
struct Ivar { const char *name,*type; int offset; };
struct Ivars { int count; Ivar list[1]; };
struct Class {
    Class* isa; Class* super; const char* name; long version,info,size; Ivars* ivars; Methods* methods; void *dtable,*subclass,*sibling,*protocols,*gc;
    long abi; int** offsets; void* properties; long strong,weak;
};
struct Object { Class* isa; };
struct Category { const char *name,*owner; Methods *instance,*type; void* protocols; };
struct Statics { const char* name; Object* list[1]; };
struct Symbols { long selectors; Selector* names; short classes,categories; void* list[1]; };
struct Module { long version,size; const char* file; Symbols* symbols; int gc; };
struct Super { Object* self; Class* from; };
struct Slot { Class *owner,*cached; const char* types; int version; void* call; };
namespace {
[[noreturn]] void end(const char* what,const char* name,const char* more=""){std::fprintf(stderr,"test runtime: %s %s %s\n",what,name,more);std::fflush(stderr);std::abort();}
struct World {
    std::recursive_mutex mutex;
    std::map<std::string,Class*> classes;
    std::vector<Module*> pending;
    std::map<Class*,std::unordered_map<std::string,Method*>> methods;
    std::map<Class*,std::unordered_map<std::string,Slot>> found;
    std::set<Class*> ready;
    std::map<Object*,std::set<Object**>> weak;
};
World& world(){static World* w=new World;return *w;}
using Lock=std::lock_guard<std::recursive_mutex>;
constexpr long Meta=2;
struct Header { std::atomic<long> count; long pad; };
Header* header(Object* o){return reinterpret_cast<Header*>(o)-1;}
void add(Class* c,Methods* m){for(;m;m=m->next)for(int i=0;i<m->count;++i)world().methods[c][m->list[i].name]=&m->list[i];}
// Its superclass by name, its metaclass, and its variables after its superclass's.
void prepare(Class* c) {
    if(!world().ready.insert(c).second)return;
    long base=sizeof(void*);
    if(const char* name=reinterpret_cast<const char*>(c->super)) {
        const auto s=world().classes.find(name);if(s==world().classes.end())end("no superclass",name,c->name);
        prepare(s->second);c->super=s->second;c->isa->super=s->second->isa;base=s->second->size;
    }else c->isa->super=c;
    c->isa->isa=c->isa;
    const long own=-c->size;long size=base;
    if(c->ivars && c->ivars->count) {
        const long first=c->ivars->list[0].offset;base=(base+7)/8*8;
        for(int i=0;i<c->ivars->count;++i){c->ivars->list[i].offset+=static_cast<int>(base-first);if(c->offsets && c->offsets[i])*c->offsets[i]=c->ivars->list[i].offset;}
        size=base+own-first;
    }
    c->size=size;
}
void resolve() {
    if(world().pending.empty())return;
    const auto modules=std::move(world().pending);world().pending.clear();
    std::vector<Class*> fresh;
    for(auto* m:modules)for(int i=0;i<m->symbols->classes;++i) {
        auto* c=static_cast<Class*>(m->symbols->list[i]);world().classes[c->name]=c;fresh.push_back(c);add(c,c->methods);add(c->isa,c->isa->methods);
    }
    for(auto* m:modules)for(int i=0;i<m->symbols->categories;++i) {
        auto* c=static_cast<Category*>(m->symbols->list[m->symbols->classes+i]);if(!std::strcmp(c->owner,"__ObjC_Protocol_Holder_Ugly_Hack"))continue;
        const auto o=world().classes.find(c->owner);if(o==world().classes.end())end("no class for the category of",c->owner);
        add(o->second,c->instance);add(o->second->isa,c->type);
    }
    for(auto* c:fresh)prepare(c);
}
Slot* find(Class* c,const char* name) {
    Lock lock(world().mutex);resolve();
    auto& cache=world().found[c];const auto have=cache.find(name);if(have!=cache.end())return &have->second;
    for(Class* k=c;k;k=k->super) {
        const auto& all=world().methods[k];const auto m=all.find(name);
        if(m!=all.end())return &(cache[name]=Slot{k,c,m->second->types,1,m->second->call});
    }
    return nullptr;
}
}
extern "C" {
extern Class _OBJC_CLASS_NSConstantString;
void* _NSConcreteStackBlock[32];void* _NSConcreteGlobalBlock[32];void* _NSConcreteMallocBlock[32];
struct Descriptor { unsigned long reserved,size; void (*copy)(void*,const void*); void (*dispose)(const void*); };
struct Block { void* isa; std::atomic<int> flags; int reserved; void* invoke; Descriptor* descriptor; };
enum { NeedsFree=1<<24,HasCopy=1<<25,IsGlobal=1<<28 };
static bool isBlock(const void* o){const void* i=*static_cast<void* const*>(o);return i==_NSConcreteStackBlock || i==_NSConcreteGlobalBlock || i==_NSConcreteMallocBlock;}
static bool counted(Object* o){return o->isa!=&_OBJC_CLASS_NSConstantString && !(o->isa->info & Meta);}
void* _Block_copy(const void* source) {
    if(!source)return nullptr;
    auto* b=static_cast<Block*>(const_cast<void*>(source));
    if(b->flags & IsGlobal)return b;
    if(b->flags & NeedsFree){b->reserved=0;++b->flags;return b;}
    auto* n=static_cast<Block*>(std::malloc(b->descriptor->size));std::memcpy(static_cast<void*>(n),b,b->descriptor->size);
    n->isa=_NSConcreteMallocBlock;n->flags=(b->flags & ~0xffff)|NeedsFree|1;
    if(b->flags & HasCopy)b->descriptor->copy(n,b);
    return n;
}
void _Block_release(const void* source) {
    if(!source)return;
    auto* b=static_cast<Block*>(const_cast<void*>(source));
    if((b->flags & IsGlobal) || !(b->flags & NeedsFree))return;
    if(((--b->flags) & 0xffff)==0){if(b->flags & HasCopy)b->descriptor->dispose(b);std::free(b);}
}
Object* objc_retain(Object* o){if(!o)return o;if(isBlock(o))return static_cast<Object*>(_Block_copy(o));if(counted(o))++header(o)->count;return o;}
void objc_release(Object* o) {
    if(!o)return;
    if(isBlock(o)){_Block_release(o);return;}
    if(!counted(o))return;
    {
        Lock lock(world().mutex);
        if(--header(o)->count!=0)return;
        header(o)->count=-(1L<<40); // As Apple's: kept and let go in its own dealloc, it does not go a second time.
        const auto w=world().weak.find(o);
        if(w!=world().weak.end()){for(auto** where:w->second)*where=nullptr;world().weak.erase(w);}
    }
    if(const auto* s=find(o->isa,"dealloc"))reinterpret_cast<void (*)(Object*,const Selector*)>(s->call)(o,nullptr);
}
void _Block_object_assign(void* to,const void* o,int flags) {
    if(flags==3)*static_cast<void**>(to)=objc_retain(static_cast<Object*>(const_cast<void*>(o)));
    else if(flags==7)*static_cast<void**>(to)=_Block_copy(o);
    else end("a block variable of an unknown kind",std::to_string(flags).c_str());
}
void _Block_object_dispose(const void* o,int flags){if(flags==3)objc_release(static_cast<Object*>(const_cast<void*>(o)));else if(flags==7)_Block_release(o);else end("a block variable of an unknown kind",std::to_string(flags).c_str());}
// Autorelease: drained at the pool's end; the test's turns each have one.
static thread_local std::vector<Object*> pool;
Object* objc_autorelease(Object* o){if(o)pool.push_back(o);return o;}
void* objc_autoreleasePoolPush(){return reinterpret_cast<void*>(pool.size()+1);}
void objc_autoreleasePoolPop(void* mark){const auto n=reinterpret_cast<std::size_t>(mark)-1;while(pool.size()>n){auto* o=pool.back();pool.pop_back();objc_release(o);}}
Object* objc_retainAutorelease(Object* o){return objc_autorelease(objc_retain(o));}
Object* objc_autoreleaseReturnValue(Object* o){return objc_autorelease(o);}
Object* objc_retainAutoreleaseReturnValue(Object* o){return objc_retainAutorelease(o);}
Object* objc_retainAutoreleasedReturnValue(Object* o){return objc_retain(o);}
Object* objc_unsafeClaimAutoreleasedReturnValue(Object* o){return o;}
Object* objc_retainBlock(Object* o){return static_cast<Object*>(_Block_copy(o));}
void objc_storeStrong(Object** to,Object* o){objc_retain(o);Object* old=*to;*to=o;objc_release(old);}
Object* objc_storeWeak(Object** to,Object* o) {
    Lock lock(world().mutex);
    if(*to){const auto w=world().weak.find(*to);if(w!=world().weak.end()){w->second.erase(to);if(w->second.empty())world().weak.erase(w);}}
    if(o && counted(o) && header(o)->count<=0)o=nullptr;
    *to=o;if(o)world().weak[o].insert(to);
    return o;
}
Object* objc_initWeak(Object** to,Object* o){*to=nullptr;return objc_storeWeak(to,o);}
void objc_destroyWeak(Object** to){objc_storeWeak(to,nullptr);}
Object* objc_loadWeakRetained(Object** from){Lock lock(world().mutex);return objc_retain(*from);}
Object* objc_loadWeak(Object** from){return objc_autorelease(objc_loadWeakRetained(from));}
void objc_copyWeak(Object** to,Object** from){Lock lock(world().mutex);objc_initWeak(to,*from);}
void objc_moveWeak(Object** to,Object** from){Lock lock(world().mutex);objc_initWeak(to,*from);objc_destroyWeak(from);}
// Properties.
Object* objc_getProperty(Object* self,Selector*,long offset,bool){Lock lock(world().mutex);return objc_retainAutorelease(*reinterpret_cast<Object**>(reinterpret_cast<char*>(self)+offset));}
static Object* copied(Object* o) {
    if(!o || isBlock(o))return static_cast<Object*>(_Block_copy(o));
    const auto* s=find(o->isa,"copy");if(!s)end("no copy of",o->isa->name);
    return objc_retain(reinterpret_cast<Object* (*)(Object*,const Selector*)>(s->call)(o,nullptr));
}
static void put(Object* self,Object* o,long offset){Object* old;{Lock lock(world().mutex);auto** at=reinterpret_cast<Object**>(reinterpret_cast<char*>(self)+offset);old=*at;*at=o;}objc_release(old);}
void objc_setProperty_atomic(Object* self,Selector*,Object* o,long offset){put(self,objc_retain(o),offset);}
void objc_setProperty_nonatomic(Object* self,Selector*,Object* o,long offset){put(self,objc_retain(o),offset);}
void objc_setProperty_atomic_copy(Object* self,Selector*,Object* o,long offset){put(self,copied(o),offset);}
void objc_setProperty_nonatomic_copy(Object* self,Selector*,Object* o,long offset){put(self,copied(o),offset);}
void objc_getPropertyStruct(void* to,const void* from,long size,bool,bool){std::memcpy(to,from,static_cast<std::size_t>(size));}
void objc_setPropertyStruct(void* to,const void* from,long size,bool,bool){std::memcpy(to,from,static_cast<std::size_t>(size));}
void objc_enumerationMutation(Object*){end("a list changed while it was walked","");}
// Classes, messages.
void __objc_exec_class(Module* m){Lock lock(world().mutex);if(m->version!=10)end("another Objective-C ABI in",m->file);world().pending.push_back(m);}
Class* objc_lookup_class(const char* name){Lock lock(world().mutex);resolve();const auto c=world().classes.find(name);if(c==world().classes.end())end("no class",name);return c->second;}
Class* objc_get_class(const char* name){return objc_lookup_class(name);}
Slot* objc_slot_lookup_super(Super* s,Selector* name){auto* slot=find(s->from,name->name);if(!slot)end("no method above",s->from?s->from->name:"nothing",name->name);return slot;}
void* fh_lookup(Object* self,Selector* name) {
    auto* slot=isBlock(self)?nullptr:find(self->isa,name->name);
    if(!slot)end("no method",isBlock(self)?"of a block":self->isa->name,name->name);
    return slot->call;
}
Object* fh_alloc(Class* c) {
    {Lock lock(world().mutex);resolve();}
    auto* h=static_cast<Header*>(std::calloc(1,sizeof(Header)+static_cast<std::size_t>(c->size)));h->count=1;
    auto* o=reinterpret_cast<Object*>(h+1);o->isa=c;
    std::vector<Class*> line;for(Class* k=c;k;k=k->super)line.insert(line.begin(),k);
    for(auto* k:line){const auto& all=world().methods[k];const auto m=all.find(".cxx_construct");if(m!=all.end())reinterpret_cast<void (*)(Object*,const Selector*)>(m->second->call)(o,nullptr);}
    return o;
}
void fh_dispose(Object* o) {
    for(Class* k=o->isa;k;k=k->super){const auto& all=world().methods[k];const auto m=all.find(".cxx_destruct");if(m!=all.end())reinterpret_cast<void (*)(Object*,const Selector*)>(m->second->call)(o,nullptr);}
    std::free(header(o));
}
bool fh_kind(Object* o,Class* c){for(Class* k=o->isa;k;k=k->super)if(k==c)return true;return false;}
bool fh_responds(Object* o,Selector* name){return find(o->isa,name->name)!=nullptr;}

}
// The message sends: every argument register kept over the lookup, then a jump to the method. No receiver: nothing, as Objective-C says.
#define KEEP "push %rbp\n mov %rsp,%rbp\n sub $208,%rsp\n mov %rdi,(%rsp)\n mov %rsi,8(%rsp)\n mov %rdx,16(%rsp)\n mov %rcx,24(%rsp)\n mov %r8,32(%rsp)\n mov %r9,40(%rsp)\n mov %rax,48(%rsp)\n" \
    "movups %xmm0,64(%rsp)\n movups %xmm1,80(%rsp)\n movups %xmm2,96(%rsp)\n movups %xmm3,112(%rsp)\n movups %xmm4,128(%rsp)\n movups %xmm5,144(%rsp)\n movups %xmm6,160(%rsp)\n movups %xmm7,176(%rsp)\n"
#define BACK "mov %rax,%r11\n mov (%rsp),%rdi\n mov 8(%rsp),%rsi\n mov 16(%rsp),%rdx\n mov 24(%rsp),%rcx\n mov 32(%rsp),%r8\n mov 40(%rsp),%r9\n mov 48(%rsp),%rax\n" \
    "movups 64(%rsp),%xmm0\n movups 80(%rsp),%xmm1\n movups 96(%rsp),%xmm2\n movups 112(%rsp),%xmm3\n movups 128(%rsp),%xmm4\n movups 144(%rsp),%xmm5\n movups 160(%rsp),%xmm6\n movups 176(%rsp),%xmm7\n leave\n jmp *%r11\n"
asm(".text\n .globl objc_msgSend\n .type objc_msgSend,@function\n objc_msgSend:\n test %rdi,%rdi\n je 1f\n" KEEP "call fh_lookup@PLT\n" BACK
    "1: xor %eax,%eax\n xor %edx,%edx\n pxor %xmm0,%xmm0\n pxor %xmm1,%xmm1\n ret\n .size objc_msgSend,.-objc_msgSend\n"
    ".globl objc_msgSend_stret\n .type objc_msgSend_stret,@function\n objc_msgSend_stret:\n test %rsi,%rsi\n je 1f\n" KEEP "mov %rsi,%rdi\n mov %rdx,%rsi\n call fh_lookup@PLT\n" BACK
    "1: mov %rdi,%rax\n ret\n .size objc_msgSend_stret,.-objc_msgSend_stret\n"
    // C++ exceptions through Objective-C++ code are C++'s own; no Objective-C exception is thrown in this test.
    ".globl __gnustep_objcxx_personality_v0\n .type __gnustep_objcxx_personality_v0,@function\n __gnustep_objcxx_personality_v0:\n jmp __gxx_personality_v0@PLT\n .size __gnustep_objcxx_personality_v0,.-__gnustep_objcxx_personality_v0\n");

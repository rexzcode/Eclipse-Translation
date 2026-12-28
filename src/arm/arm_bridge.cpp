// Runs the ARM side of a Mac program next to Apple's Intel libraries.
// ARM code is never executable, so every jump from Intel code into it faults and lands in arm_entry.
// ARM code that jumps to anything else leaves the translator and calls the Intel function directly.
#include <windows.h>
#include <atomic>
#include <cstdio>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include "abi.h"
#include "dynarmic/interface/A64/a64.h"
#include "dynarmic/interface/exclusive_monitor.h"

#define _Noreturn [[noreturn]]
extern "C" {
#include "common.h"
#include "keyboard_layout.h"
int vm_is_mapped(uint64_t address);
void *get_thread_data(void);
}

using namespace Dynarmic;

struct Regs { u64 gp[6]; Vec fp[8]; };
static_assert(offsetof(Regs, fp) == 0x30);
extern "C" MAC void invoke_intel(u64 function, Regs *, const u64 *stack, u64 count);
extern "C" void arm_entry();
extern "C" int g_arm_active;
int g_arm_active;

// ---- Where ARM code lives ---------------------------------------------------------------------
static struct { u64 low, high; } g_code[64];
static std::atomic<int> g_code_count;
static u64 g_main_low, g_main_high;

static bool is_arm_code(u64 a) {
    int n = g_code_count.load(std::memory_order_acquire);
    for (int i = 0; i < n; i++)
        if (a >= g_code[i].low && a < g_code[i].high) return true;
    return false;
}

extern "C" void arm_add_code(u64 address, u64 size) {
    static std::mutex lock;
    std::lock_guard hold(lock);
    int n = g_code_count;
    if (n == 64) stop_with_error("too many ARM code ranges");
    g_code[n] = {address, address + size};
    g_code_count.store(n + 1, std::memory_order_release);
    LOG_INFO("arm: code at %#llx, %llu KB", (unsigned long long)address, (unsigned long long)size >> 10);
}

// Text and other C++ objects look different in memory on ARM Macs, so ARM files get an ARM C++ library (see cxx/build.sh).
#define ARM_CXX "/usr/lib/libarm++.dylib"
static void use_arm_cxx(u8 *data, u64 size) {
    auto *header = (mach_header_64 *)data;
    static_assert(sizeof ARM_CXX == sizeof "/usr/lib/libc++.1.dylib");
    for (int pass = 0; pass < 2; pass++) {
        u64 at = sizeof *header;
        for (u32 i = 0; i < header->ncmds && at + 24 <= size; i++) {
            u32 *command = (u32 *)(data + at);
            char *name = (char *)command + 24;
            if (command[1] < 8 || at + command[1] > size) break;
            bool fits = command[1] >= 24 + sizeof ARM_CXX;
            if (!pass && command[0] == 0xD && fits && !strcmp(name, ARM_CXX)) {
                header->flags &= ~0x10000u;  // its own functions must never replace Apple's Intel ones of the same name
                return;
            }
            if (pass && command[0] == 0xC && fits && !strcmp(name, "/usr/lib/libc++.1.dylib")) memcpy(name, ARM_CXX, sizeof ARM_CXX);
            at += command[1];
        }
    }
}
// Roblox lets a few error types be shared between libraries by name. A private name keeps Apple's libraries out of that.
static void keep_types_private(MacImage *image) {
    u8 *command = image->header + sizeof(mach_header_64);
    u64 linkedit = 0, start = 0, size = 0;
    for (u32 i = 0; i < ((mach_header_64 *)image->header)->ncmds; i++) {
        auto *segment = (segment_command_64 *)command;
        if (segment->cmd == LC_SEGMENT_64 && !strncmp(segment->segname, "__LINKEDIT", 16)) linkedit = segment->vmaddr + image->offset - segment->fileoff;
        if ((segment->cmd & 0x7FFFFFFF) == 0x22) { start = ((u32 *)command)[6]; size = ((u32 *)command)[7]; }
        command += segment->cmdsize;
    }
    if (!linkedit || !size) return;
    char *text = (char *)(linkedit + start);
    for (u64 i = 0; i + 8 < size; i++)
        if (!memcmp(text + i, "__ZTISt", 7)) {
            u64 length = strnlen(text + i, size - i);
            text[i + length - 1] ^= 0x20;
            i += length;
        }
}

// Apple's Intel dyld only accepts Intel files, so ARM headers are relabelled in memory. Files stay as they are.
extern "C" int arm_relabel(void *data, u64 size) {
    u32 *words = (u32 *)data;
    if (g_arm_active && size >= 32 && words[0] == MH_MAGIC_64 && words[1] == 0x0100000C) {
        words[1] = 0x01000007;
        words[2] = 3;
        use_arm_cxx((u8 *)data, size);
        return 1;
    }
    return 0;
}

// ---- What is known about functions --------------------------------------------------------------
class ArmThread;
struct Special {
    void (ArmThread::*handler)(const Special &);
    u64 target = 0;
    Signature signature;
    int index = 0;
    const char *name = "";
};

template <class T> class AddressMap {  // lock-free reads, entries are never removed
    struct Slot { std::atomic<u64> key; T value; };
    std::unique_ptr<Slot[]> slots;
    u64 mask;
    std::mutex lock;
    u64 used = 0;
    static u64 hash(u64 k) { return (k >> 2) * 0x9E3779B97F4A7C15ull >> 20; }

  public:
    explicit AddressMap(u64 size) : slots(new Slot[size]()), mask(size - 1) {}
    T *find(u64 key) {
        for (u64 i = hash(key);; i++) {
            Slot &s = slots[i & mask];
            u64 k = s.key.load(std::memory_order_acquire);
            if (k == key) return &s.value;
            if (!k) return nullptr;
        }
    }
    void set(u64 key, T value) {
        std::lock_guard hold(lock);
        if (!key || find(key)) return;
        if (++used > mask / 2) stop_with_error("an address table is full");
        for (u64 i = hash(key);; i++) {
            Slot &s = slots[i & mask];
            if (s.key.load(std::memory_order_relaxed)) continue;
            s.value = value;
            s.key.store(key, std::memory_order_release);
            return;
        }
    }
};
static AddressMap<Special *> g_special(1 << 12);          // Intel functions that need more than a plain call
static AddressMap<Signature *> g_arm_signatures(1 << 16);  // ARM functions; null when a plain call will do
struct Selector { Signature signature; bool plain; };
static AddressMap<Selector *> g_selectors(1 << 16);

static u64 g_layout_key, g_languages_key, g_data_create, g_cf_retain, g_string_create, g_array_create, g_array_callbacks, g_tlv_get, g_get_class, g_get_method, g_get_types, g_get_superclass, g_msg_send, g_msg_send_stret, g_super2, g_super2_stret, g_register_name, g_sel_utf8, g_dlopen, g_dlsym;
alignas(16) static u8 g_return_spot[16];
static ExclusiveMonitor *g_monitor;
static DWORD g_thread_slot;
static std::atomic<int> g_ids;
static bool g_trace;

template <class... A> static u64 call_mac(u64 function, A... a) {
    Regs r{};
    u64 list[] = {(u64)(a)...};
    memcpy(r.gp, list, sizeof list);
    invoke_intel(function, &r, nullptr, 0);
    return r.gp[0];
}

enum { SVC_CALL = 1, SVC_RETURN = 2 };
static constexpr u64 ARM_STACK = 4 << 20;

// Reads printf-style text and says which arguments are floating point.
static std::vector<bool> format_arguments(const char *text) {
    std::vector<bool> kinds;
    size_t next = 0;
    auto set = [&](size_t at, bool fp) { if (at < 64) { if (kinds.size() <= at) kinds.resize(at + 1); kinds[at] = fp; } };
    for (const char *p = text; *p; p++) {
        if (*p != '%') continue;
        if (*++p == '%') continue;
        const char *q = p;
        size_t position = 0;
        while (*q >= '0' && *q <= '9') position = position * 10 + (*q++ - '0');
        if (*q == '$') p = q + 1; else position = 0;
        while (*p && strchr("-+ #0123456789.*'", *p)) { if (*p == '*') set(next++, false); p++; }
        while (*p && strchr("hlqjztL", *p)) p++;
        if (!*p) break;
        set(position ? position - 1 : next++, strchr("aAeEfFgG", *p) != nullptr);
    }
    return kinds;
}

class ArmThread final : public A64::UserCallbacks {
  public:
    std::unique_ptr<A64::Jit> jit;
    u8 *stack;
    u32 svc = 0;
    int depth = 0;
    u64 last_call = 0, tls = 0, go = 0;

    ArmThread() {
        int id = g_ids++;
        stack = (u8 *)VirtualAlloc(nullptr, ARM_STACK, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        A64::UserConfig c;
        c.callbacks = this;
        c.processor_id = id & 255;
        c.global_monitor = g_monitor;
        c.tpidrro_el0 = &tls;
        c.tpidr_el0 = &tls;
        c.code_cache_size = id ? 32 << 20 : 128 << 20;
        c.enable_cycle_counting = false;
        c.fastmem_pointer = 0;
        c.fastmem_address_space_bits = 64;
        c.fastmem_exclusive_access = true;
        c.wall_clock_cntpct = true;
        c.cntfrq_el0 = 1000000000;  // the clock register counts nanoseconds, like mach_absolute_time here
        c.unsafe_optimizations = true;
        c.optimizations = all_safe_optimizations | OptimizationFlag::Unsafe_InaccurateNaN | OptimizationFlag::Unsafe_IgnoreGlobalMonitor;
        jit = std::make_unique<A64::Jit>(c);
        if (!stack) stop_with_error("no memory for an ARM stack");
        jit->SetSP((u64)stack + ARM_STACK - 512);
    }

    std::optional<u32> MemoryReadCode(u64 a) override {
        if (is_arm_code(a)) return *(u32 *)a;
        return 0xD4000001 | (a == (u64)g_return_spot ? SVC_RETURN : SVC_CALL) << 5;
    }
#define MEMORY(bits, T)                                                                   \
    T MemoryRead##bits(u64 a) override { T v; memcpy(&v, (void *)a, sizeof v); return v; } \
    void MemoryWrite##bits(u64 a, T v) override { memcpy((void *)a, &v, sizeof v); }
    MEMORY(8, u8) MEMORY(16, uint16_t) MEMORY(32, u32) MEMORY(64, u64) MEMORY(128, A64::Vector)
#define EXCLUSIVE(bits, T) \
    bool MemoryWriteExclusive##bits(u64 a, T v, T e) override { return __atomic_compare_exchange_n((T *)a, &e, v, false, 5, 5); }
    EXCLUSIVE(8, u8) EXCLUSIVE(16, uint16_t) EXCLUSIVE(32, u32) EXCLUSIVE(64, u64)

    void AddTicks(u64) override {}
    u64 GetTicksRemaining() override { return ~0ull; }
    u64 GetCNTPCT() override { return mach_time_now(); }
    void CallSVC(u32 n) override { svc = n; jit->HaltExecution(HaltReason::UserDefined1); }
    void ExceptionRaised(u64 pc, A64::Exception kind) override {
        report("stopped", pc);
        LOG_ERROR("arm: exception %d, instruction %08x", (int)kind, is_arm_code(pc) ? *(u32 *)pc : 0);
        ExitProcess(134);
    }
    void InterpreterFallback(u64 pc, size_t) override {
        report("instruction the translator does not know", pc);
        LOG_ERROR("arm: instruction %08x", *(u32 *)pc);
        ExitProcess(134);
    }

    u64 x(int i) const { return jit->GetRegister(i); }
    void x(int i, u64 v) { jit->SetRegister(i, v); }

    void report(const char *why, u64 pc) {
        char text[512];
        LOG_ERROR("arm: %s at %s", why, describe_address(pc, text, sizeof text));
        for (int i = 0; i < 28; i += 4)
            LOG_ERROR("arm: x%-2d %016llx %016llx %016llx %016llx", i, (unsigned long long)x(i), (unsigned long long)x(i + 1), (unsigned long long)x(i + 2), (unsigned long long)x(i + 3));
        LOG_ERROR("arm: sp %016llx, last Intel call %s", (unsigned long long)jit->GetSP(), describe_address(last_call, text, sizeof text));
        LOG_ERROR("arm:   from %s", describe_address(x(30), text, sizeof text));
        u64 frame = x(29);
        for (int i = 0; i < 24 && frame >= (u64)stack && frame + 16 <= (u64)stack + ARM_STACK && !(frame & 7); i++) {
            u64 *words = (u64 *)frame;
            LOG_ERROR("arm:   from %s", describe_address(words[1], text, sizeof text));
            if (words[0] <= frame) break;
            frame = words[0];
        }
    }

    // ---- ARM calls Intel ------------------------------------------------------------------------
    void plain_call(u64 target) {
        Regs r;
        u64 words[10];
        for (int i = 0; i < 6; i++) r.gp[i] = x(i);
        for (int i = 0; i < 8; i++) r.fp[i] = jit->GetVector(i);
        words[0] = x(6);
        words[1] = x(7);
        memcpy(words + 2, (void *)jit->GetSP(), 64);
        invoke_intel(target, &r, words, 10);
        x(0, r.gp[0]);
        x(1, r.gp[1]);
        jit->SetVector(0, r.fp[0]);
        jit->SetVector(1, r.fp[1]);
    }
    ArmSide arm_arguments() {
        ArmSide a;
        for (int i = 0; i < 9; i++) a.x[i] = x(i);
        for (int i = 0; i < 8; i++) a.v[i] = jit->GetVector(i);
        a.stack = (u8 *)jit->GetSP();
        return a;
    }
    static bool in_memory(const Type &t) { return t.is_struct && t.size > 16; }

    void signature_call(u64 target, const Signature &s) {
        ArmSide from = arm_arguments();
        IntelSide to;
        u64 words[128];
        alignas(16) u8 value[4096], result[4096];
        to.stack = words;
        bool memory = in_memory(s.result);
        if (memory) to.gp[to.ni++] = s.result.float_group() ? (u64)result : from.x[8];
        for (size_t i = 0; i < s.args.size(); i++) {
            const Type &t = s.args[i];
            if (t.size > sizeof value || to.used + t.size / 8 + 2 > 100) stop_with_error("an argument is too big to pass");
            from.get(t, value);
            if ((int)i == s.format && s.fixed >= 0) memcpy(&format_value, value, 8);
            to.put(t, value);
        }
        if (s.fixed >= 0) {
            std::vector<bool> kinds;
            if (s.format >= 0 && format_value) {
                if (!g_sel_utf8) g_sel_utf8 = call_mac(g_register_name, "UTF8String");
                const char *text = s.format_is_object ? (const char *)call_mac(g_msg_send, format_value, g_sel_utf8) : (const char *)format_value;
                if (text) kinds = format_arguments(text);
            } else {  // a list of objects that ends with nil
                u64 *slot = (u64 *)(from.stack + ((from.used + 7) & ~7ull));
                while (kinds.size() < 90 && slot[kinds.size()]) kinds.push_back(false);
                kinds.push_back(false);
            }
            for (bool fp : kinds) {
                u64 word;
                memcpy(&word, from.slot(8, 8), 8);
                if (fp && to.nf < 8) to.fp[to.nf++] = {word, 0};
                else if (!fp && to.ni < 6) to.gp[to.ni++] = word;
                else to.stack[to.used++] = word;
            }
        }
        Regs r;
        memcpy(r.gp, to.gp, sizeof r.gp);
        memcpy(r.fp, to.fp, sizeof r.fp);
        invoke_intel(target, &r, words, to.used);
        give_result(s.result, r, result);
    }
    u64 format_value = 0;

    void give_result(const Type &t, const Regs &r, u8 *memory) {
        if (!t.size) return;
        if (!t.is_struct) {
            if (t.fp()) jit->SetVector(0, r.fp[0]);
            else { u64 v = r.gp[0]; x(0, t.size < 4 ? ArmSide::widen(t, (u8 *)&v) : v); }
            return;
        }
        u64 words[2] = {};
        u8 *bytes = memory;
        if (t.size <= 16) {
            bool is_fp[2];
            IntelSide::halves(t, is_fp);
            int f = 0, i = 0;
            for (u32 k = 0; k < (t.size + 7) / 8; k++) words[k] = is_fp[k] ? r.fp[f++][0] : r.gp[i++];
            bytes = (u8 *)words;
        }
        if (int n = t.float_group()) {
            for (int i = 0; i < n; i++) { Vec v{}; memcpy(&v, bytes + t.fields[i].offset, t.fields[i].size); jit->SetVector(i, v); }
        } else if (t.size <= 16) { x(0, words[0]); x(1, words[1]); }
    }

    void do_redirect(const Special &s) { plain_call(s.target); }
    void do_signature(const Special &s) { signature_call(s.target, s.signature); }
    void do_nothing(const Special &) {}
    // Continues in the ARM version of a function that ARM code got from an Intel library.
    void do_in_arm(const Special &s) {
        static u64 library = call_mac(g_dlopen, ARM_CXX, 0x11);
        std::atomic_ref<u64> known(const_cast<u64 &>(s.target));
        u64 at = known.load();
        if (at == 1) known = at = library ? call_mac(g_dlsym, library, s.name + 1) : 0;
        if (!at) { do_unsupported(s); return; }
        go = at;
    }
    // Mac ARM keeps "..." values in 8-byte stack slots, which is exactly the overflow area of an Intel va_list.
    struct IntelList { u32 gp, fp; u64 overflow, save; };
    void do_variadic(const Special &s) { list_call(s, jit->GetSP()); }
    void do_list(const Special &s) { list_call(s, x(s.index)); }
    // long double is a plain double on ARM Macs, so "%Lf" has to become "%lf" for Intel code.
    template <class C> static bool shorten_doubles(const C *text, std::basic_string<C> &copy) {
        bool changed = false;
        for (const C *p = text; *p; p++) {
            if (*p != '%') continue;
            if (p[1] == '%') { p++; continue; }
            while (p[1] && p[1] < 128 && strchr("-+ #0123456789.*'$", (int)p[1])) p++;
            if (p[1] != 'L') continue;
            if (!changed) copy = text;
            copy[p + 1 - text] = 'l';
            changed = true;
        }
        return changed;
    }
    void list_call(const Special &s, u64 slots) {
        std::string narrow;
        std::u32string wide;  // Mac wide characters are 4 bytes
        IntelList list = {48, 176, slots, 0};
        Regs r;
        for (int i = 0; i < 6; i++) r.gp[i] = x(i);
        r.gp[s.index] = (u64)&list;
        u64 &format = r.gp[s.index - 1];
        if (!strcmp(s.name, "_swprintf")) { if (shorten_doubles((const char32_t *)format, wide)) format = (u64)wide.c_str(); }
        else if (strcmp(s.name, "NSLog") && shorten_doubles((const char *)format, narrow)) format = (u64)narrow.c_str();
        invoke_intel(s.target, &r, nullptr, 0);
        x(0, r.gp[0]);
    }
    void do_optional_arguments(const Special &s) {  // open, fcntl, ioctl: the "..." is one or two words
        u64 *slots = (u64 *)jit->GetSP();
        x(s.index, slots[0]);
        x(s.index + 1, slots[1]);
        plain_call(s.target);
    }
    void do_sincosf(const Special &s) {
        plain_call(s.target);
        u64 pair = jit->GetVector(0)[0];
        jit->SetVector(0, {pair & 0xFFFFFFFF, 0});
        jit->SetVector(1, {pair >> 32, 0});
    }
    void do_icache(const Special &) { jit->InvalidateCacheRange(x(0), x(1)); }
    // Apple works out who is asking from the return address, which is the bridge here. RTLD_NEXT, RTLD_SELF and
    // RTLD_MAIN_ONLY therefore become a plain search, and RTLD_NEXT skips Roblox's own copy.
    void do_dlsym(const Special &s) {
        i64 handle = (i64)x(0);
        if (handle != -1 && handle != -3) { plain_call(s.target); return; }
        u64 found = call_mac(s.target, (u64)-2, x(1));
        x(0, handle == -1 && found >= g_main_low && found < g_main_high ? 0 : found);
    }
    // Apple's keyboard layout file is not part of the Mac files here, so without an answer from Apple the keyboard
    // chosen in Windows is described instead: g_windows_keyboard stands for it.
    void do_copy_input_source(const Special &s) {
        plain_call(s.target);
        if (!x(0)) x(0, call_mac(g_cf_retain, windows_keyboard()));
    }
    static u64 windows_keyboard() {
        static u64 object = call_mac(g_data_create, 0, (u64)"Windows", 7);
        return object;
    }
    void do_input_source(const Special &s) {
        u64 source = x(0), key = x(1);
        if (source && source != windows_keyboard()) { plain_call(s.target); if (x(0)) return; }
        x(0, 0);
        if (key != g_layout_key && key != g_languages_key) return;
        static std::mutex lock;
        static std::unordered_map<HKL, std::pair<u64, u64>> made;  // layout and languages
        std::lock_guard<std::mutex> hold(lock);
        HKL keyboard = GetKeyboardLayout(0);
        auto &[layout, languages] = made[keyboard];
        if (!layout) {
            alignas(8) u8 bytes[4096];
            layout = call_mac(g_data_create, 0, (u64)bytes, (u64)make_keyboard_layout(keyboard, bytes, sizeof bytes));
            char16_t name[LOCALE_NAME_MAX_LENGTH] = u"en";
            LCIDToLocaleName(MAKELCID(LOWORD((u64)keyboard), SORT_DEFAULT), (wchar_t *)name, LOCALE_NAME_MAX_LENGTH, 0);
            u64 text = call_mac(g_string_create, 0, (u64)name, (u64)std::char_traits<char16_t>::length(name));
            languages = call_mac(g_array_create, 0, (u64)&text, 1, g_array_callbacks);
        }
        x(0, key == g_layout_key ? layout : languages);
    }
    void do_unsupported(const Special &s) {
        LOG_ERROR("arm: %s is not supported yet", s.name);
        report("call", x(30));
        ExitProcess(134);
    }
    void do_setjmp(const Special &) {
        u64 *b = (u64 *)x(0);
        for (int i = 0; i < 12; i++) b[i] = x(19 + i);
        b[12] = jit->GetSP();
        for (int i = 0; i < 8; i++) b[13 + i] = jit->GetVector(8 + i)[0];
        b[21] = depth;
        x(0, 0);
    }
    void do_longjmp(const Special &) {
        u64 *b = (u64 *)x(0), value = (u32)x(1);
        if ((int)b[21] != depth) stop_with_error("longjmp across Intel code is not supported yet");
        for (int i = 0; i < 12; i++) x(19 + i, b[i]);
        jit->SetSP(b[12]);
        for (int i = 0; i < 8; i++) jit->SetVector(8 + i, {b[13 + i], 0});
        x(0, value ? value : 1);
    }

    // ---- Objective-C ------------------------------------------------------------------------------
    static Selector *learn_selector(u64 selector, u64 method) {
        auto *s = new Selector{};
        const char *name = (const char *)selector, *types = (const char *)call_mac(g_get_types, method);
        s->signature = parse_signature(types ? types : "@@:");
        Signature &g = s->signature;
        static const char *const lists[] = {"arrayWithObjects:", "initWithObjects:", "setWithObjects:", "orderedSetWithObjects:", "dictionaryWithObjectsAndKeys:", "initWithObjectsAndKeys:"};
        static const struct { const char *name; int format; } formats[] = {
            {"stringWithFormat:", 2}, {"initWithFormat:", 2}, {"localizedStringWithFormat:", 2}, {"appendFormat:", 2}, {"stringByAppendingFormat:", 2}, {"predicateWithFormat:", 2}, {"raise:format:", 3},
            {"initWithFormat:locale:", 2}, {"handleFailureInMethod:object:file:lineNumber:description:", 6}, {"handleFailureInFunction:file:lineNumber:description:", 5}};
        for (auto *l : lists) if (!strcmp(l, name)) g.fixed = (int)g.args.size();
        for (auto &f : formats) if (!strcmp(f.name, name)) { g.fixed = (int)g.args.size(); g.format = f.format; g.format_is_object = true; }
        s->plain = g.plain && g.fixed < 0;
        g_selectors.set(selector, s);
        return *g_selectors.find(selector);
    }
    void do_message(const Special &) {
        u64 self = x(0), selector = x(1);
        if (!self) {
            for (int i = 0; i < 4; i++) jit->SetVector(i, {});
            x(1, 0);
            return;
        }
        Selector **known = g_selectors.find(selector), *s = known ? *known : nullptr;
        if (!s) {
            u64 method = call_mac(g_get_method, call_mac(g_get_class, self), selector);
            if (method) s = learn_selector(selector, method);
        }
        if (g_trace) LOG_INFO("arm: [%p %s]%s", (void *)self, (char *)selector, s ? "" : " (unknown types)");
        if (!s || s->plain) { plain_call(g_msg_send); return; }
        signature_call(in_memory(s->signature.result) ? g_msg_send_stret : g_msg_send, s->signature);
    }
    // Only Intel compilers mark blocks that return a big struct, and Apple's Intel code picks its stub by that mark.
    void do_block_method(const Special &s) {
        static std::mutex lock;
        static std::unordered_map<u64, u64> copies;
        u64 block = x(0);
        u32 flags = block ? ((u32 *)block)[2] : 0;
        if ((flags & 1u << 30) && !(flags & 1u << 29)) {
            const char *types = *(const char **)(((u64 *)block)[3] + 16 + (flags & 1u << 25 ? 16 : 0));
            if (types && in_memory(parse_signature(types).result)) {
                if (flags & 1u << 28) {  // a constant block may be read-only and holds nothing of its own: use a marked copy
                    std::lock_guard<std::mutex> hold(lock);
                    u64 &copy = copies[block];
                    if (!copy) {
                        copy = (u64)_aligned_malloc(32, 16);
                        memcpy((void *)copy, (void *)block, 32);
                        ((u32 *)copy)[2] |= 1u << 29;
                    }
                    x(0, copy);
                } else {
                    ((u32 *)block)[2] |= 1u << 29;
                }
            }
        }
        plain_call(s.target);
    }
    void do_super_message(const Special &) {
        u64 selector = x(1);
        Selector **known = g_selectors.find(selector), *s = known ? *known : nullptr;
        if (!s) {
            u64 method = call_mac(g_get_method, call_mac(g_get_superclass, ((u64 *)x(0))[1]), selector);
            if (method) s = learn_selector(selector, method);
        }
        if (!s || s->plain) { plain_call(g_super2); return; }
        signature_call(in_memory(s->signature.result) ? g_super2_stret : g_super2, s->signature);
    }

    bool thread_local_address(u64 target) {
        u64 at = x(0);
        if (target != g_tlv_get) {
            if (g_tlv_get || target < tlv_low || target >= tlv_high || at < 0x10000 || (at & 7) || !vm_is_mapped(at) || *(u64 *)at != target) return false;
            g_tlv_get = target;
        }
        Regs r{};
        r.gp[0] = at;
        invoke_intel(target, &r, nullptr, 0);
        x(0, r.gp[0]);  // every other register is unchanged, as ARM code expects here
        return true;
    }
    static u64 tlv_low, tlv_high;

    void intel_call(u64 target) {
        if (target < 0x10000) { report("jump to a bad address", target); ExitProcess(134); }
        last_call = target;
        if (thread_local_address(target)) return;
        if (Special **s = g_special.find(target)) { (this->*(*s)->handler)(**s); return; }
        if (g_trace) { char text[256]; LOG_INFO("arm: call %s", describe_address(target, text, sizeof text)); }
        plain_call(target);
    }

    // ---- Intel calls ARM ------------------------------------------------------------------------
    static Signature *find_arm_signature(u64 target, const Regs *r) {
        if (Signature **known = g_arm_signatures.find(target)) return *known;
        Signature *found = nullptr;
        for (int i = 0; i < 2 && !found; i++) {  // is it a block? the block is the first argument, or the second after a result address
            u64 block = r->gp[i];
            if (block < 0x10000 || (block & 7) || !vm_is_mapped(block) || !vm_is_mapped(block + 39) || ((u64 *)block)[2] != target) continue;
            u32 flags = ((u32 *)block)[2];
            u64 descriptor = ((u64 *)block)[3];
            if (!(flags & 1u << 30) || !vm_is_mapped(descriptor)) break;
            const char *types = *(const char **)(descriptor + 16 + (flags & 1u << 25 ? 16 : 0));
            if (types && vm_is_mapped((u64)types)) found = new Signature(parse_signature(types));
        }
        if (found && found->plain) { delete found; found = nullptr; }
        g_arm_signatures.set(target, found);
        return *g_arm_signatures.find(target);
    }

    void run(u64 target, Regs *r, const u64 *intel_stack) {
        Signature *s = find_arm_signature(target, r);
        // The bridge may be in the middle of reading ARM arguments when this runs, so every register comes back.
        u64 pc = jit->GetPC(), sp = jit->GetSP();
        auto saved = jit->GetRegisters();
        auto saved_v = jit->GetVectors();
        if (sp < (u64)stack + 0x10000) stop_with_error("the ARM stack is full");
        u8 *spare = (u8 *)((sp & ~15ull) - 1024 - (s ? 8192 : 0));
        u64 low = (u64)spare - 1024, result = 0;
        if (!s) {
            for (int i = 0; i < 6; i++) x(i, r->gp[i]);
            x(6, intel_stack[0]);
            x(7, intel_stack[1]);
            for (int i = 0; i < 8; i++) jit->SetVector(i, r->fp[i]);
            memcpy((void *)low, intel_stack + 2, 64);
        } else {
            IntelSide from;
            memcpy(from.gp, r->gp, sizeof from.gp);
            memcpy(from.fp, r->fp, sizeof from.fp);
            from.stack = (u64 *)intel_stack;
            ArmSide to{};
            to.stack = (u8 *)low;
            alignas(16) u8 value[4096];
            if (in_memory(s->result)) { result = from.gp[from.ni++]; to.x[8] = result; }
            for (auto &t : s->args) { from.get(t, value); to.put(t, value, spare); }
            for (int i = 0; i < 9; i++) x(i, to.x[i]);
            for (int i = 0; i < 8; i++) jit->SetVector(i, to.v[i]);
        }
        tls = (u64)get_thread_data();  // Mac ARM code finds its thread data here, laid out as on Intel
        jit->SetSP(low);
        x(29, 0);
        x(30, (u64)g_return_spot);
        jit->SetPC(target);
        depth++;
        for (;;) {
            jit->Run();
            jit->ClearHalt(HaltReason::UserDefined1);
            u32 n = svc;
            svc = 0;
            if (n == SVC_RETURN) break;
            if (n != SVC_CALL) { report("the translator stopped", jit->GetPC()); ExitProcess(134); }
            intel_call(jit->GetPC() - 4);
            jit->SetPC(go ? go : x(30));
            go = 0;
        }
        depth--;
        r->gp[0] = x(0);
        r->gp[1] = x(1);
        r->fp[0] = jit->GetVector(0);
        r->fp[1] = jit->GetVector(1);
        if (s && s->result.is_struct && s->result.size) {
            const Type &t = s->result;
            u8 bytes[32] = {};
            int n = t.float_group();
            for (int i = 0; i < n; i++) { Vec v = jit->GetVector(i); memcpy(bytes + t.fields[i].offset, &v, t.fields[i].size); }
            if (!n && t.size <= 16) memcpy(bytes, r->gp, t.size);
            if (result) { if (n) memcpy((void *)result, bytes, t.size); r->gp[0] = result; }
            else {
                bool is_fp[2];
                IntelSide::halves(t, is_fp);
                u64 words[2];
                memcpy(words, bytes, 16);
                int f = 0, g = 0;
                for (u32 k = 0; k < (t.size + 7) / 8; k++) { if (is_fp[k]) r->fp[f++] = {words[k], 0}; else r->gp[g++] = words[k]; }
            }
        }
        jit->SetRegisters(saved);
        jit->SetVectors(saved_v);
        jit->SetPC(pc);
        jit->SetSP(sp);
    }
};
u64 ArmThread::tlv_low, ArmThread::tlv_high;

static ArmThread *this_thread() {
    auto *t = (ArmThread *)TlsGetValue(g_thread_slot);
    if (!t) TlsSetValue(g_thread_slot, t = new ArmThread);
    return t;
}

extern "C" MAC void run_arm(u64 target, Regs *r, const u64 *stack) { this_thread()->run(target, r, stack); }

extern "C" int arm_handle_fault(EXCEPTION_POINTERS *e) {
    auto *record = e->ExceptionRecord;
    if (!g_arm_active || record->ExceptionInformation[0] != 8 || !is_arm_code(e->ContextRecord->Rip)) return 0;
    e->ContextRecord->R11 = e->ContextRecord->Rip;
    e->ContextRecord->Rip = (u64)arm_entry;
    return 1;
}

extern "C" void arm_report_crash(void) {
    if (!g_arm_active) return;
    if (auto *t = (ArmThread *)TlsGetValue(g_thread_slot); t && t->depth) t->report("ARM code was active", t->jit->GetPC());
}

// ---- Start -----------------------------------------------------------------------------------------
static void read_methods(u64 list) {
    if (!list) return;
    u32 flags = ((u32 *)list)[0], count = ((u32 *)list)[1];
    for (u32 i = 0; i < count; i++) {
        u64 types, imp;
        if (flags & 0x80000000) {
            int32_t *entry = (int32_t *)(list + 8 + i * 12);
            types = (u64)&entry[1] + entry[1];
            imp = (u64)&entry[2] + entry[2];
        } else {
            u64 *entry = (u64 *)(list + 8 + i * 24);
            types = entry[1];
            imp = entry[2];
        }
        Signature s = parse_signature((const char *)types);
        g_arm_signatures.set(imp, s.plain ? nullptr : new Signature(s));
    }
}
static void read_class(u64 object) {
    u64 data = ((u64 *)object)[4] & ~7ull;
    if (data) read_methods(((u64 *)data)[4]);
}

extern "C" void arm_start(void *main_image) {
    auto *image = (MacImage *)main_image;
    g_thread_slot = TlsAlloc();
    g_monitor = new ExclusiveMonitor(256);
    g_trace = getenv("ROBLOX_ARM_TRACE") != nullptr;
    MacImage *system = cache_image_by_path("/usr/lib/libSystem.B.dylib"), *objc = cache_image_by_path("/usr/lib/libobjc.A.dylib");
    MacImage *foundation = cache_image_by_path("/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation");
    auto in_system = [&](const char *name) { return find_symbol(system, name, 0, nullptr); };
    auto in_objc = [&](const char *name) { return find_symbol(objc, name, 0, nullptr); };
    MacImage *dyld_library = cache_image_by_path("/usr/lib/system/libdyld.dylib");  // holds the thread-variable getter
    ArmThread::tlv_low = (u64)dyld_library->vm_lo;
    ArmThread::tlv_high = (u64)dyld_library->vm_hi;
    g_dlopen = in_system("_dlopen");
    g_dlsym = in_system("_dlsym");
    keep_types_private(image);
    int missing = 0;
    auto add = [&](u64 address, Special s) {
        if (!address || !s.target) { LOG_WARNING("arm: %s was not found", s.name); missing++; return; }
        g_special.set(address, new Special(s));
    };
    g_msg_send = in_objc("_objc_msgSend");
    g_msg_send_stret = in_objc("_objc_msgSend_stret");
    g_super2 = in_objc("_objc_msgSendSuper2");
    g_super2_stret = in_objc("_objc_msgSendSuper2_stret");
    g_register_name = in_objc("_sel_registerName");
    g_get_class = in_objc("_object_getClass");
    g_get_method = in_objc("_class_getInstanceMethod");
    g_get_types = in_objc("_method_getTypeEncoding");
    g_get_superclass = in_objc("_class_getSuperclass");
    add(g_msg_send, {&ArmThread::do_message, g_msg_send, {}, 0, "objc_msgSend"});
    add(in_objc("_imp_implementationWithBlock"), {&ArmThread::do_block_method, in_objc("_imp_implementationWithBlock"), {}, 0, "imp_implementationWithBlock"});
    add(g_super2, {&ArmThread::do_super_message, g_super2, {}, 0, "objc_msgSendSuper2"});

    static const struct { const char *name, *to; int index; } variadic[] = {
        {"_printf", "_vprintf", 1}, {"_fprintf", "_vfprintf", 2}, {"_sprintf", "_vsprintf", 2}, {"_snprintf", "_vsnprintf", 3}, {"_sscanf", "_vsscanf", 2}, {"_sscanf_l", "_vsscanf_l", 3}, {"_asprintf", "_vasprintf", 2}, {"_asprintf_l", "_vasprintf_l", 3}, {"_snprintf_l", "_vsnprintf_l", 4}, {"_swprintf", "_vswprintf", 3}, {"_syslog", "_vsyslog", 2}};
    for (auto &v : variadic) add(in_system(v.name), {&ArmThread::do_variadic, in_system(v.to), {}, v.index, v.name});
    add(find_symbol(foundation, "_NSLog", 0, nullptr), {&ArmThread::do_variadic, find_symbol(foundation, "_NSLogv", 0, nullptr), {}, 1, "NSLog"});
    static const struct { const char *name; int index; } lists[] = {{"_vprintf", 1}, {"_vfprintf", 2}, {"_vsprintf", 2}, {"_vsnprintf", 3}, {"_vsscanf", 2}, {"_vasprintf", 2}};
    for (auto &l : lists) add(in_system(l.name), {&ArmThread::do_list, in_system(l.name), {}, l.index, l.name});
    for (const char *name : {"_open", "_fcntl", "_ioctl", "_sem_open"}) add(in_system(name), {&ArmThread::do_optional_arguments, in_system(name), {}, 2, name});
    add(in_system("_openat"), {&ArmThread::do_optional_arguments, in_system("_openat"), {}, 3, "openat"});
    // On ARM the plain names mean what Intel calls $INODE64; long double is a plain double.
    static const char *const renamed[][2] = {
        {"_stat", "_stat$INODE64"}, {"_lstat", "_lstat$INODE64"}, {"_fstat", "_fstat$INODE64"}, {"_statfs", "_statfs$INODE64"}, {"_fstatfs", "_fstatfs$INODE64"}, {"_opendir", "_opendir$INODE64"},
        {"_readdir", "_readdir$INODE64"}, {"_readdir_r", "_readdir_r$INODE64"}, {"_scandir", "_scandir$INODE64"}, {"_fdopendir", "_fdopendir$INODE64"}, {"_strtold", "_strtod"}, {"_strtold_l", "_strtod_l"}, {"_wcstold", "_wcstod"}};
    for (auto &n : renamed) add(in_system(n[0]), {&ArmThread::do_redirect, in_system(n[1]), {}, 0, n[0]});
    for (const char *name : {"___sincosf_stret", "___mulsc3"}) add(in_system(name), {&ArmThread::do_sincosf, in_system(name), {}, 0, name});
    add(in_system("_dlsym"), {&ArmThread::do_dlsym, in_system("_dlsym"), {}, 0, "dlsym"});
    MacImage *hitoolbox = cache_image_by_path("/System/Library/Frameworks/Carbon.framework/Versions/A/Frameworks/HIToolbox.framework/Versions/A/HIToolbox");
    u64 layout_key = find_symbol(hitoolbox, "_kTISPropertyUnicodeKeyLayoutData", 0, nullptr), input_source = find_symbol(hitoolbox, "_TISGetInputSourceProperty", 0, nullptr);
    g_layout_key = layout_key ? *(u64 *)layout_key : 0;
    u64 languages_key = find_symbol(hitoolbox, "_kTISPropertyInputSourceLanguages", 0, nullptr);
    g_languages_key = languages_key ? *(u64 *)languages_key : 0;
    MacImage *core = cache_image_by_path("/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation");
    g_data_create = find_symbol(core, "_CFDataCreate", 0, nullptr);
    g_cf_retain = find_symbol(core, "_CFRetain", 0, nullptr);
    g_string_create = find_symbol(core, "_CFStringCreateWithCharacters", 0, nullptr);
    g_array_create = find_symbol(core, "_CFArrayCreate", 0, nullptr);
    g_array_callbacks = find_symbol(core, "_kCFTypeArrayCallBacks", 0, nullptr);
    add(input_source, {&ArmThread::do_input_source, input_source, {}, 0, "TISGetInputSourceProperty"});
    for (const char *name : {"_TISCopyCurrentKeyboardLayoutInputSource", "_TISCopyCurrentKeyboardInputSource"}) {
        u64 copy = find_symbol(hitoolbox, name, 0, nullptr);
        add(copy, {&ArmThread::do_copy_input_source, copy, {}, 0, name});
    }
    add(in_system("___chkstk_darwin"), {&ArmThread::do_nothing, 1, {}, 0, "chkstk"});
    add(in_system("_sys_icache_invalidate"), {&ArmThread::do_icache, 1, {}, 0, "sys_icache_invalidate"});
    for (const char *name : {"_setjmp", "__setjmp"}) add(in_system(name), {&ArmThread::do_setjmp, 1, {}, 0, name});
    for (const char *name : {"_longjmp", "__longjmp"}) add(in_system(name), {&ArmThread::do_longjmp, 1, {}, 0, name});
    for (const char *name : {"_getcontext", "_setcontext", "_makecontext"}) {
        u64 a = in_system(name);
        if (!a) a = find_symbol(cache_image_by_path("/usr/lib/libc++abi.dylib"), name, 0, nullptr);
        add(a, {&ArmThread::do_unsupported, 1, {}, 0, name});
    }
    for (const char *name : {"__Unwind_Resume", "__Unwind_RaiseException", "__Unwind_Backtrace", "__Unwind_GetIP", "__Unwind_DeleteException", "__Unwind_GetLanguageSpecificData", "__Unwind_GetRegionStart", "__Unwind_SetGR", "__Unwind_SetIP"})
        add(in_system(name), {&ArmThread::do_in_arm, 1, {}, 0, name});
    add(in_objc("___objc_personality_v0"), {&ArmThread::do_in_arm, 1, {}, 0, "___gxx_personality_v0"});
#define RECT "{CGRect={CGPoint=dd}{CGSize=dd}}"
#define TIME "{CMTime=qiIq}"
    static const struct { const char *library, *name, *types; } structs[] = {
        {"/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation", "_NSInsetRect", RECT RECT "dd"},
        {"/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation", "_NSPointInRect", "B{CGPoint=dd}" RECT},
        {"/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit", "_NSRectFill", "v" RECT},
        {"/System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics", "_CGDisplayBounds", RECT "I"},
        {"/System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics", "_CGRectGetHeight", "d" RECT},
        {"/System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics", "_CGRectGetWidth", "d" RECT},
        {"/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation", "_CFUUIDGetConstantUUIDWithBytes", "^v^vCCCCCCCCCCCCCCCC"},
        {"/System/Library/Frameworks/CoreMedia.framework/Versions/A/CoreMedia", "_CMTimeMake", TIME "qi"},
        {"/System/Library/Frameworks/CoreMedia.framework/Versions/A/CoreMedia", "_CMTimeGetSeconds", "d" TIME},
        {"/System/Library/Frameworks/CoreMedia.framework/Versions/A/CoreMedia", "_CMTimeCompare", "i" TIME TIME},
        {"/System/Library/Frameworks/CoreMedia.framework/Versions/A/CoreMedia", "_CMTimeAdd", TIME TIME TIME},
        {"/System/Library/Frameworks/CoreMedia.framework/Versions/A/CoreMedia", "_CMTimeSubtract", TIME TIME TIME},
        {"/System/Library/Frameworks/CoreMedia.framework/Versions/A/CoreMedia", "_CMTimeMakeWithSeconds", TIME "di"},
        {"/System/Library/Frameworks/CoreMedia.framework/Versions/A/CoreMedia", "_CMTimeConvertScale", TIME TIME "iI"},
        {"/System/Library/Frameworks/CoreMedia.framework/Versions/A/CoreMedia", "_CMSampleBufferGetPresentationTimeStamp", TIME "^v"},
        {"/System/Library/Frameworks/CoreMedia.framework/Versions/A/CoreMedia", "_CMSampleBufferGetDecodeTimeStamp", TIME "^v"},
        {"/System/Library/Frameworks/CoreMedia.framework/Versions/A/CoreMedia", "_CMSampleBufferGetDuration", TIME "^v"},
        {"/System/Library/Frameworks/VideoToolbox.framework/Versions/A/VideoToolbox", "_VTCompressionSessionEncodeFrame", "i^v^v" TIME TIME "^v^v^I"},
        {"/System/Library/Frameworks/VideoToolbox.framework/Versions/A/VideoToolbox", "_VTCompressionSessionCompleteFrames", "i^v" TIME},
        {"/System/Library/Frameworks/QuartzCore.framework/Versions/A/QuartzCore", "_CAFrameRateRangeMake", "{CAFrameRateRange=fff}fff"},
        {"/System/Library/Frameworks/CoreVideo.framework/Versions/A/CoreVideo", "_CVImageBufferGetCleanRect", RECT "^v"},
    };
    for (auto &f : structs) {
        u64 a = find_symbol(cache_image_by_path(f.library), f.name, 0, nullptr);
        add(a, {&ArmThread::do_signature, a, parse_signature(f.types), 0, f.name});
    }

    u8 *command = image->header + sizeof(mach_header_64);
    int classes = 0;
    g_main_low = (u64)image->vm_lo;
    g_main_high = (u64)image->vm_hi;
    for (u32 i = 0; i < ((mach_header_64 *)image->header)->ncmds; i++) {
        auto *segment = (segment_command_64 *)command;
        auto *section = (section_64 *)(segment + 1);
        for (u32 k = 0; segment->cmd == LC_SEGMENT_64 && k < segment->nsects; k++) {
            u64 at = section[k].addr + image->offset, count = section[k].size / 8;
            bool class_list = !strncmp(section[k].sectname, "__objc_classlist", 16), category_list = !strncmp(section[k].sectname, "__objc_catlist", 16);
            if (image->offset || !(class_list || category_list)) continue;
            for (u64 n = 0; n < count; n++, classes++) {
                u64 object = ((u64 *)at)[n];
                if (class_list) { read_class(object); read_class(*(u64 *)object); }
                else { read_methods(((u64 *)object)[2]); read_methods(((u64 *)object)[3]); }
            }
        }
        command += segment->cmdsize;
    }
    LOG_INFO("arm: ready, %d classes and categories read, %d functions not found", classes, missing);
}

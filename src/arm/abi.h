// Moves call arguments between the ARM Mac and Intel Mac calling conventions, guided by Objective-C type encodings.
#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <vector>

using u8 = uint8_t;
using u32 = uint32_t;
using u64 = uint64_t;
using i64 = int64_t;
using Vec = std::array<u64, 2>;

struct Field {
    u32 offset, size;
    bool fp;
};

struct Type {
    u32 size = 0, align = 1;
    bool is_struct = false, is_signed = false;
    std::vector<Field> fields;

    bool fp() const { return !is_struct && fields.size() == 1 && fields[0].fp; }
    // ARM: up to four floats of the same size travel in vector registers.
    int float_group() const {
        if (!is_struct || fields.empty() || fields.size() > 4) return 0;
        for (auto &f : fields)
            if (!f.fp || f.size != fields[0].size) return 0;
        return (int)fields.size();
    }
    bool simple() const { return !is_struct; }
};

struct Signature {
    Type result;
    std::vector<Type> args;
    int fixed = -1;          // number of fixed arguments when the function takes "..."
    int format = -1;         // which argument is the format text
    bool format_is_object = false;
    bool plain = true;       // same registers on both sides, no translation needed
};

namespace encoding {
inline void skip_digits(const char *&p) {
    if (*p == '-' || *p == '+') p++;
    while (*p >= '0' && *p <= '9') p++;
}
inline void add(Type &into, const Type &part, bool is_union) {
    u32 at = is_union ? 0 : (into.size + part.align - 1) & ~(part.align - 1);
    for (auto &f : part.fields) into.fields.push_back({at + f.offset, f.size, f.fp});
    into.align = into.align > part.align ? into.align : part.align;
    u32 end = at + part.size;
    into.size = into.size > end ? into.size : end;
}
inline Type parse(const char *&p) {
    while (*p && strchr("rnNoORVA", *p)) p++;
    Type t;
    auto scalar = [&](u32 size, bool fp, bool is_signed = false) {
        t.size = t.align = size;
        t.is_signed = is_signed;
        t.fields = {{0, size, fp}};
    };
    char c = *p;
    if (!c) return t;
    p++;
    switch (c) {
        case 'c': scalar(1, false, true); break;
        case 'C': case 'B': scalar(1, false); break;
        case 's': scalar(2, false, true); break;
        case 'S': scalar(2, false); break;
        case 'i': case 'l': scalar(4, false, true); break;
        case 'I': case 'L': scalar(4, false); break;
        case 'q': case 'Q': case '*': case '#': case ':': case '?': scalar(8, false); break;
        case 'f': scalar(4, true); break;
        case 'd': case 'D': scalar(8, true); break;
        case 'v': break;
        case '^': parse(p); t = Type(); scalar(8, false); break;
        case '@':
            scalar(8, false);
            if (*p == '?') p++;
            if (*p == '"') { p++; while (*p && *p++ != '"'); }
            if (*p == '<') { int depth = 0; do { if (*p == '<') depth++; if (*p == '>') depth--; } while (*p++ && depth); }
            break;
        case 'b': { u32 bits = 0; while (*p >= '0' && *p <= '9') bits = bits * 10 + (*p++ - '0'); scalar(bits > 32 ? 8 : 4, false); break; }
        case '[': {
            u32 count = 0;
            while (*p >= '0' && *p <= '9') count = count * 10 + (*p++ - '0');
            Type item = parse(p);
            if (*p == ']') p++;
            t.is_struct = true;
            for (u32 i = 0; i < count && i < 4096; i++) add(t, item, false);
            break;
        }
        case '{': case '(': {
            char close = c == '{' ? '}' : ')';
            const char *q = p;
            int depth = 0;
            while (*q && *q != '=' && !(depth == 0 && *q == close)) q++;
            bool body = *q == '=';
            p = body ? q + 1 : q;
            t.is_struct = true;
            while (*p && *p != close) {
                if (*p == '"') { p++; while (*p && *p++ != '"'); continue; }
                Type part = parse(p);
                add(t, part, c == '(');
            }
            if (*p == close) p++;
            t.size = (t.size + t.align - 1) & ~(t.align - 1);
            break;
        }
        default: scalar(8, false);
    }
    return t;
}
}  // namespace encoding

inline Signature parse_signature(const char *text) {
    Signature s;
    const char *p = text;
    s.result = encoding::parse(p);
    encoding::skip_digits(p);
    while (*p && *p != '.') {
        s.args.push_back(encoding::parse(p));
        encoding::skip_digits(p);
    }
    int ints = 0, floats = 0;
    s.plain = s.result.simple() || (s.result.size == 16 && (s.result.float_group() == 2 || (s.result.fields.size() == 2 && !s.result.fields[0].fp && !s.result.fields[1].fp)));
    for (auto &a : s.args) {
        bool pair = a.is_struct && a.size == 16 && a.fields.size() == 2 && a.fields[0].size == 8 && a.fields[1].size == 8;
        if (a.simple()) (a.fp() ? floats : ints)++;
        else if (pair && a.float_group() == 2) floats += 2;
        else if (pair && !a.fields[0].fp && !a.fields[1].fp) ints += 2;
        else s.plain = false;
    }
    if (ints > 6 || floats > 8) s.plain = false;
    return s;
}

// The integer and vector registers and the stack of one side of a call.
struct ArmSide {
    u64 x[9];  // x8 is the address for big results
    Vec v[8];
    u8 *stack;
    int nx = 0, nv = 0;
    u64 used = 0;

    u8 *slot(u64 size, u64 align) {
        used = (used + align - 1) & ~(align - 1);
        u8 *at = stack + used;
        used += size;
        return at;
    }
    void get(const Type &t, u8 *out) {
        if (int n = t.float_group()) {
            u32 z = t.fields[0].size;
            if (nv + n <= 8) { for (int i = 0; i < n; i++) memcpy(out + t.fields[i].offset, &v[nv++], z); }
            else { nv = 8; memcpy(out, slot(t.size, z), t.size); }
        } else if (t.is_struct && t.size > 16) {
            u64 at;
            if (nx < 8) at = x[nx++]; else memcpy(&at, slot(8, 8), 8);
            memcpy(out, (void *)at, t.size);
        } else if (t.is_struct) {
            int n = (t.size + 7) / 8;
            if (nx + n <= 8) { memcpy(out, &x[nx], t.size); nx += n; }
            else { nx = 8; memcpy(out, slot(n * 8, 8), t.size); }
        } else if (t.fp()) {
            if (nv < 8) memcpy(out, &v[nv++], t.size); else memcpy(out, slot(t.size, t.size), t.size);
        } else {
            if (nx < 8) memcpy(out, &x[nx++], t.size); else memcpy(out, slot(t.size, t.size), t.size);
        }
    }
    void put(const Type &t, const u8 *in, u8 *&spare) {
        if (int n = t.float_group()) {
            u32 z = t.fields[0].size;
            if (nv + n <= 8) { for (int i = 0; i < n; i++) { v[nv] = {}; memcpy(&v[nv++], in + t.fields[i].offset, z); } }
            else { nv = 8; memcpy(slot(t.size, z), in, t.size); }
        } else if (t.is_struct && t.size > 16) {
            u64 at = (u64)spare;
            memcpy(spare, in, t.size);
            spare += (t.size + 15) & ~15u;
            if (nx < 8) x[nx++] = at; else memcpy(slot(8, 8), &at, 8);
        } else if (t.is_struct) {
            int n = (t.size + 7) / 8;
            u64 words[2] = {};
            memcpy(words, in, t.size);
            if (nx + n <= 8) { for (int i = 0; i < n; i++) x[nx++] = words[i]; }
            else { nx = 8; memcpy(slot(n * 8, 8), words, n * 8); }
        } else if (t.fp()) {
            if (nv < 8) { v[nv] = {}; memcpy(&v[nv++], in, t.size); } else memcpy(slot(t.size, t.size), in, t.size);
        } else {
            u64 wide = widen(t, in);
            if (nx < 8) x[nx++] = wide; else memcpy(slot(t.size, t.size), in, t.size);
        }
    }
    static u64 widen(const Type &t, const u8 *in) {
        u64 value = 0;
        memcpy(&value, in, t.size);
        if (t.is_signed && t.size < 4) {
            int shift = 32 - t.size * 8;
            value = (u32)((int32_t)((u32)value << shift) >> shift);
        }
        return value;
    }
};

struct IntelSide {
    u64 gp[6];
    Vec fp[8];
    u64 *stack;
    int ni = 0, nf = 0;
    u64 used = 0;  // in 8-byte words

    // Which halves of a small struct travel in vector registers; false when it goes through memory.
    static bool halves(const Type &t, bool is_fp[2]) {
        if (t.size > 16 || !t.size) return false;
        is_fp[0] = is_fp[1] = true;
        for (auto &f : t.fields)
            if (!f.fp) is_fp[f.offset / 8] = false;
        return true;
    }
    void get(const Type &t, u8 *out) {
        bool is_fp[2];
        if (!t.is_struct) {
            if (t.fp()) { if (nf < 8) memcpy(out, &fp[nf++], t.size); else memcpy(out, &stack[used++], t.size); }
            else if (ni < 6) memcpy(out, &gp[ni++], t.size);
            else memcpy(out, &stack[used++], t.size);
            return;
        }
        int n = (t.size + 7) / 8;
        if (halves(t, is_fp)) {
            int f = 0;
            for (int i = 0; i < n; i++) f += is_fp[i];
            if (nf + f <= 8 && ni + n - f <= 6) {
                u64 words[2];
                for (int i = 0; i < n; i++) words[i] = is_fp[i] ? fp[nf++][0] : gp[ni++];
                memcpy(out, words, t.size);
                return;
            }
        }
        memcpy(out, &stack[used], t.size);
        used += n;
    }
    void put(const Type &t, const u8 *in) {
        bool is_fp[2];
        if (!t.is_struct) {
            if (t.fp()) {
                if (nf < 8) { fp[nf] = {}; memcpy(&fp[nf++], in, t.size); } else { stack[used] = 0; memcpy(&stack[used++], in, t.size); }
            } else {
                u64 wide = ArmSide::widen(t, in);
                if (ni < 6) gp[ni++] = wide; else stack[used++] = wide;
            }
            return;
        }
        int n = (t.size + 7) / 8;
        if (halves(t, is_fp)) {
            int f = 0;
            for (int i = 0; i < n; i++) f += is_fp[i];
            if (nf + f <= 8 && ni + n - f <= 6) {
                u64 words[2] = {};
                memcpy(words, in, t.size);
                for (int i = 0; i < n; i++) { if (is_fp[i]) fp[nf++] = {words[i], 0}; else gp[ni++] = words[i]; }
                return;
            }
        }
        memcpy(&stack[used], in, t.size);
        used += n;
    }
};

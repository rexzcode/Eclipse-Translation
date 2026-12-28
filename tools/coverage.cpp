// Reads an ARM Mac program (never runs it) and lists instructions the translator does not know.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <thread>
#include <vector>
#include <boost/variant/get.hpp>
#include "dynarmic/frontend/A64/a64_location_descriptor.h"
#include "dynarmic/frontend/A64/translate/a64_translate.h"
#include "dynarmic/ir/basic_block.h"
#include "dynarmic/ir/opcodes.h"
#include "dynarmic/ir/terminal.h"
using namespace Dynarmic; using u32 = uint32_t; using u64 = uint64_t;
static bool known(u32 w) {
    A64::LocationDescriptor at{0x1000, FP::FPCR{}}; IR::Block b{at}; A64::TranslateSingleInstruction(b, at, w);
    if (b.HasTerminal()) { auto t = b.GetTerminal(); if (boost::get<IR::Term::Interpret>(&t)) return false; }
    for (auto &i : b) if (i.GetOpcode() == IR::Opcode::A64ExceptionRaised) return false;
    return true; }
int main(int, char **v) {
    FILE *f = fopen(v[1], "rb"); if (!f) return 1; fseek(f, 0, SEEK_END); std::vector<uint8_t> d(ftell(f)); rewind(f); if (fread(d.data(), 1, d.size(), f) != d.size()) return 1;
    std::vector<u32> words; const uint8_t *c = d.data() + 32; u32 n; memcpy(&n, d.data() + 16, 4);
    for (u32 i = 0; i < n; i++) { u32 k[2]; memcpy(k, c, 8); if (k[0] == 0x19) { u32 ns; memcpy(&ns, c + 64, 4); for (u32 s = 0; s < ns; s++) { const uint8_t *q = c + 72 + s * 80; if (strncmp((char *)q, "__text", 16)) continue;
        u64 z; u32 o; memcpy(&z, q + 40, 8); memcpy(&o, q + 48, 4); if (o + z > d.size()) return 1; words.resize(z / 4); memcpy(words.data(), d.data() + o, z / 4 * 4); } } c += k[1]; }
    size_t total = words.size(); std::sort(words.begin(), words.end()); std::vector<std::pair<u32, u32>> u; for (u32 w : words) if (u.empty() || u.back().first != w) u.push_back({w, 1}); else u.back().second++;
    const int T = 8; std::vector<std::vector<std::pair<u32, u32>>> miss(T); std::vector<std::thread> ts;
    for (int t = 0; t < T; t++) ts.emplace_back([&, t] { for (size_t i = t; i < u.size(); i += T) if (!known(u[i].first)) miss[t].push_back(u[i]); }); for (auto &t : ts) t.join();
    u64 bad = 0; FILE *o = fopen(v[2], "w"); for (auto &m : miss) for (auto &p : m) { bad += p.second; fprintf(o, "%08x %u\n", p.first, p.second); } fclose(o);
    printf("%zu instructions, %zu different, %llu not known (%.4f%%)\n", total, u.size(), (unsigned long long)bad, 100.0 * bad / total); }

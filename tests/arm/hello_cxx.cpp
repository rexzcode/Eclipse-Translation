// Checks the ARM C++ library, errors included, inside the same Mac folder.
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <regex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>
static int bad, total;
static void check(const char *n, bool ok) { total++; bad += !ok; printf("%-6s %s\n", ok ? "ok" : "FAILED", n); }
struct Base { virtual ~Base() {} virtual int f() { return 1; } }; struct Other { virtual ~Other() {} int o = 3; };
struct Derived : Base, Other { int f() override { return 2; } };
static int cleaned; struct Clean { ~Clean() { cleaned++; } };
struct Own : std::runtime_error { int code; Own(int c) : std::runtime_error("own error"), code(c) {} };
[[gnu::noinline]] static int thrower(int k) {
    Clean c;
    if (k == 1) throw 42;
    if (k == 2) throw Own(7);
    if (k == 3) return (int)std::string("abc").at(10);
    if (k == 4) return std::stoi("nope");
    if (k == 5) throw std::make_unique<int>(5);
    return k;
}
[[gnu::noinline]] static int middle(int k) { Clean c; std::vector<int> v(100, k); return thrower(v[50]) + 1; }
static std::string start = "made before main, long enough to need memory"; thread_local std::string per_thread = "per-thread text that is long enough too";
int main() {
    check("strings before main", start.size() == 44); std::string s = "short"; s.insert(0, "a "); s += " and then something much longer than before"; check("string editing", s.find("much") == 27 && s.substr(0, 7) == "a short");
    try { middle(1); check("throw int", false); } catch (int v) { check("throw int", v == 42 && cleaned == 2); }
    try { middle(2); check("own error type", false); } catch (const std::exception &e) { auto *o = dynamic_cast<const Own *>(&e); check("own error type", o && o->code == 7 && !strcmp(e.what(), "own error")); }
    try { middle(3); check("out_of_range from the library", false); } catch (const std::out_of_range &) { check("out_of_range from the library", true); }
    try { middle(4); check("invalid_argument from stoi", false); } catch (const std::logic_error &e) { check("invalid_argument from stoi", strstr(e.what(), "stoi")); }
    try { try { middle(5); } catch (...) { throw; } } catch (std::unique_ptr<int> &p) { check("rethrow", *p == 5); }
    std::exception_ptr kept; try { middle(2); } catch (...) { kept = std::current_exception(); } try { std::rethrow_exception(kept); } catch (Own &o) { check("exception_ptr", o.code == 7); }
    check("all cleaned up", cleaned == 12);
    Base *b = new Derived; check("dynamic_cast", dynamic_cast<Derived *>(b) && dynamic_cast<Other *>(b)->o == 3 && b->f() == 2); delete b;
    std::ostringstream o; o << 1.5 << ' ' << 42 << ' ' << std::hex << 255 << ' ' << 2.25L; check("streams", o.str() == "1.5 42 ff 2.25"); check("to_string", std::to_string(3.25) == "3.250000" && std::to_wstring(1.5) == L"1.500000" && std::stod("2.5") == 2.5 && std::stold("1.25") == 1.25L);
    std::istringstream in("12 3.5 word"); int i; double d; std::string w; in >> i >> d >> w; check("reading streams", i == 12 && d == 3.5 && w == "word");
    std::map<std::string, int> m; std::unordered_map<std::string, int> u; for (int k = 0; k < 1000; k++) m[std::to_string(k)] = u[std::to_string(k)] = k; int sum = 0; for (auto &p : m) sum += p.second - u[p.first] + 1; check("maps", sum == 1000);
    std::mutex mu; std::condition_variable cv; int ready = 0; std::vector<std::thread> t; for (int k = 0; k < 6; k++) t.emplace_back([&, k] { per_thread += std::to_string(k); int caught = 0; for (int n = 0; n < 200; n++) try { middle(2); } catch (Own &) { caught++; } std::lock_guard l(mu); ready += caught == 200 && per_thread.back() == '0' + k; cv.notify_one(); });
    { std::unique_lock l(mu); cv.wait_for(l, std::chrono::seconds(20), [&] { return ready == 6; }); } for (auto &x : t) x.join(); check("6 threads throwing at once", ready == 6 && per_thread.back() == 'o');
    std::smatch r; std::string date = "on 2026-12-28"; check("regex", std::regex_search(date, r, std::regex("(\\d+)-(\\d+)")) && r[1] == "2026"); std::function<int(int)> f = [&](int v) { return v + i; }; check("function", f(1) == 13);
    { std::ofstream("/tmp/cxx.txt") << "line one\nline two\n"; } std::ifstream file("/tmp/cxx.txt"); std::string line; std::getline(file, line); std::getline(file, line); check("files", line == "line two" && std::filesystem::file_size("/tmp/cxx.txt") == 18 && std::filesystem::remove("/tmp/cxx.txt"));
    std::cout << "cout works" << std::endl; std::vector<std::string> v; for (int k = 0; k < 5000; k++) v.push_back(std::to_string((k * 7919) % 5000)); std::sort(v.begin(), v.end()); check("sorting strings", std::is_sorted(v.begin(), v.end()));
    auto t0 = std::chrono::steady_clock::now(); for (int k = 0; k < 2000; k++) try { middle(1); } catch (int) {} auto us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count(); printf("one throw and catch: %.1f us\n", us / 2000);
    printf("%d of %d checks passed\n", total - bad, total); exit(bad ? 1 : 0);
}

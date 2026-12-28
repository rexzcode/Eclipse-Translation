// How long the most frequent small calls take. Prints nanoseconds for each.
typedef unsigned long L;
int printf(const char *, ...); void exit(int); void *memcpy(void *, const void *, L); void *memset(void *, int, L); L strlen(const char *); int strcmp(const char *, const char *);
int pthread_key_create(L *, void *); void *pthread_getspecific(L); L clock_gettime_nsec_np(int); L mach_absolute_time(void); void *malloc(L); void free(void *); float sinf(float); int getpagesize(void);
int pthread_mutex_lock(void *); int pthread_mutex_unlock(void *); void *pthread_self(void);
static __thread volatile int tv = 3; static L mutex[8] = {0x32AAABA7};
static char a[4096], b[4096]; volatile L sink;
#define RUN(name, n, ...) { L t = clock_gettime_nsec_np(8); for (L i = 0; i < n; i++) { __VA_ARGS__; } t = clock_gettime_nsec_np(8) - t; printf("%-28s %6lu.%lu ns\n", name, t / n, t * 10 / n % 10); }
__attribute__((noinline)) static float work(float *p, int n) { float s = 0; for (int i = 0; i < n; i++) s = s * 0.5f + p[i]; return s; }
__attribute__((noinline)) static L leaf(L x) { __asm__ volatile(""); return x * 3; }
typedef L (*F)(L); static F volatile fp = leaf;
int main(void) {
    L key; pthread_key_create(&key, 0); memset(a, 'x', 100); memset(b, 'x', 100);
    for (int pass = 0; pass < 2; pass++) {
        RUN("ARM function call", 20000000, sink += leaf(i)) RUN("ARM call through pointer", 20000000, sink += fp(i)) RUN("ARM float loop, 1000 steps", 20000, sink += (L)work((float *)a, 1000))
        RUN("getpagesize (plain call)", 2000000, sink += getpagesize()) RUN("sinf", 2000000, sink += (L)sinf(i)) RUN("pthread_getspecific", 2000000, sink += (L)pthread_getspecific(key)) RUN("pthread_self", 2000000, sink += (L)pthread_self())
        RUN("thread variable", 2000000, sink += tv; __asm__ volatile("" ::: "memory")) RUN("memcpy 64", 2000000, memcpy(a + (i & 31), b, 64 + (i & 1))) RUN("memcpy 2000", 1000000, memcpy(a + (i & 31), b, 2000 + (i & 1)))
        RUN("memset 64", 2000000, memset(a, i, 64 + (i & 1))) RUN("strlen 100", 2000000, sink += strlen(b + (i & 1))) RUN("strcmp 100", 2000000, sink += strcmp(a, b)) RUN("mach_absolute_time", 2000000, sink += mach_absolute_time())
        RUN("malloc + free 64", 1000000, void *p = malloc(64); *(volatile char *)p = 1; free(p)) RUN("mutex lock + unlock", 1000000, pthread_mutex_lock(mutex); pthread_mutex_unlock(mutex))
    }
    exit(0);
}

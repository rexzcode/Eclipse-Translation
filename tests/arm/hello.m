// An ARM Mac program that uses the real Intel libraries. Built without Apple's SDK, so everything it uses is declared here.
typedef unsigned long size_t; typedef double CGFloat; typedef signed char BOOL_; typedef unsigned long NSUInteger; typedef long NSInteger;
typedef struct { CGFloat x, y; } CGPoint; typedef struct { CGFloat w, h; } CGSize; typedef struct { CGPoint o; CGSize s; } CGRect;
typedef struct { long location, length; } CFRange;
int printf(const char *, ...); int snprintf(char *, size_t, const char *, ...); int sscanf(const char *, const char *, ...); int strcmp(const char *, const char *);
void *malloc(size_t); void free(void *); void qsort(void *, size_t, size_t, int (*)(const void *, const void *)); void exit(int); long double strtold(const char *, char **);
int pthread_create(void **, const void *, void *(*)(void *), void *); int pthread_join(void *, void **); double sin(double); double cos(double); float sinf(float); float cosf(float);
int setjmp(int *); void longjmp(int *, int); int stat(const char *, void *); int open(const char *, int, ...); long write(int, const void *, size_t); int close(int); int unlink(const char *);
typedef struct __va { void *p; } *unused_t; typedef __builtin_va_list va_list; int vsnprintf(char *, size_t, const char *, va_list);
typedef struct objc_object { Class isa; } *id_; void NSLog(id, ...);
__attribute__((objc_root_class)) @interface NSObject + (id)alloc; + (id)new; - (id)init; - (void)release; - (id)performSelector:(SEL)s; @end
@interface NSString : NSObject + (id)stringWithFormat:(NSString *)f, ...; - (const char *)UTF8String; - (NSUInteger)length; - (CFRange)rangeOfString:(NSString *)s; + (id)stringWithUTF8String:(const char *)s; @end
@interface NSConstantString : NSString @end
@interface NSArray : NSObject + (id)arrayWithObjects:(id)a, ...; - (NSUInteger)count; - (id)objectAtIndex:(NSUInteger)i; - (id)sortedArrayUsingComparator:(NSInteger (^)(id, id))c; @end
@interface NSValue : NSObject + (id)valueWithRect:(CGRect)r; - (CGRect)rectValue; + (id)valueWithSize:(CGSize)s; - (CGSize)sizeValue; @end
@interface NSNumber : NSValue + (id)numberWithDouble:(double)d; - (double)doubleValue; - (NSInteger)compare:(id)o; + (id)numberWithBool:(BOOL_)b; @end
@interface NSAutoreleasePool : NSObject @end
@interface NSInvocation : NSObject + (id)invocationWithMethodSignature:(id)s; - (void)setTarget:(id)t; - (void)setSelector:(SEL)s; - (void)setArgument:(void *)p atIndex:(NSInteger)i; - (void)getReturnValue:(void *)p; - (void)invoke; @end
@interface NSObject (More) - (id)methodSignatureForSelector:(SEL)s; @end
void *dispatch_get_global_queue(long, unsigned long); void dispatch_sync(void *, void (^)(void)); extern void *_NSConcreteStackBlock[32]; extern int __CFConstantStringClassReference[];
static int bad, total; static void check(const char *n, int ok) { total++; bad += !ok; printf("%-6s %s\n", ok ? "ok" : "FAILED", n); }
static int constructed; __attribute__((constructor)) static void before_main(void) { constructed = 7; }
static _Thread_local int tl = 5; static _Thread_local char tl_big[300];
static int cmp(const void *a, const void *b) { return *(int *)a - *(int *)b; }
static long counter; static void *worker(void *p) { tl += (int)(long)p; for (int i = 0; i < 50000; i++) __atomic_fetch_add(&counter, 1, 5); return (void *)(long)tl; }
static int lock_word; static long locked_count; static void *lock_worker(void *p) {
    for (int i = 0; i < 20000; i++) {
        while (__atomic_exchange_n(&lock_word, 1, 2)) { if (p) __asm__ volatile("wfe"); else __asm__ volatile("yield"); }
        locked_count++; __atomic_store_n(&lock_word, 0, 3); __asm__ volatile("sev");
    }
    return 0;
}
static int via_list(char *b, size_t n, const char *f, ...) { va_list l; __builtin_va_start(l, f); int r = vsnprintf(b, n, f, l); __builtin_va_end(l); return r; }
static int jump[48]; static void __attribute__((noinline)) leap(int v) { longjmp(jump, v); }
void *imp_implementationWithBlock(id); BOOL_ class_addMethod(Class, SEL, void *, const char *); Class objc_getClass(const char *);
int usleep(unsigned);
@interface NSObject (Blocks) - (double)extra:(double)p by:(int)q; - (CGRect)moved:(CGRect)r by:(int)q; @end
@interface Shape : NSObject { @public CGRect r; int n; } - (CGRect)grown:(CGRect)a by:(double)d flag:(BOOL_)f count:(int)c; - (CGSize)half:(CGSize)s; - (NSString *)title; @end
@implementation Shape
- (CGRect)grown:(CGRect)a by:(double)d flag:(BOOL_)f count:(int)c { n = c + f; a.o.x -= d; a.o.y -= d; a.s.w += 2 * d; a.s.h += 2 * d; r = a; return a; }
- (CGSize)half:(CGSize)s { s.w /= 2; s.h /= 2; return s; }
- (NSString *)title { return @"shape title"; }
@end
int main(int argc, char **argv) {
    printf("hello from ARM code, %d argument(s): %s\n", argc, argv[0]); check("constructor ran before main", constructed == 7);
    char b[200]; snprintf(b, sizeof b, "%d %s %.2f %c %ld %g", 42, "text", 3.14159, 'x', 1234567890123L, 1e10); check("snprintf", !strcmp(b, "42 text 3.14 x 1234567890123 1e+10"));
    via_list(b, sizeof b, "%s-%.1f-%d", "list", 2.5, -7); check("vsnprintf", !strcmp(b, "list-2.5--7"));
    int i1 = 0; double d1 = 0; sscanf("12 3.5", "%d %lf", &i1, &d1); check("sscanf", i1 == 12 && d1 == 3.5); check("strtold", strtold("2.75", 0) == 2.75L);
    int a[] = {5, 3, 9, 1, 7}; qsort(a, 5, 4, cmp); check("qsort calls back into ARM", a[0] == 1 && a[2] == 5 && a[4] == 9);
    volatile float ang = 0.5f; float s = sinf(ang), c = cosf(ang); check("sinf and cosf together", s > 0.479f && s < 0.480f && c > 0.877f && c < 0.878f);
    void *t[4]; for (long i = 0; i < 4; i++) pthread_create(&t[i], 0, worker, (void *)(i * 10)); int ok = 1; for (long i = 0; i < 4; i++) { void *r; pthread_join(t[i], &r); ok &= (long)r == 5 + i * 10; }
    check("thread-local values are separate", ok && tl == 5 && !tl_big[299]); check("4 threads", counter == 200000);
    { long m[3] = {-2, 0x1122334455667788, 0}; register long *base __asm__("x13") = m + 1; register long val __asm__("x14");
      __asm__ volatile(".inst 0x994001ae" : "=r"(val) : "r"(base) : "memory"); int o1 = val == 0x55667788;                /* ldapur w14, [x13] */
      __asm__ volatile(".inst 0xd95f81ae" : "=r"(val) : "r"(base) : "memory"); int o2 = val == -2;                        /* ldapur x14, [x13, #-8] */
      __asm__ volatile(".inst 0x995f81ae" : "=r"(val) : "r"(base) : "memory"); int o3 = val == 0xfffffffeL;               /* ldapur w14, [x13, #-8] */
      __asm__ volatile(".inst 0x999f81ae" : "=r"(val) : "r"(base) : "memory"); int o4 = val == -2;                        /* ldapursw x14, [x13, #-8] */
      __asm__ volatile(".inst 0x19df81ae" : "=r"(val) : "r"(base) : "memory"); int o5 = val == 0xfffffffeL;               /* ldapursb w14, [x13, #-8] */
      val = 0x0102030405060708; __asm__ volatile(".inst 0x590081ae" : "+r"(val) : "r"(base) : "memory"); int o6 = m[2] == 0x0708;   /* stlurh w14, [x13, #8] */
      check("ordered loads and stores with offsets", o1 && o2 && o3 && o4 && o5 && o6); }
    { long m[2] __attribute__((aligned(16))) = {11, 22}; register long s0 __asm__("x2") = 11, s1 __asm__("x3") = 22, d0 __asm__("x0") = 33, d1 __asm__("x1") = 44; register long *at __asm__("x8") = m;
      __asm__ volatile(".inst 0x4822fd00" : "+r"(s0), "+r"(s1) : "r"(d0), "r"(d1), "r"(at) : "memory"); int c1 = s0 == 11 && s1 == 22 && m[0] == 33 && m[1] == 44;    /* casp x2, x3, x0, x1, [x8]: matches */
      s0 = 33; s1 = 45; d0 = 1; d1 = 2; __asm__ volatile(".inst 0x4822fd00" : "+r"(s0), "+r"(s1) : "r"(d0), "r"(d1), "r"(at) : "memory"); int c2 = s0 == 33 && s1 == 44 && m[0] == 33 && m[1] == 44;    /* half differs */
      m[0] = 0x0000000600000005; s0 = 5; s1 = 6; d0 = 7; d1 = 8; __asm__ volatile(".inst 0x0822fd00" : "+r"(s0), "+r"(s1) : "r"(d0), "r"(d1), "r"(at) : "memory"); int c3 = s0 == 5 && s1 == 6 && m[0] == 0x0000000800000007 && m[1] == 44;
      check("paired compare and swap", c1 && c2 && c3);
      long t1, t2, hz; __asm__ volatile("mrs %0, CNTVCT_EL0" : "=r"(t1)); usleep(50000); __asm__ volatile("mrs %0, CNTVCT_EL0" : "=r"(t2)); __asm__ volatile("mrs %0, CNTFRQ_EL0" : "=r"(hz)); double ms = 1000.0 * (t2 - t1) / hz; check("clock register", ms > 45 && ms < 500); }
    int v = setjmp(jump); if (!v) leap(9); check("setjmp and longjmp", v == 9);
    int f = open("/tmp/arm_test.txt", 0x601, 0644); write(f, "12345678", 8); close(f); long st[40] = {0}; int sr = stat("/tmp/arm_test.txt", st); check("files and stat", f >= 0 && !sr && st[12] == 8); unlink("/tmp/arm_test.txt");
    id pool = [NSAutoreleasePool new]; check("Objective-C string", [@"hello" length] == 5);
    check("stringWithFormat", !strcmp([[NSString stringWithFormat:@"%@ %d %.3f %s", @"obj", 5, 1.5, "c"] UTF8String], "obj 5 1.500 c"));
    CFRange r = [@"find the needle" rangeOfString:@"needle"]; check("small struct result", r.location == 9 && r.length == 6);
    CGRect q = {{1, 2}, {30, 40}}; id val = [NSValue valueWithRect:q]; CGRect q2 = [val rectValue]; check("rectangles to and from Apple", q2.o.x == 1 && q2.o.y == 2 && q2.s.w == 30 && q2.s.h == 40);
    CGSize z = [[NSValue valueWithSize:(CGSize){8, 9}] sizeValue]; check("sizes to and from Apple", z.w == 8 && z.h == 9);
    id n1 = [NSNumber numberWithDouble:3], n2 = [NSNumber numberWithDouble:1], n3 = [NSNumber numberWithDouble:2]; id arr = [NSArray arrayWithObjects:n1, n2, n3, (id)0]; check("arrayWithObjects", [arr count] == 3);
    id sh0 = [Shape new];
    id sorted = [arr sortedArrayUsingComparator:^NSInteger(id x, id y) { return [x compare:y]; }]; void *im = imp_implementationWithBlock(^double(id me, double p, int q) { return p * q + (me == sh0); }); class_addMethod(objc_getClass("Shape"), @selector(extra:by:), im, "d@:di"); check("method made from a block", [(id)sh0 extra:2.5 by:4] == 11);
    void *im2 = imp_implementationWithBlock(^CGRect(id me, CGRect p, int q) { p.o.x += q; return p; }); class_addMethod(objc_getClass("Shape"), @selector(moved:by:), im2, "{CGRect={CGPoint=dd}{CGSize=dd}}@:{CGRect={CGPoint=dd}{CGSize=dd}}i"); CGRect mv = [(id)sh0 moved:q by:7]; check("big-struct method made from a block", mv.o.x == 8 && mv.s.h == 40);
    check("block called by Apple", [[sorted objectAtIndex:0] doubleValue] == 1 && [[sorted objectAtIndex:2] doubleValue] == 3);
    __block int seen = 0; dispatch_sync(dispatch_get_global_queue(0, 0), ^{ seen = argc + 100; }); check("dispatch block", seen == argc + 100);
    Shape *sh = [Shape new]; check("own class, called by Apple", !strcmp([[sh performSelector:@selector(title)] UTF8String], "shape title"));
    id inv = [NSInvocation invocationWithMethodSignature:[sh methodSignatureForSelector:@selector(grown:by:flag:count:)]]; double by = 5; BOOL_ fl = -1; int cnt = 77; [inv setTarget:sh]; [inv setSelector:@selector(grown:by:flag:count:)];
    [inv setArgument:&q atIndex:2]; [inv setArgument:&by atIndex:3]; [inv setArgument:&fl atIndex:4]; [inv setArgument:&cnt atIndex:5]; [inv invoke]; CGRect g; [inv getReturnValue:&g];
    check("rectangle method called by Apple", g.o.x == -4 && g.o.y == -3 && g.s.w == 40 && g.s.h == 50 && sh->n == 76 && sh->r.s.h == 50);
    { void *w[8]; for (long i = 0; i < 8; i++) pthread_create(&w[i], 0, lock_worker, (void *)(i & 1)); for (int i = 0; i < 8; i++) pthread_join(w[i], 0);
      long sum = 40; __asm__ volatile("wfe\n yield\n sevl\n add %0, %0, #2" : "+r"(sum)); check("threads waiting for a lock (wfe, yield, sev)", locked_count == 160000 && sum == 42); }
    [pool release]; printf("%d of %d checks passed\n", total - bad, total); exit(bad ? 1 : 0);
}

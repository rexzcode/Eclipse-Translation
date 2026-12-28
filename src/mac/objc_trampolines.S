// Our own libobjc-trampolines.dylib (Intel), for imp_implementationWithBlock. Apple's Objective-C library copies this
// whole text segment to just after a 16 KB data page, so the block for a stub sits a fixed distance before the stub:
// 0x8000 for normal methods, 0xC000 for methods that return a big struct.
.text
.p2align 14
.globl __objc_blockTrampolineImpl, __objc_blockTrampolineStart
__objc_blockTrampolineImpl:
    popq %r10
    andq $-8, %r10
    movq %rdi, %rsi                // the object becomes the second argument
    movq -0x8000(%r10), %rdi       // the block becomes the first
    jmpq *16(%rdi)
.p2align 5   // slots 0-3 of the data page are Apple's own header, so stubs start at slot 4
__objc_blockTrampolineStart:
.rept (0x4000 - 32) / 8
    callq __objc_blockTrampolineImpl
    .p2align 3
.endr
.p2align 14
Lstret:
    popq %r10
    andq $-8, %r10
    movq %rsi, %rdx                // the first argument is where the result goes
    movq -0xC000(%r10), %rsi
    jmpq *16(%rsi)
.p2align 5
.rept (0x4000 - 32) / 8
    callq Lstret
    .p2align 3
.endr

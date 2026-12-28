    .intel_syntax noprefix
    .text
# invoke_intel(fn rdi, Regs* rsi, u64* stack rdx, count rcx), Mac calling convention
    .globl invoke_intel
invoke_intel:
    push rbp
    mov rbp, rsp
    push rbx
    push r12
    mov rbx, rsi
    mov r11, rdi
    lea rax, [rcx*8 + 15]
    and rax, -16
    sub rsp, rax
    xor eax, eax
1:  cmp rax, rcx
    jae 2f
    mov r10, [rdx + rax*8]
    mov [rsp + rax*8], r10
    inc rax
    jmp 1b
2:  movups xmm0, [rbx + 0x30]
    movups xmm1, [rbx + 0x40]
    movups xmm2, [rbx + 0x50]
    movups xmm3, [rbx + 0x60]
    movups xmm4, [rbx + 0x70]
    movups xmm5, [rbx + 0x80]
    movups xmm6, [rbx + 0x90]
    movups xmm7, [rbx + 0xA0]
    mov rdi, [rbx]
    mov rsi, [rbx + 8]
    mov rdx, [rbx + 16]
    mov rcx, [rbx + 24]
    mov r8, [rbx + 32]
    mov r9, [rbx + 40]
    mov eax, 8
    call r11
    mov [rbx], rax
    mov [rbx + 8], rdx
    movups [rbx + 0x30], xmm0
    movups [rbx + 0x40], xmm1
    lea rsp, [rbp - 16]
    pop r12
    pop rbx
    pop rbp
    ret

# Intel code called an ARM function; r11 = its address
    .globl arm_entry
arm_entry:
    push rbp
    mov rbp, rsp
    sub rsp, 0xC0
    mov [rsp], rdi
    mov [rsp + 8], rsi
    mov [rsp + 16], rdx
    mov [rsp + 24], rcx
    mov [rsp + 32], r8
    mov [rsp + 40], r9
    movups [rsp + 0x30], xmm0
    movups [rsp + 0x40], xmm1
    movups [rsp + 0x50], xmm2
    movups [rsp + 0x60], xmm3
    movups [rsp + 0x70], xmm4
    movups [rsp + 0x80], xmm5
    movups [rsp + 0x90], xmm6
    movups [rsp + 0xA0], xmm7
    mov rdi, r11
    mov rsi, rsp
    lea rdx, [rbp + 16]
    call run_arm
    mov rax, [rsp]
    mov rdx, [rsp + 8]
    movups xmm0, [rsp + 0x30]
    movups xmm1, [rsp + 0x40]
    leave
    ret

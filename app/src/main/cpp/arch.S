#ifdef __aarch64__
.text
.macro FN n
.globl \n
.hidden \n
.type \n,%function
.p2align 4
\n:
.endm
.macro SAVE
 stp x29,x30,[sp,#-224]!
 mov x29,sp
 stp x0,x1,[sp,#16]
 stp x2,x3,[sp,#32]
 stp x4,x5,[sp,#48]
 stp x6,x7,[sp,#64]
 str x8,[sp,#80]
 stp q0,q1,[sp,#96]
 stp q2,q3,[sp,#128]
 stp q4,q5,[sp,#160]
 stp q6,q7,[sp,#192]
.endm
.macro REST
 ldp x0,x1,[sp,#16]
 ldp x2,x3,[sp,#32]
 ldp x4,x5,[sp,#48]
 ldp x6,x7,[sp,#64]
 ldr x8,[sp,#80]
 ldp q0,q1,[sp,#96]
 ldp q2,q3,[sp,#128]
 ldp q4,q5,[sp,#160]
 ldp q6,q7,[sp,#192]
 ldp x29,x30,[sp],#224
.endm
FN hsa_msgSend
 cbz x0,1f
 SAVE
 bl hsa_lookup
 mov x16,x0
 REST
 br x16
1: mov x1,#0
 movi d0,#0
 movi d1,#0
 movi d2,#0
 movi d3,#0
 ret
FN hsa_msgSend_stret
 b hsa_msgSend
FN hsa_msgSendSuper2
 SAVE
 bl hsa_lookup_super
 mov x16,x0
 REST
 ldr x0,[x0]
 br x16
FN hsa_va_tramp // x16 = handler
 stp x29,x30,[sp,#-80]!
 mov x29,sp
 stp x0,x1,[sp,#16]
 stp x2,x3,[sp,#32]
 stp x4,x5,[sp,#48]
 stp x6,x7,[sp,#64]
 add x0,sp,#16
 add x1,sp,#80
 blr x16
 ldp x29,x30,[sp],#80
 ret
FN hsa_align_slow
 br x16
FN hsa_unimpl // w17 = index
 SAVE
 mov w0,w17
 bl hsa_unimpl_log
 REST
 mov x0,#0
 movi d0,#0
 ret
FN hsa_ret0
 mov x0,#0
 movi d0,#0
 movi d1,#0
 movi d2,#0
 movi d3,#0
 ret
FN hsa_setjmp
 stp x19,x20,[x0]
 stp x21,x22,[x0,#16]
 stp x23,x24,[x0,#32]
 stp x25,x26,[x0,#48]
 stp x27,x28,[x0,#64]
 stp x29,x30,[x0,#80]
 mov x2,sp
 str x2,[x0,#96]
 stp d8,d9,[x0,#104]
 stp d10,d11,[x0,#120]
 stp d12,d13,[x0,#136]
 stp d14,d15,[x0,#152]
 mov x0,#0
 ret
FN hsa_longjmp
 ldp x19,x20,[x0]
 ldp x21,x22,[x0,#16]
 ldp x23,x24,[x0,#32]
 ldp x25,x26,[x0,#48]
 ldp x27,x28,[x0,#64]
 ldp x29,x30,[x0,#80]
 ldr x2,[x0,#96]
 mov sp,x2
 ldp d8,d9,[x0,#104]
 ldp d10,d11,[x0,#120]
 ldp d12,d13,[x0,#136]
 ldp d14,d15,[x0,#152]
 cmp w1,#0
 csinc w0,w1,wzr,ne
 ret
FN hsa_callsafe
 mov x16,x0
 mov x0,x1
 mov x1,x2
 mov x2,x3
 mov x3,x4
 br x16
#else
.syntax unified
.arm
.text
.macro FN n
.globl \n
.hidden \n
.type \n,%function
.p2align 4
\n:
.endm
FN hsa_msgSend
 cmp r0,#0
 moveq r1,#0
 bxeq lr
 push {r0-r4,lr}
 mov r4,sp
 bic sp,sp,#7
 bl hsa_lookup
 mov r12,r0
 mov sp,r4
 pop {r0-r4,lr}
 bx r12
FN hsa_msgSend_stret
 cmp r1,#0
 bxeq lr
 push {r0-r4,lr}
 mov r4,sp
 bic sp,sp,#7
 mov r0,r1
 mov r1,r2
 bl hsa_lookup
 mov r12,r0
 mov sp,r4
 pop {r0-r4,lr}
 bx r12
FN hsa_msgSendSuper2
 push {r0-r4,lr}
 mov r4,sp
 bic sp,sp,#7
 bl hsa_lookup_super
 mov r12,r0
 mov sp,r4
 pop {r0-r4,lr}
 ldr r0,[r0]
 bx r12
FN hsa_va_tramp @ r12 = handler
 push {r0-r3}
 mov r0,sp
 add r1,sp,#16
 push {r4,lr}
 mov r4,sp
 bic sp,sp,#7
 blx r12
 mov sp,r4
 pop {r4,lr}
 add sp,sp,#16
 bx lr
FN hsa_align_slow @ r12 = target, sp = 4 mod 8: copy 10 stack words to an aligned frame
 push {r4,r5,r6,lr}
 add r4,sp,#16
 sub sp,sp,#44
 ldmia r4!,{r5,r6}
 str r5,[sp]
 str r6,[sp,#4]
 ldmia r4!,{r5,r6}
 str r5,[sp,#8]
 str r6,[sp,#12]
 ldmia r4!,{r5,r6}
 str r5,[sp,#16]
 str r6,[sp,#20]
 ldmia r4!,{r5,r6}
 str r5,[sp,#24]
 str r6,[sp,#28]
 ldmia r4!,{r5,r6}
 str r5,[sp,#32]
 str r6,[sp,#36]
 blx r12
 add sp,sp,#44
 pop {r4,r5,r6,pc}
FN hsa_unimpl @ r12 = index
 push {r4,lr}
 mov r4,sp
 bic sp,sp,#7
 mov r0,r12
 bl hsa_unimpl_log
 mov sp,r4
 mov r0,#0
 mov r1,#0
 pop {r4,pc}
FN hsa_ret0
 mov r0,#0
 mov r1,#0
 bx lr
FN hsa_setjmp
 stmia r0!,{r4-r8,r10,r11}
 str sp,[r0],#4
 str lr,[r0],#4
 vstmia r0,{d8-d15}
 mov r0,#0
 bx lr
FN hsa_longjmp
 ldmia r0!,{r4-r8,r10,r11}
 ldr sp,[r0],#4
 ldr lr,[r0],#4
 vldmia r0,{d8-d15}
 movs r0,r1
 moveq r0,#1
 bx lr
FN hsa_callsafe
 push {r4,r9,r11,lr}
 mov r12,r0
 mov r0,r1
 mov r1,r2
 mov r2,r3
 ldr r3,[sp,#16]
 blx r12
 pop {r4,r9,r11,pc}
#endif
.section .note.GNU-stack,"",%progbits

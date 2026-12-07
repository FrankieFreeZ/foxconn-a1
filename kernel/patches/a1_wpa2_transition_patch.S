.syntax unified
.cpu cortex-m4
.thumb

.section .hook_assoc_converted,"ax"
    bl patch_assoc

.section .hook_assoc_original,"ax"
    bl patch_assoc

.section .hook_m2,"ax"
    b.w patch_m2

.section .hook_m3,"ax"
    b.w patch_m3

.section .patch,"ax"
.thumb_func
patch_assoc:
    cmp r2, #24
    bne 1f
    push {r0, r1, r2, r3, r4, lr}
    mov r0, r3
    bl matches_transition_rsn
    cmp r0, #0
    beq 2f
    add.w r0, r11, #2
    adr r1, psk_rsn_body
    movs r2, #20
    bl copy_bytes
    str r0, [sp, #12]
    movs r2, #20
    str r2, [sp, #8]
2:  pop {r0, r1, r2, r3, r4, lr}
1:  movs r1, #48
    mov r0, r11
    b.w original_add_ie

.thumb_func
patch_m2:
    cmp r0, #26
    bne 1f
    ldr r0, [sp, #12]
    push {r1, r2, r3, lr}
    ldrb r1, [r0, #113]
    cmp r1, #48
    bne 3f
    ldrb r1, [r0, #114]
    cmp r1, #24
    bne 3f
    adds r0, #115
    bl matches_transition_rsn
    cmp r0, #0
    beq 3f
    ldr r0, [sp, #28]
    movs r1, #0
    strb r1, [r0, #111]
    movs r1, #22
    strb r1, [r0, #112]
    movs r1, #20
    strb r1, [r0, #114]
    adds r0, #115
    adr r1, psk_rsn_body
    movs r2, #20
    bl copy_bytes
    movs r0, #22
    b 2f
3:  movs r0, #26
2:  pop {r1, r2, r3, lr}
1:  adds r0, #95
    str r0, [sp, #24]
    b.w resume_m2

.thumb_func
patch_m3:
    push {r1, r2, r3, lr}
    ldr r0, [r4, #16]
    ldrb r1, [r0, #93]
    ldrb r2, [r0, #94]
    add.w r2, r2, r1, lsl #8
    cmp r2, #64
    blo 1f
    add.w r0, sp, #304
    ldrb r1, [r0]
    cmp r1, #48
    bne 1f
    ldrb r1, [r0, #1]
    cmp r1, #24
    bne 1f
    adds r0, #2
    bl matches_transition_rsn
    cbz r0, 1f
    add.w r0, sp, #330
    ldrb r1, [r0]
    cmp r1, #244
    bne 1f
    ldrb r1, [r0, #1]
    cmp r1, #1
    bne 1f
    ldrb r1, [r0, #3]
    cmp r1, #221
    bne 1f
    ldrb r1, [r0, #4]
    cmp r1, #22
    bne 1f
    ldrb r1, [r0, #5]
    cbnz r1, 1f
    ldrb r1, [r0, #6]
    cmp r1, #15
    bne 1f
    ldrb r1, [r0, #7]
    cmp r1, #172
    bne 1f
    ldrb r1, [r0, #8]
    cmp r1, #1
    bne 1f
    /* This buffer has already passed MIC and key-data validation. */
    adds r1, r0, #3
    movs r2, #24
    bl copy_bytes
1:  pop {r1, r2, r3, lr}
    ldrb.w r0, [sp, #288]
    b.w resume_m3

/* r0 points to the RSN body of the observed transition profile. */
.thumb_func
matches_transition_rsn:
    adr r1, transition_rsn_body
    movs r2, #24
1:  ldrb r3, [r0], #1
    ldrb r12, [r1], #1
    cmp r3, r12
    bne 2f
    subs r2, #1
    bne 1b
    movs r0, #1
    bx lr
2:  movs r0, #0
    bx lr

/* Copy forward, including when the destination precedes an overlapping source. */
.thumb_func
copy_bytes:
    mov r12, r0
1:  ldrb r3, [r1], #1
    strb r3, [r12], #1
    subs r2, #1
    bne 1b
    bx lr

.align 2
transition_rsn_body:
    .byte 1,0, 0,15,172,4, 1,0, 0,15,172,4
    .byte 2,0, 0,15,172,2, 0,15,172,8, 0x8c,0
psk_rsn_body:
    .byte 1,0, 0,15,172,4, 1,0, 0,15,172,4
    .byte 1,0, 0,15,172,2, 0x0c,0
.ltorg

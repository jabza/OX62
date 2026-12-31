@ Stands in for Linux in the start tests. The startup code takes it for a zImage. It says how it was started, and then
@ does what START_* asks for.
	.arm
	.global _start
_start:
	b	begin
	.org	0x24
	.word	0x016f2818		@ how a zImage is recognised
	.word	_start, _end

@ Linux gets the device tree in r2. The kernel's command line is the only thing in it that starts with "root=".
begin:	ldr	r4, =0x01c28000		@ the serial line
	adr	r0, before
	bl	print
1:	ldr	r0, [r2], #4
	ldr	r1, =0x746f6f72		@ "root"
	cmp	r0, r1
	bne	1b
	sub	r0, r2, #4
	bl	print
	adr	r0, after
	bl	print
#ifdef START_CRASHES
	ldr	r0, =0x01c20ca0		@ the watchdog, set to restart the processor after half a second
	mov	r1, #1
	str	r1, [r0, #0x14]
	str	r1, [r0, #0x18]
	ldr	r1, =(0xa57 << 1 | 1)
	str	r1, [r0, #0x10]
#endif
	b	.			@ from here on only the watchdog can help

print:	ldrb	r1, [r0], #1
	cmp	r1, #0
	bxeq	lr
2:	ldr	r3, [r4, #0x14]
	tst	r3, #0x20
	beq	2b
	str	r1, [r4]
	b	print

before:	.asciz	"\r\nSTARTED "
after:	.asciz	"\r\n"
	.align	2
	.ltorg
_end:

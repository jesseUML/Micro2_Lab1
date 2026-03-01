#include <avr/io.h>

; Timer2 utility for 500 ms / 1 s ticks shared with the Arduino sketch

.equ TCCR2A_ADDR, 0xB0
.equ TCCR2B_ADDR, 0xB1
.equ TCNT2_ADDR,  0xB2
.equ OCR2A_ADDR,  0xB3
.equ TIMSK2_ADDR, 0x70
.equ SREG_IO,     0x3F

.equ WGM21_BIT, 1
.equ OCIE2A_BIT, 1
.equ CS22_BIT, 2
.equ CS20_BIT, 0

.section .bss
tick_flag:
	.byte 1      ; set to 1 inside ISR when a tick fires
ms_count_l:
	.byte 1      ; low byte of millisecond-style counter
ms_count_h:
	.byte 1      ; high byte of millisecond-style counter
threshold_l:
	.byte 1      ; low byte of reload threshold (500 or 1000)
threshold_h:
	.byte 1      ; high byte of reload threshold

.section .text


.global timer_init_500ms
timer_init_500ms:
	; Configure Timer2 to raise an interrupt every 1 ms and aggregate
	; those into a 500 ms software tick handed back to the sketch.
	cli                 ; keep setup atomic while touching timer registers

	; Reset the hardware timer block before loading new parameters
	sts TCCR2A_ADDR, r1 	; clears waveform mode / compare output bits
	sts TCCR2B_ADDR, r1 	; clears prescaler selection so timer stops
	sts TIMSK2_ADDR, r1 	; disables pending compare/TOV interrupts
	sts TCNT2_ADDR,  r1 	; zeroes the counter so first match is aligned

	ldi r30, lo8(tick_flag)
	ldi r31, hi8(tick_flag)
	st Z, r1
	ldi r30, lo8(ms_count_l)
	ldi r31, hi8(ms_count_l)
	st Z, r1
	ldi r30, lo8(ms_count_h)
	ldi r31, hi8(ms_count_h)
	st Z, r1

	; Clear counters and preload threshold with 500 half-millisecond ticks
	ldi r24, lo8(500)
	ldi r30, lo8(threshold_l)
	ldi r31, hi8(threshold_l)
	st Z, r24
	ldi r24, hi8(500)
	ldi r30, lo8(threshold_h)
	ldi r31, hi8(threshold_h)
	st Z, r24

	; CTC mode, compare match on OCR2A ensures TCNT2 resets on match
	ldi r24, (1 << WGM21_BIT)
	sts TCCR2A_ADDR, r24

	ldi r24, 124        ; 16 MHz / 128 prescale -> 1 kHz interrupt source
	sts OCR2A_ADDR, r24

	; With thresholds primed, allow compare-match interrupts to fire
	ldi r24, (1 << OCIE2A_BIT)
	sts TIMSK2_ADDR, r24

	; Finally start Timer2 with a /128 prescaler for a 1 kHz base tick
	ldi r24, (1 << CS22_BIT) | (1 << CS20_BIT)
	sts TCCR2B_ADDR, r24

	sei
	ret

.global timer_init_1s
timer_init_1s:
	cli                 ; same as 500 ms init but load a 1000 count

	sts TCCR2A_ADDR, r1
	sts TCCR2B_ADDR, r1
	sts TIMSK2_ADDR, r1
	sts TCNT2_ADDR,  r1

	ldi r30, lo8(tick_flag)
	ldi r31, hi8(tick_flag)
	st Z, r1
	ldi r30, lo8(ms_count_l)
	ldi r31, hi8(ms_count_l)
	st Z, r1
	ldi r30, lo8(ms_count_h)
	ldi r31, hi8(ms_count_h)
	st Z, r1

	; threshold = 1000 counts -> full second
	ldi r24, lo8(1000)
	ldi r30, lo8(threshold_l)
	ldi r31, hi8(threshold_l)
	st Z, r24
	ldi r24, hi8(1000)
	ldi r30, lo8(threshold_h)
	ldi r31, hi8(threshold_h)
	st Z, r24

	ldi r24, (1 << WGM21_BIT)
	sts TCCR2A_ADDR, r24

	ldi r24, 124
	sts OCR2A_ADDR, r24

	ldi r24, (1 << OCIE2A_BIT)
	sts TIMSK2_ADDR, r24

	ldi r24, (1 << CS22_BIT) | (1 << CS20_BIT)
	sts TCCR2B_ADDR, r24

	sei
	ret

.global timer_poll_and_clear_tick
timer_poll_and_clear_tick:
	in r18, SREG_IO     ; save caller status, guard against nested IRQs
	cli
	ldi r30, lo8(tick_flag)
	ldi r31, hi8(tick_flag)
	ld r24, Z           ; return value in r24 per AVR-GCC convention
	st Z, r1            ; clear flag so next tick can signal
	out SREG_IO, r18
	ret

.global timer_poll_and_clear_1s_tick
timer_poll_and_clear_1s_tick:
	rjmp timer_poll_and_clear_tick

.global __vector_13
__vector_13:
	push r18
	push r24
	push r25
	push r30
	push r31
	in r18, SREG_IO
	push r18            ; preserve caller context + status

	ldi r30, lo8(ms_count_l)
	ldi r31, hi8(ms_count_l)
	ld r24, Z
	ldi r30, lo8(ms_count_h)
	ldi r31, hi8(ms_count_h)
	ld r25, Z
	adiw r24, 1         ; bump 16-bit counter once per interrupt (1 ms)

	ldi r30, lo8(threshold_l)
	ldi r31, hi8(threshold_l)
	ld r18, Z
	cp r24, r18
	ldi r30, lo8(threshold_h)
	ldi r31, hi8(threshold_h)
	ld r18, Z
	cpc r25, r18        ; reached threshold yet?
	brne 1f             ; nope, store new count and exit

	ldi r30, lo8(ms_count_l)
	ldi r31, hi8(ms_count_l)
	st Z, r1
	ldi r30, lo8(ms_count_h)
	ldi r31, hi8(ms_count_h)
	st Z, r1
	ldi r24, 1          ; signal tick to C side
	ldi r30, lo8(tick_flag)
	ldi r31, hi8(tick_flag)
	st Z, r24
	rjmp 2f

1:
	ldi r30, lo8(ms_count_l)
	ldi r31, hi8(ms_count_l)
	st Z, r24
	ldi r30, lo8(ms_count_h)
	ldi r31, hi8(ms_count_h)
	st Z, r25

2:
	pop r18
	out SREG_IO, r18
	pop r31
	pop r30
	pop r25
	pop r24
	pop r18
	reti                ; return from interrupt

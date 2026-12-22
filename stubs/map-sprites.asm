// C64-Pad sprites placed on a map, for the map viewers.
//
// Assembled once by scripts/build-stubs.sh; the app adds it to the charmap
// or bitmap viewer when a map has placed sprites, and fills in the config
// and tables below and the sprite images (src/emulator/map-sprites.ts).
//
// The viewers call UPDATE with the scroll position before they draw. It
// finds the sprites in view and gives each a hardware sprite, used again
// further down the screen once it's done (a raster multiplexer), as a list of
// register values and the raster line to write them at. The raster interrupt
// plays that list every frame. What doesn't fit is left out: more than 8
// side by side, or too close below 8 others.
//
// It's all in $1000-$1fff, where the VIC sees the character ROM, so sprite
// images can't go there anyway.
//
// Keep these addresses in sync with src/emulator/map-sprites.ts.

.const PSX      = $02               // word: map column at the screen's left
.const PSY      = $04               // word: map row at its top

// The events: 2 lists (shown, being built) of up to LIST each.
.const LIST     = 48
.const EVENTS   = $1400
.const EVSTART  = EVENTS + LIST * 2 * 0   // raster line to write at; 0: top
.const EVSLOT   = EVENTS + LIST * 2 * 1   // hardware sprite, 0-7
.const EVPTR    = EVENTS + LIST * 2 * 2
.const EVCOL    = EVENTS + LIST * 2 * 3
.const EVX      = EVENTS + LIST * 2 * 4
.const EVY      = EVENTS + LIST * 2 * 5
.const EVMSB    = EVENTS + LIST * 2 * 6   // whole $d010, $d01c, $d01d, $d017
.const EVMC     = EVENTS + LIST * 2 * 7
.const EVEX     = EVENTS + LIST * 2 * 8
.const EVEY     = EVENTS + LIST * 2 * 9

.const CONFIG   = $17c0
.const COUNT    = CONFIG + 0        // placed sprites, up to 128
.const MC1      = CONFIG + 1        // $d025
.const MC2      = CONFIG + 2        // $d026
.const XADD     = CONFIG + 3        // x of column 0: 24, and up to 7 more
.const YADD     = CONFIG + 4        // y of row 0: 53, and up to 7 more
.const MINX     = CONFIG + 5        // first column that reaches in (-3 or -2)
.const MINXE    = CONFIG + 6        // the same, expanded (-6 or -5)
.const MINY     = CONFIG + 7        // and rows
.const MINYE    = CONFIG + 8

// Placed sprites, sorted by row: 128 bytes per table.
.const XLO      = $1b00             // map column
.const XHI      = $1b80
.const YLO      = $1c00             // map row
.const YHI      = $1c80
.const PTR      = $1d00             // sprite pointer (image address / 64)
.const COL      = $1d80
.const FLG      = $1e00             // 1 multicolour, 2 expand X, 4 expand Y
.const OPTR     = $1e80             // its overlay's; pointer 0: none
.const OCOL     = $1f00
.const OFLG     = $1f80

.const POINTERS = $07f8             // screen at $0400

.const zp       = $30
.const idx      = zp + 0            // placed sprite
.const ev       = zp + 1            // next event to write
.const evend    = zp + 2
.const busy     = zp + 3            // line the interrupt is free again; 0: top
.const slota    = zp + 4
.const slotb    = zp + 5
.const best     = zp + 6
.const begin    = zp + 7
.const scry     = zp + 8            // hardware y
.const scrx     = zp + 9            // hardware x
.const scrxhi   = zp + 10           // its bit 8
.const need     = zp + 11
.const msb      = zp + 12           // register values so far
.const mc       = zp + 13
.const ex       = zp + 14
.const ey       = zp + 15
.const enable   = zp + 16
.const flags    = zp + 17
.const taken    = zp + 18
.const slotend  = zp + 19           // [8] first line the slot is free; 0: unused

// The interrupt's own.
.const cur      = $50
.const curend   = $51
.const atTop    = $52               // the next interrupt is the frame's first
.const pending  = $53               // a new list is ready
.const front    = $54               // list shown: 0 or LIST
.const counts   = $55               // [2] events per list
.const enables  = $57               // [2] $d015 per list

.const TOPLINE  = 251               // under the last screen line
.const WRITE    = 3                 // raster lines one event may take
.const LATENCY  = 2                 // and an interrupt to start

* = $1000 "Placed sprites"
        jmp init
        jmp update

init:   lda #0
        sta $d015
        sta $d017
        sta $d01b                   // in front of the map
        sta $d01c
        sta $d01d
        sta $d010
        sta pending
        sta front
        sta counts
        sta counts + 1
        sta enables
        sta enables + 1
        sta cur
        sta curend
        lda #1
        sta atTop
        lda MC1
        sta $d025
        lda MC2
        sta $d026
        lda #<irq
        sta $0314
        lda #>irq
        sta $0315
        lda #TOPLINE
        sta $d012
        lda #1
        sta $d019
        sta $d01a
        cli
        rts

// Build the list for (PSX, PSY), then wait until it's shown (from line 251).
update:
        lda front                   // into the list not shown
        eor #LIST
        sta ev
        clc
        adc #LIST
        sta evend
        lda #0
        sta busy
        sta msb
        sta mc
        sta ex
        sta ey
        sta enable
        sta idx
        ldx #7
!:      sta slotend, x
        dex
        bpl !-

next:   ldy idx
        cpy COUNT
        bcc !+
        jmp done
!:      inc idx
        lda FLG, y
        ora OFLG, y
        sta flags
        sec                         // row on screen: MINY to 24 is in view
        lda YLO, y
        sbc PSY
        tax
        lda YHI, y
        sbc PSY + 1
        beq ypos
        bpl alldone                 // sorted: the rest is further down
        cmp #$ff
        bne next
        lda flags                   // above: its 21 or 42 lines reach in
        and #4
        beq !+
        cpx MINYE
        bcc next
        bcs yok
!:      cpx MINY
        bcc next
        bcs yok
alldone:
        jmp done
ypos:   cpx #25
        bcs alldone
yok:    lda FLG, y                  // y = row * 8 + YADD: 50, and down to the
        and #4                      // bottom of its rows, to stand on the
        beq !+                      // next: 3 lines, or 6 expanded
        lda #3
!:      clc
        adc YADD
        sta scry
        txa
        asl
        asl
        asl
        clc
        adc scry
        sta scry
        cmp #250                    // moved down past the screen
        bcs jnext2

        sec                         // column on screen: MINX to 39
        lda XLO, y
        sbc PSX
        tax
        lda XHI, y
        sbc PSX + 1
        beq xpos
        cmp #$ff
        bne next
        lda flags
        and #2
        beq !+
        cpx MINXE
        bcc jnext2
        bcs xneg
!:      cpx MINX
        bcs xneg
jnext2: jmp next
xneg:   txa                         // x = column * 8 + XADD
        asl
        asl
        asl
        clc
        adc XADD
        ldx #0
        bcs xset                    // 0 or more
        sbc #7                      // below 0: from 504 down (carry clear: 8)
        ldx #1
        bne xset
xpos:   cpx #40
        bcc !+
        jmp next
!:      txa
        ldx #0
        cmp #32
        bcc !+
        inx
!:      asl
        asl
        asl
        clc
        adc XADD
        bcc xset
        inx
xset:   sta scrx
        stx scrxhi

        lda #0                      // hardware sprites: 1, or 2 with an overlay
        sta taken
        jsr pick
        stx slota
        lda OPTR, y
        beq single
        lda bits, x
        sta taken
        lda slotend, x
        sta best
        jsr pick
        stx slotb
        lda slotend, x              // both have to be free
        cmp best
        bcs !+
        lda best
!:      ldx #WRITE * 2 + LATENCY
        jsr fits
        bcs single
        ldx slota                   // the overlay in the lower one: on top
        cpx slotb
        bcc !+
        lda slotb
        stx slotb
        sta slota
!:      ldx slota
        lda OFLG, y
        sta flags
        lda OCOL, y
        pha
        lda OPTR, y
        jsr emit
        pla
        sta EVCOL - 1, x
        ldx slotb
        jmp base
single: ldx slota
        lda slotend, x
        ldx #WRITE + LATENCY
        jsr fits
        bcs jnext                   // no room: left out
        ldx slota
base:   lda FLG, y
        sta flags
        lda PTR, y
        jsr emit
        lda COL, y
        sta EVCOL - 1, x
jnext:  jmp next

done:   lda front
        eor #LIST
        tay                         // 0 or LIST: list 0 or 1
        beq !+
        ldy #1
!:      lda ev
        sta counts, y               // where the list ends
        lda enable
        sta enables, y
        lda #1
        sta pending
!:      lda pending
        bne !-
        rts

// X = the slot that's free first and not in taken. The highest of equals, so
// that where sprites overlap, the later one is in front, as in the app.
pick:   lda #$ff
        sta need
        ldx #0
!loop:  lda bits, x
        and taken
        bne !+
        lda slotend, x
        cmp need
        beq !take+
        bcs !+
!take:  sta need
        stx begin
!:      inx
        cpx #8
        bne !loop-
        ldx begin
        rts

// Can slots free at line A be written, in X lines, before line scry?
// Carry clear: yes, from line `begin`.
fits:   stx need
        cmp busy
        bcs !+
        lda busy
!:      sta begin
        cmp #0
        beq !yes+                   // at the top of the frame: always
        clc
        adc need
        bcs !no+
        cmp scry
        beq !yes+
        bcs !no+
!yes:   lda ev                      // and is there room in the list?
        clc
        adc #2
        cmp evend
        beq !+
        bcs !no+
!:      clc
        rts
!no:    sec
        rts

// Write an event: sprite pointer A in slot X with `flags`, at line begin.
// Returns X = the event after it. Keeps Y.
emit:   stx best
        ldx ev
        sta EVPTR, x
        lda begin
        sta EVSTART, x
        beq !+
        clc
        adc #WRITE
        sta begin                   // a second one follows it
!:      sta busy
        lda scrx
        sta EVX, x
        lda scry
        sta EVY, x
        lda best
        sta EVSLOT, x
        tax
        lda bits, x
        ora enable
        sta enable
        lda scrxhi
        lsr
        lda msb
        jsr setbit
        sta msb
        lsr flags                   // multicolour
        lda mc
        jsr setbit
        sta mc
        lsr flags                   // expand X
        lda ex
        jsr setbit
        sta ex
        lda #22                     // free again after 21 lines, or 42
        lsr flags                   // expand Y
        bcc !+
        lda #43
        sec
!:      php
        clc
        adc scry
        bcc !+
        lda #$ff
!:      sta slotend, x
        plp
        lda ey
        jsr setbit
        sta ey
        ldx ev
        sta EVEY, x
        lda msb
        sta EVMSB, x
        lda mc
        sta EVMC, x
        lda ex
        sta EVEX, x
        inx
        stx ev
        rts

// A with slot X's bit set to the carry.
setbit: bcs !+
        and clear, x
        rts
!:      ora bits, x
        rts

bits:   .fill 8, 1 << i
clear:  .fill 8, $ff - (1 << i)
double: .fill 8, i * 2

irq:    lda $d019
        sta $d019
        lda atTop
        beq due
        lda $d012                   // a late one from further up?
        cmp #TOPLINE
        bcs !+
        lda $d011
        bmi !+
        jmp $ea81
!:      lda pending                 // a new list?
        beq !+
        lda front
        eor #LIST
        sta front
        lda #0
        sta pending
!:      ldx front
        stx cur
        ldy #0
        cpx #0
        beq !+
        iny
!:      lda counts, y
        bne !+
        lda front                   // no list yet
!:      sta curend
        lda enables, y
        sta $d015
        lda #0
        sta atTop
!top:   ldx cur                     // the sprites that start the frame
        cpx curend
        beq frame
        lda EVSTART, x
        bne wait
        jsr write
        jmp !top-

due:    ldx cur                     // those whose line it is
        cpx curend
        beq frame
        lda $d012
        cmp EVSTART, x
        bcc wait
        jsr write
        jmp due
wait:   lda EVSTART, x
        sta $d012
        bit $d011                   // passed it just now?
        bmi !+                      // no: still in the frame before
        lda $d012
        cmp #TOPLINE
        bcs !+
        cmp EVSTART, x
        bcs due
!:      jmp $ea81
frame:  lda #TOPLINE                // all done: the next frame
        sta $d012
        lda #1
        sta atTop
        jmp $ea81

write:  ldy EVSLOT, x
        lda EVPTR, x
        sta POINTERS, y
        lda EVCOL, x
        sta $d027, y
        lda double, y
        tay
        lda EVX, x
        sta $d000, y
        lda EVY, x
        sta $d001, y
        lda EVMSB, x
        sta $d010
        lda EVMC, x
        sta $d01c
        lda EVEX, x
        sta $d01d
        lda EVEY, x
        sta $d017
        inc cur
        rts

.assert "sprite code must end before EVENTS", * <= EVENTS, true

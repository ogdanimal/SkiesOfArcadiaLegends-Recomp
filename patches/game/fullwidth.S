/* Full-width wrappers for widescreen.c: call a 2D function with the orthographic projection's x
 * scale (lbl_803463C0 [0][0]) at the full screen width, then restore what was there. Used for
 * the Ninja screen-copy and fade effects and the script fade, which would otherwise be squeezed
 * into the HUD's 4:3 area. Only r0, r11 and r12 are touched, so the wrapped function's
 * arguments and return values pass through; the saved value makes nesting safe. Not for functions
 * that take arguments on the stack (none of the wrapped ones do). */

/* ws_ortho_m00 is the ortho matrix's [0][0] (lbl_803463C0 in the USA game), defined by the spec's
 * "symbols" so gamepatch translates it per game version (literal address halves here were not
 * translated, and the European build wrote the full-width scale to the wrong word). */

/* In the original 4:3 picture (ws_config.factor >= 1, which ws_apply sets for display_aspect 0)
 * every wrapper here is a no-op, but its own stack frame isn't: with the text wrappers' frames in
 * place, 4:3 differed from the unpatched game by faint pixels on most edges in every battle frame
 * (Windows dumps, 2026-10-10), gone without them. So in 4:3 each wrapper jumps straight to the
 * game's function, with no frame, and the game runs its original path. Touches r11, r12 and cr0
 * only (volatile; the wrapped functions take their arguments in r3-r10 and f1-f8). The factor is a
 * positive float, so an integer compare with 1.0f's bits works. */
#define WS_CONFIG_FACTOR 20 /* offsetof(struct ws_config, factor) */
.macro ORIGINAL_IN_43 target
	lis 12, ws_config@ha
	addi 12, 12, ws_config@l
	lwz 12, WS_CONFIG_FACTOR(12)
	lis 11, 0x3F80 /* 1.0f */
	cmpw 12, 11
	blt 1f
	b \target
1:
.endm

/* A hook written in C (the _wide function) that does nothing in 4:3. */
.macro GATE name, target, wide
	.global \name
	.type \name, @function
\name:
	ORIGINAL_IN_43 \target
	b \wide
	.size \name, . - \name
.endm

.macro FULLWIDTH name, target
	.global \name
	.type \name, @function
\name:
	ORIGINAL_IN_43 \target
	stwu 1, -16(1)
	mflr 0
	stw 0, 20(1)
	lis 11, ws_ortho_m00@ha
	lwz 12, ws_ortho_m00@l(11)
	stw 12, 8(1)
	lis 12, ws_config@ha
	addi 12, 12, ws_config@l
	lwz 12, 12(12) /* ws_config.full_m00 */
	stw 12, ws_ortho_m00@l(11)
	bl \target
	lwz 12, 8(1)
	lis 11, ws_ortho_m00@ha
	stw 12, ws_ortho_m00@l(11)
	lwz 0, 20(1)
	mtlr 0
	addi 1, 1, 16
	blr
	.size \name, . - \name
.endm

	.text
/* Ninja screen copy and fade effects (called from fn_801D1714 every frame). */
FULLWIDTH ws_full_802AB460, fn_802AB460
FULLWIDTH ws_full_802AB608, fn_802AB608
/* Battle-entry transitions: the task fn_800B0FD0 copies the screen and draws it back with 2D
 * polygons, as tiles turning away (fn_800B0278, kind 0) or through fn_800AF780 / fn_800AF8F8
 * (kind 1). The tiles don't reach both screen edges one by one, so ws_tex_poly can't tell. */
FULLWIDTH ws_full_800AF8F8, fn_800AF8F8
FULLWIDTH ws_full_800AF780, fn_800AF780
FULLWIDTH ws_full_800B0278, fn_800B0278
/* ScreenFadeDraw: the script fade, a 640 x 480 colour quad drawn through Ninja's own primitive
 * (fn_8028A0F4, which ws_poly doesn't see). Its rectangle comes in f2-f5, which pass through. */
FULLWIDTH ws_full_80210390, fn_80210390

/* Unwidened 3D (widescreen.c ws_unwide_begin / ws_unwide_end): call a 3D draw with the game's own
 * field of view. The argument registers (r3-r10, f1-f8) are kept across ws_unwide_begin and the
 * return values (r3, r4, f1) across ws_unwide_end. Not for functions that take arguments on the
 * stack. */
.macro UNWIDE name, target
	.global \name
	.type \name, @function
\name:
	ORIGINAL_IN_43 \target
	stwu 1, -112(1)
	mflr 0
	stw 0, 116(1)
	stw 3, 8(1)
	stw 4, 12(1)
	stw 5, 16(1)
	stw 6, 20(1)
	stw 7, 24(1)
	stw 8, 28(1)
	stw 9, 32(1)
	stw 10, 36(1)
	stfd 1, 40(1)
	stfd 2, 48(1)
	stfd 3, 56(1)
	stfd 4, 64(1)
	stfd 5, 72(1)
	stfd 6, 80(1)
	stfd 7, 88(1)
	stfd 8, 96(1)
	bl ws_unwide_begin
	lwz 3, 8(1)
	lwz 4, 12(1)
	lwz 5, 16(1)
	lwz 6, 20(1)
	lwz 7, 24(1)
	lwz 8, 28(1)
	lwz 9, 32(1)
	lwz 10, 36(1)
	lfd 1, 40(1)
	lfd 2, 48(1)
	lfd 3, 56(1)
	lfd 4, 64(1)
	lfd 5, 72(1)
	lfd 6, 80(1)
	lfd 7, 88(1)
	lfd 8, 96(1)
	bl \target
	stw 3, 8(1)
	stw 4, 12(1)
	stfd 1, 40(1)
	bl ws_unwide_end
	lwz 3, 8(1)
	lwz 4, 12(1)
	lfd 1, 40(1)
	lwz 0, 116(1)
	mtlr 0
	addi 1, 1, 112
	blr
	.size \name, . - \name
.endm

/* The battle-entry shatter: fn_802297C4 (a screen-effect task) draws the copied screen as 3D tiles
 * through fn_80287B38 (found with trace2d: the only projection chain new in the transition). */
UNWIDE ws_unwide_80287B38, fn_80287B38
/* The other battle-entry shatter: fn_80101828 copies the screen (fn_80226D14) and breaks it into
 * falling 3D triangles drawn by fn_80097CA4 (-> fn_80097B0C -> fn_80097CEC -> fn_80098DA4, each
 * called only on this path). */
UNWIDE ws_unwide_80097CA4, fn_80097CA4

	.section .trkcave_late, "ax"
/* A battle's screen plane: when a move's camera work turns on the battle's screen copy
 * (lbl_8030A10C + 0x6C bit 0x40000000), fn_8002FF70 copies the frame (fn_80226D14, which clears it)
 * and the task fn_8003484C draws the copy back on a model in front of the camera, moved, turned and
 * scaled for a shake or zoom. It's sized to the game's own field of view, so the widened one drew
 * the whole picture squeezed into the middle 4:3, black at the sides (Drachma's victory pose,
 * issue #9; found with trace2d: fn_8003484C+0x158 -> fn_801CF0F8 -> fn_80287B38). Its three model
 * draws, by how the model is animated. ws31 drew them at the game's field of view (UNWIDE), which
 * covered the picture but turned the plane in the squeezed 4:3 space: a tilt sheared the 16:9
 * picture (issue #22). Now the plane is widened along its own x (ws_plane_widen_exact since ws36: the model matrix,
 * after the game's translate, turn and scale) and drawn with the widened view, so it turns as a
 * 16:9 picture. */
.macro WIDE_PLANE name, target
	.global \name
	.type \name, @function
\name:
	ORIGINAL_IN_43 \target
	stwu 1, -112(1)
	mflr 0
	stw 0, 116(1)
	stw 3, 8(1)
	stw 4, 12(1)
	stw 5, 16(1)
	stw 6, 20(1)
	stw 7, 24(1)
	stw 8, 28(1)
	stw 9, 32(1)
	stw 10, 36(1)
	stfd 1, 40(1)
	stfd 2, 48(1)
	stfd 3, 56(1)
	stfd 4, 64(1)
	stfd 5, 72(1)
	stfd 6, 80(1)
	stfd 7, 88(1)
	stfd 8, 96(1)
	bl ws_plane_widen_exact
	lwz 3, 8(1)
	lwz 4, 12(1)
	lwz 5, 16(1)
	lwz 6, 20(1)
	lwz 7, 24(1)
	lwz 8, 28(1)
	lwz 9, 32(1)
	lwz 10, 36(1)
	lfd 1, 40(1)
	lfd 2, 48(1)
	lfd 3, 56(1)
	lfd 4, 64(1)
	lfd 5, 72(1)
	lfd 6, 80(1)
	lfd 7, 88(1)
	lfd 8, 96(1)
	lwz 0, 116(1)
	mtlr 0
	addi 1, 1, 112
	b \target
	.size \name, . - \name
.endm
WIDE_PLANE ws_unwide_801CEF30, fn_801CEF30
WIDE_PLANE ws_unwide_801CF020, fn_801CF020
WIDE_PLANE ws_unwide_801CF0F8, fn_801CF0F8
	.text

/* Squeezed: the reverse of FULLWIDTH. Call a 2D function with ws_config.full_m00 set to the
 * squeezed x scale the ortho matrix holds, so a picture whose quad spans the screen (ws_poly,
 * ws_tex_poly) keeps the HUD's 4:3 shape instead of being stretched to the full width; the saved
 * value is put back after (ws_apply writes it every frame anyway). Same registers as FULLWIDTH.
 * In the MetroTRK area: the low-memory gap is full. */
.macro SQUEEZED name, target
	.global \name
	.type \name, @function
\name:
	ORIGINAL_IN_43 \target
	stwu 1, -16(1)
	mflr 0
	stw 0, 20(1)
	lis 11, ws_config@ha
	addi 11, 11, ws_config@l
	lwz 12, 12(11) /* ws_config.full_m00 */
	stw 12, 8(1)
	lis 12, ws_ortho_m00@ha
	lwz 12, ws_ortho_m00@l(12)
	stw 12, 12(11)
	bl \target
	lwz 12, 8(1)
	lis 11, ws_config@ha
	addi 11, 11, ws_config@l
	stw 12, 12(11)
	lwz 0, 20(1)
	mtlr 0
	addi 1, 1, 16
	blr
	.size \name, . - \name
.endm

	.section .trkcave, "ax"
/* A ship battle's sprite pictures: fn_800A9D24 draws a sprite object through fn_800A1BA4, on maps
 * 500-599 from this one call. The first ship battle's tutorial (Drachma: "a 3X3 grid will appear")
 * shows the command grid as such a picture, a quad across the whole screen, so ws_tex_poly drew it
 * full width, 1.33 times as wide as the real grid (issue #11; found with trace2d). */
SQUEEZED ws_squeezed_800A1BA4, fn_800A1BA4
	.text

/* ws48 (issue #10): only the tutorial's grid page is squeezed. ws30 squeezed every sprite picture of a
 * ship battle, so textured ones that fill the screen (Bluheim's mist, Raja Embla's rain) stopped at the
 * 4:3 edges. The page is known by its parameters: textured (+0x24 = 1), corners (0, 0) to (1024, 512),
 * the only such picture on maps 500-599 on the three discs.
 * ws52: also a textured rectangle (+0x2C = 2) that doesn't reach both sides of the picture: Grendel's glow in Fist of
 * Grendel (b2500 29054, x 300 to 1000) and two of Hydra's (b1800 29446 and 29480, from x -640), the only ones on the
 * three discs. They were drawn at the 4:3 size already (ws_tex_poly) but clipped at the 4:3 area's edge, a hard line
 * across the glow; ws_squeezed_800A1BA4 keeps the size and place and leaves out the clip.
 * fn_800A9D24 has its task in r31 at this
 * call, the parameters behind it. Touches r0, r11, r12 and cr0 only; no frame. */
	.pushsection .trkcave_ws48, "ax"
	.global ws_sprite_800A1BA4
	.type ws_sprite_800A1BA4, @function
ws_sprite_800A1BA4:
	lwz 12, 0x1C8(31)
	lwz 12, 0x10(12)
	lwz 0, 0x24(12)
	cmpwi 0, 1
	bne 1f
	lwz 0, 0x2C(12)
	cmpwi 0, 2 /* a rectangle, first corner to third */
	beq ws_rect_800A1BA4 /* (in ws52's area: this one is full) */
	lwz 0, 0x6C(12) /* second corner's x */
	lis 11, 0x4480 /* 1024.0f */
	cmpw 0, 11
	bne 1f
	lwz 0, 0x84(12) /* third corner's y */
	lis 11, 0x4400 /* 512.0f */
	cmpw 0, 11
	bne 1f
	b ws_squeezed_800A1BA4
1:	b fn_800A1BA4
	.size ws_sprite_800A1BA4, . - ws_sprite_800A1BA4
	.popsection
	.pushsection .trkcave_ws52, "ax"
	.global ws_rect_800A1BA4
	.type ws_rect_800A1BA4, @function
ws_rect_800A1BA4:
	lwz 0, 0x58(12) /* first corner's x (floats compared as whole numbers: right for positive ones and 0) */
	cmpwi 0, 0
	bgt 1f
	lwz 0, 0x80(12) /* third corner's x */
	lis 11, 0x4420 /* 640.0f */
	cmpw 0, 11
	blt 1f
	b fn_800A1BA4
1:	b ws_squeezed_800A1BA4
	.size ws_rect_800A1BA4, . - ws_rect_800A1BA4
/* ws52: a ribbon of light (Eff_LightLocus, fn_8011BD5C: Obispo's weapon, two cutscenes) is a list of points on the
 * screen, drawn as flat polygons. Its points are in HUD units now (ws_project_hud), so it is drawn at the HUD's scale,
 * without the 4:3 clip. */
SQUEEZED ws_squeezed_80290ED4, fn_80290ED4
	.popsection

/* ws49: light from the upper left (a130dl14a, a246ai13_efe, a249al01_efe, a250al19_ef2) is a set of sprite pictures in
 * layers that start at the left edge or past it. They were drawn at the HUD's 4:3 width, so the light was cut at the
 * 4:3 picture's left edge, and a layer that grew past the right edge too jumped to the full width. Now every layer is
 * full width from the start. Known by the first corner's x: -300 or -10, or 0 with the second corner's x 200; no other
 * sprite picture has these on the three discs. For fn_800A9D24's two calls outside ship battles; the task is in r31,
 * the parameters behind it. Touches r0, r11, r12 and cr0 only; no frame. */
	.pushsection .trkcave_ws49, "ax"
FULLWIDTH ws_full_800A1BA4, fn_800A1BA4
	.global ws_ray_800A1BA4
	.type ws_ray_800A1BA4, @function
ws_ray_800A1BA4:
	lwz 12, 0x1C8(31)
	lwz 12, 0x10(12)
	lwz 0, 0x58(12) /* first corner's x */
	lis 11, 0xC396 /* -300.0f */
	cmpw 0, 11
	beq ws_full_800A1BA4
	lis 11, 0xC120 /* -10.0f */
	cmpw 0, 11
	beq ws_full_800A1BA4
	cmpwi 0, 0
	bne 1f
	lwz 0, 0x6C(12) /* second corner's x */
	lis 11, 0x4348 /* 200.0f */
	cmpw 0, 11
	beq ws_full_800A1BA4
1:	mr 7, 12
	ORIGINAL_IN_43 fn_800A1BA4
	b ws_side_picture /* wide56.c */
	.size ws_ray_800A1BA4, . - ws_ray_800A1BA4

/* ws49: Galcian's flames in the opening (map 299, a299a07 object 18405, eff_putmodel3) are a flat sheet, 640 x 480, made
 * to fill a 4:3 picture. Its sides don't fade, so in a wide picture they stood as two hard lines. The sheet gets as much
 * wider as the picture: its x scale (task + 0x50) is divided by the 4:3 part of the width. Known by its number and its
 * x scale, 1.1: a250al19_ef1 has another object 18405, of scale 10; no other on the three discs. Called where
 * eff_putmodel3 sets the object up and asks for its model (task in r3), before the scale is copied. A second pass finds
 * the new scale and leaves it. Touches r0, r11, r12, f0, f13 and cr0 only; no frame.
 * ws56: two more sheets of the same kind, each always turned to the camera, by number and x scale: the blue behind
 * Galcian's ship and the beam of light (a249al01_efe 13358, 4.0; black at both sides) and the next shot's (13409, 5.0). The
 * numbers are on each disc once.
 * ws59: the red and black behind the shot me250a DC316EFD (a250ak12_4 16535, 1300.0; a099ak10eff has another, of 600.0). */
	.global ws_flame_800A1B50
	.type ws_flame_800A1B50, @function
ws_flame_800A1B50:
	lhz 0, 0x17A(3)
	lis 11, 0x3F8C
	ori 11, 11, 0xCCCD /* 1.1f */
	cmplwi 0, 18405
	beq 3f
	lis 11, 0x4080 /* 4.0f */
	cmplwi 0, 13358
	beq 3f
	lis 11, 0x44A2
	ori 11, 11, 32768 /* 1300.0f */
	cmplwi 0, 16535
	beq 3f
	lis 11, 0x40A0 /* 5.0f */
	cmplwi 0, 13409
	bne 2f
3:	lwz 0, 0x50(3)
	cmpw 0, 11
	bne 2f
	ORIGINAL_IN_43 fn_800A1B50
	lis 12, ws_config@ha
	addi 12, 12, ws_config@l
	lfs 13, WS_CONFIG_FACTOR(12)
	lfs 0, 0x50(3)
	fdivs 0, 0, 13
	stfs 0, 0x50(3)
2:	b fn_800A1B50
	.size ws_flame_800A1B50, . - ws_flame_800A1B50
	.popsection

/* ws56: wide56.c's. */
	.pushsection .trkcave4_text, "ax"
GATE ws_flare_piece, fn_8011D7BC, ws_flare_piece_wide
GATE ws_flare_angle, fn_802629B0, ws_flare_angle_wide
/* Eff_Grum's beams (nearly all in ship battles) have their corners at right angles to the line in the
 * screen's units. In a wide picture a unit of x is wider, so a beam was thicker the more upright it stood, by a third at
 * 16:9. In place of fmuls f2, f14, f0: f0 = dx and f2 = dy of the line's direction, f14 = the thickness, f1 = f14 * dy.
 * With k the 4:3 part of the width and q = sqrt(dx^2 + k^2 dy^2): f1 = f14 * dy * k^2 / q, f2 = f14 * dx / q. Not a call in
 * the game's code: keeps every register but f0, f2, f6-f9, f1 and cr7 (cr0 is tested after it). */
	.global ws_beam
	.type ws_beam, @function
ws_beam:
	stwu 1, -32(1)
	stw 11, 8(1)
	stw 12, 12(1)
	lis 12, ws_config@ha
	addi 12, 12, ws_config@l
	lwz 11, WS_CONFIG_FACTOR(12)
	lfs 6, WS_CONFIG_FACTOR(12)
	lis 12, 0x3F80 /* 1.0f */
	cmpw 7, 11, 12
	blt 7, 1f
	fmuls 2, 14, 0
	b 2f
1:	lis 12, ws_beam_numbers@ha
	addi 12, 12, ws_beam_numbers@l
	fmuls 6, 6, 6
	fmuls 7, 0, 0
	fmuls 8, 2, 2
	fmadds 7, 8, 6, 7
	frsqrte 8, 7
	frsp 8, 8
	.rept 2 /* y = y / 2 * (3 - x y y) */
	fmuls 9, 8, 8
	fmuls 9, 9, 7
	lfs 2, 4(12)
	fsubs 9, 2, 9
	lfs 2, 0(12)
	fmuls 8, 8, 2
	fmuls 8, 8, 9
	.endr
	fmuls 2, 14, 0
	fmuls 2, 2, 8
	fmuls 1, 1, 6
	fmuls 1, 1, 8
2:	lwz 11, 8(1)
	lwz 12, 12(1)
	addi 1, 1, 32
	blr
	.size ws_beam, . - ws_beam
	.balign 4
ws_beam_numbers:
	.float 0.5, 3.0
	.popsection

/* Text anchoring (widescreen.c): call a text function, then pass the node it returns (r3)
 * through ws_text_anchor, which moves it if anchored HUD code queued it. Only for functions with
 * all their arguments in registers. */
.macro TEXTANCHOR name, target
	.global \name
	.type \name, @function
\name:
	ORIGINAL_IN_43 \target
	stwu 1, -16(1)
	mflr 0
	stw 0, 20(1)
	bl \target
	bl ws_text_anchor
	lwz 0, 20(1)
	mtlr 0
	addi 1, 1, 16
	blr
	.size \name, . - \name
.endm

TEXTANCHOR ws_text_print, TextPrint
TEXTANCHOR ws_text_print_n, TextPrintN
TEXTANCHOR ws_text_print_number, TextPrintNumber
/* Variadic, but no caller passes arguments on the stack (all 39 calls checked, 2026-10-11), so the
 * wrapper's frame doesn't shift any. */
TEXTANCHOR ws_text_printf, TextPrintf

/* The C hooks (widescreen.c), widescreen only. Not ws_set_projection: in 4:3 it puts the game's
 * scissor back after every projection load, which undoes the 4:3 clip that 16:9 left (a switch
 * from 16:9, or the first frames before the runtime's setting lands); bypassed, the HUD stayed cut
 * to the 16:9 HUD area. It has no visible cost in 4:3 (Windows dumps). */
GATE ws_text_draw_node, TextDrawNode, ws_text_draw_node_wide
GATE ws_text_flush, TextFlush, ws_text_flush_wide
GATE ws_project_hud, njProjectScreen, ws_project_hud_wide
GATE ws_poly, fn_80290ED4, ws_poly_bars
GATE ws_tex_poly, fn_80291064, ws_tex_poly_wide

/* Replaces main's call to fn_801DC420 (end of frame: copy to XFB, wait for retrace, flip): apply
 * the widescreen settings, then jump to it, so it returns straight to main. The game spends most
 * of its time waiting inside fn_801DC420, so that's where savestates catch it; with a tail call,
 * no return address into patch code is on the stack then, and states keep working when the patch
 * code moves in a later build. */
	.global ws_frame_end
	.type ws_frame_end, @function
ws_frame_end:
	stwu 1, -16(1)
	mflr 0
	stw 0, 20(1)
	bl ws_apply
	bl qol_frame
	bl cs_frame
	lwz 0, 20(1)
	mtlr 0
	addi 1, 1, 16
	b fn_801DC420
	.size ws_frame_end, . - ws_frame_end

/* Ship battle HP plates (fn_8015887C): note which plate is drawn, for ws_anchor_find (an enemy's
 * plate and a party ship's go to opposite edges), then jump on, so no patch frame is left. */
	.global ws_ship_plate_draw
	.type ws_ship_plate_draw, @function
ws_ship_plate_draw:
	lis 12, ws_ship_plate@ha
	stw 3, ws_ship_plate@l(12)
	b fn_8021C62C
	.size ws_ship_plate_draw, . - ws_ship_plate_draw

	.global ws_ship_plate_icon
	.type ws_ship_plate_icon, @function
ws_ship_plate_icon:
	lis 12, ws_ship_plate@ha
	stw 3, ws_ship_plate@l(12)
	b fn_80159610
	.size ws_ship_plate_icon, . - ws_ship_plate_icon

/* Ship battle action name banners (fn_8012F958): note the slot whose box is drawn (the name and
 * the arrow of the same slot follow it), for ws_anchor_banner (slots 0-3 are the party's, at the
 * left; 4-7 the enemy's, at the right), then jump on. */
	.pushsection .trkcave_ws36, "ax"
	.global ws_ship_banner_draw
	.type ws_ship_banner_draw, @function
ws_ship_banner_draw:
	lis 12, ws_banner_slot@ha
	stw 3, ws_banner_slot@l(12)
	b fn_8012FE2C
	.size ws_ship_banner_draw, . - ws_ship_banner_draw

/* int ws_anchor_find(float *dx, float *dy): the banners first (ws_anchor_banner), then ws_config's
 * table (ws_anchor_table_find), entered with a jump and this frame gone, so its walk up the stack
 * starts where it did before ws36. */
	.global ws_anchor_find
	.type ws_anchor_find, @function
ws_anchor_find:
	stwu 1, -16(1)
	mflr 0
	stw 0, 20(1)
	stw 3, 8(1)
	stw 4, 12(1)
	bl ws_anchor_banner_in
	mr 5, 3
	lwz 3, 8(1)
	lwz 4, 12(1)
	lwz 0, 20(1)
	mtlr 0
	addi 1, 1, 16
	cmpwi 5, 0
	beq 1f
	li 3, 1
	blr
1:	b ws_anchor_table_find
	.size ws_anchor_find, . - ws_anchor_find
	.popsection

/* ws38 (#25): ws_anchor_banner, then ws_banner_pull_in (widescreen.c) on its result. No frame here:
 * ws_anchor_banner's walk up the stack must start where it did; the return address and dx wait in
 * ws_banner_saved instead (never nested). */
	.pushsection .trkcave_ws38, "ax"
	.global ws_anchor_banner_in
	.type ws_anchor_banner_in, @function
ws_anchor_banner_in:
	mflr 0
	lis 12, ws_banner_saved@ha
	addi 12, 12, ws_banner_saved@l
	stw 0, 0(12)
	stw 3, 4(12)
	bl ws_anchor_banner
	lis 12, ws_banner_saved@ha
	addi 12, 12, ws_banner_saved@l
	lwz 0, 0(12)
	mtlr 0
	lwz 4, 4(12)
	b ws_banner_pull_in
	.size ws_anchor_banner_in, . - ws_anchor_banner_in
	.popsection

/* Ship battle popups (fn_8021F330, fn_8021F0EC): note the sprite (x, y first), then jump on. */
	.global ws_popup_draw
	.type ws_popup_draw, @function
ws_popup_draw:
	lis 12, ws_popup_sprite@ha
	stw 3, ws_popup_sprite@l(12)
	b fn_80005D98
	.size ws_popup_draw, . - ws_popup_draw

/* ws41 (#38): ws_anchor_find with the target box's label first (ws_label_dx, widescreen.c), in its place for
 * ws_set_projection and ws_text_anchor. Entered the same way ws_anchor_find enters the table: a jump with this
 * frame gone, so the table's walk up the stack starts where it did. */
	.pushsection .trkcave_ws41, "ax"
	.global ws_anchor_find_ws41
	.type ws_anchor_find_ws41, @function
ws_anchor_find_ws41:
	stwu 1, -16(1)
	mflr 0
	stw 0, 20(1)
	stw 3, 8(1)
	stw 4, 12(1)
	bl ws_label_dx
	mr 5, 3
	lwz 3, 8(1)
	lwz 4, 12(1)
	lwz 0, 20(1)
	mtlr 0
	addi 1, 1, 16
	cmpwi 5, 0
	beq 1f
	li 3, 1
	blr
1:	b ws_anchor_find
	.size ws_anchor_find_ws41, . - ws_anchor_find_ws41
	.popsection

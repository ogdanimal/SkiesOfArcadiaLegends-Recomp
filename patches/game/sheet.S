/* Justice Shield's sheets of light reach the sides of a wide picture (issue #68).
 *
 * Enrique's move has a flat light behind him for two seconds: four sheets out of three models, 70 wide and 90 high, made to
 * fill the original's picture and little more. In a wide one their sides stood in the open, with black beside them.
 *
 * The attack command that places a model gives it its size once, when its time comes. Right after that the sheets become as much
 * wider as the picture is: x divided by the 4:3 part of the width. The numbers in the attack's data stay as they are, so
 * nothing adds up from one use to the next. In 4:3 the part is 1 and the size stays, bit for bit.
 *
 * In place of lwz r3, 0x68(r30), the command's data: r30 = the running command, r31 = its model (x size at + 0x34). The models'
 * numbers are 0x19D65, 0x19D66 and 0x19D69; no attack on the three discs places 0x19D67 or 0x19D68 with this command. r0, r4, r5,
 * r12, f0, f13 and cr0 are free there.
 *
 * Terminal's light, round Galcian for three seconds: a tube of light, 0x16EC77, placed twice by the same command. Its left and
 * right ends lie just outside the original's picture and inside a wide one. It becomes an oval: x as above, z as it was, because
 * a round tube that wide would close round the camera, which stands beside it. The oval is turned by 22.5 degrees, so that its
 * long side lies across the view (the camera stands at 7, 20 from the middle, that is 19 degrees). In 4:3 nothing is turned. */
	.section .trkcave_sheet, "ax"
	.globl ws_sheet
	.type ws_sheet, @function
ws_sheet:
	lwz 3, 0x68(30)
	lwz 12, 8(3)		/* the model's number */
	addis 12, 12, -2
	addi 12, 12, 0x20000 - 0x19D65
	cmplwi 12, 4
	ble ws_sheet_wide
	b ws_tube		/* another area: too far for a conditional branch */
	.globl ws_sheet_wide
ws_sheet_wide:
	lis 12, (ws_config + 20)@ha	/* its factor, the 4:3 part of the width */
	lfs 13, (ws_config + 20)@l(12)
	lfs 0, 0x34(31)
	fdivs 0, 0, 13
	stfs 0, 0x34(31)
	blr
	.size ws_sheet, . - ws_sheet

/* r12 = the model's number - 0x19D65. */
	.section .trkcave6_tube, "ax"
	.globl ws_tube
	.type ws_tube, @function
ws_tube:
	addis 12, 12, -0x15
	cmplwi 12, 0x16EC77 - 0x19D65 - 0x150000
	bnelr
	lis 12, (ws_config + 20)@ha
	lhz 0, (ws_config + 20)@l(12)	/* the factor's upper half is enough: below 0x3F80 it is below 1 */
	cmplwi 0, 0x3F80
	bgelr
	li 0, 0x1000		/* 65536 is once round */
	stw 0, 0x2C(31)		/* the model's turn round y; the command gave 0 */
	b ws_sheet_wide
	.size ws_tube, . - ws_tube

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
 * r12, f0, f13 and cr0 are free there. */
	.section .trkcave_sheet, "ax"
	.globl ws_sheet
	.type ws_sheet, @function
ws_sheet:
	lwz 3, 0x68(30)
	lwz 12, 8(3)		/* the model's number */
	addis 12, 12, -2
	addi 12, 12, 0x20000 - 0x19D65
	cmplwi 12, 4
	bgtlr
	lis 12, (ws_config + 20)@ha	/* its factor, the 4:3 part of the width */
	lfs 13, (ws_config + 20)@l(12)
	lfs 0, 0x34(31)
	fdivs 0, 0, 13
	stfs 0, 0x34(31)
	blr
	.size ws_sheet, . - ws_sheet

/* #72: a quick state can be saved between an old bounds test caching its
 * distance and the next sky or cloud color pass. Restore the marker before
 * that pass. All three sites have saved LR. r0, r11, r12 and CR0 are dead here.
 * The cloud pass needs its colors in r3 and r5 left intact. */
	.section .trkcave4_sky_entries, "ax"
	.global ws_cloud_list
	.type ws_cloud_list, @function
ws_cloud_list:
	lwz 4, 0(4)
	mr 12, 4
	b .Lcheck
	.size ws_cloud_list, . - ws_cloud_list

	.global ws_sky_list
	.type ws_sky_list, @function
ws_sky_list:
	lwz 24, 0(3)
	mr 12, 24
	b .Lcheck
	.size ws_sky_list, . - ws_sky_list

	/* Only read the computed end if it lies in the 24 MiB of cached RAM.
	 * The list pointer is word-aligned and the offset is a multiple of four. */
.Laddress:
	addis 11, 12, -32768
	addi 11, 11, 4
	srwi 11, 11, 23
	cmplwi 11, 3
	blt .Lend
	blr

	.section .trkcave4_sky_check, "ax"
.Lcheck:
	/* One position/normal/color chunk. The word count after its first
	 * word must match the vertex count and seven words per vertex. */
	lhz 11, 2(12)
	cmplwi 11, 42
	bnelr
	lhz 11, 4(12)
	cmplwi 11, 2
	bltlr
	mulli 11, 11, 7
	addi 11, 11, 1
	lhz 0, 0(12)
	cmplw 11, 0
	bnelr
	slwi 11, 11, 2
	add 12, 12, 11
	b .Laddress
.Lend:
	lwz 11, 4(12)
	/* Already 255, a different tag, or not a finite positive distance? */
	cmpwi 11, 255
	blelr
	srwi 0, 11, 23
	cmplwi 0, 255
	bgelr
	clrlwi 0, 11, 24
	cmplwi 0, 255
	bnelr
	stw 0, 4(12)
	blr

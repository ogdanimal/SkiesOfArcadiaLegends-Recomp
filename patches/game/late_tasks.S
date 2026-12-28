/* ws61: a late task's place in the sorted list, found by halving.
 *
 * TaskRunAll keeps the tasks that draw late (a negative number at task + 0x20) in a list, lowest first, equal ones in
 * the order they came. It looked for the place from the start of the list; in a ship battle that is 188 tasks and some
 * 10,500 steps a picture. Halving finds the same place: the first one with a number above this one's.
 *
 * Called at the walk's start (0x802264D0) in place of the jump to its test; the next word leads past the walk.
 * r4 = the list, r0 = how many, f1 = the task's number, r6 = 0. Gives r6 = the place. r0 and f1 stay; r5, r7, r8 and f0
 * are free there, r4 is loaded again behind it. The link register is in TaskRunAll's frame. */
	.section .trkcave5_tasks, "ax"
	.global ws_task_place
	.type ws_task_place, @function
ws_task_place:
	mr 5, 0
1:	cmpw 6, 5
	bgelr
	add 7, 6, 5
	srwi 7, 7, 1
	slwi 8, 7, 2
	lwzx 8, 4, 8
	lfs 0, 0x20(8)
	fcmpo 0, 1, 0
	cror 2, 1, 2	/* as the walk: on while number >= theirs */
	bne 2f
	addi 6, 7, 1
	b 1b
2:	mr 5, 7
	b 1b
	.size ws_task_place, . - ws_task_place

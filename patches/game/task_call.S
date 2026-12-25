/* The object being drawn, for the frontend's 60 fps mode (ws55). The game's own word for the running task (lbl_80311A7C)
 * also says where the next new task goes in the list: a task that starts another one writes the new one into it. A
 * fighter starts a hit's effects before it draws itself, so its whole model counted as the effect's, and was a
 * stranger to the pictures before and after. ws_task keeps the task that TaskRunAll called; the game's word stays as it is.
 * In place of the read of the task's function in TaskRunAll, lwz r12, 0(r30), and in TaskRunDeferred, lwz r12, 0(r29). */
	.section .ws_task, "aw", @nobits
	.balign 4
	.global ws_task
ws_task:	.space 4

	.section .trkcave4_text, "ax"
	.macro CALL name, task
	.global \name
	.type \name, @function
\name:
	lis 12, ws_task@ha
	stw \task, ws_task@l(12)
	lwz 12, 0(\task)
	blr
	.size \name, . - \name
	.endm
	CALL ws_task_call, 30
	CALL ws_task_call_deferred, 29

/* An object that runs others itself: an effect's puffs of smoke (TaskRunChildList) and the world map's islands and rocks
 * (their cell loader). In place of the bctrl, with r3 = the object run: it's the one being drawn until it
 * returns, then its caller again. */
	.global ws_task_call_inside
	.type ws_task_call_inside, @function
ws_task_call_inside:
	stwu 1, -16(1)
	mflr 0
	stw 0, 20(1)
	lis 11, ws_task@ha
	lwz 0, ws_task@l(11)
	stw 0, 8(1)
	stw 3, ws_task@l(11)
	bctrl
	lis 11, ws_task@ha
	lwz 0, 8(1)
	stw 0, ws_task@l(11)
	lwz 0, 20(1)
	mtlr 0
	addi 1, 1, 16
	blr
	.size ws_task_call_inside, . - ws_task_call_inside

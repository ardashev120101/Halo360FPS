/* steps_room.c: an empty stretch of the program's code. When everything is linked, atomic_steps.py puts a copy of every atomic step of the program here, one that keeps clear of a fault in the Xbox 360's processor (that script says which), and has
   the step's old place jump to it. The game's 600 steps take 36 KB of it; the script stops the build when it is too small. */
__asm__(
	"	.text\n"
	"	.align	2\n"
	"	.globl	steps_room\n"
	"	.type	steps_room, @function\n"
	"steps_room:\n"
	"	.space	0x10000\n"
	"	.size	steps_room, 0x10000\n");

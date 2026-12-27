/* Halo 360 FPS: where a new thread's stack starts (xenon_threads.c, pthread_create), in a header
   of its own so that a test can run code on a stack started the same way. */
#ifndef XENON_THREAD_STACK_H
#define XENON_THREAD_STACK_H

#include <stddef.h>
#include <stdint.h>

/* the first stack pointer of a thread whose stack is the block at stack, bytes long: a little is left
   above its first frame, and it is a multiple of 16, as the PowerPC ABI keeps it. GCC relies on that:
   it zeroes and saves locals with stvx, which drops the address's low four bits. The block is malloc's
   (8-byte aligned), and until 2026-12-06 the stack started at its end less 0x100 as it was: on a block
   8 bytes off 16, xenon_gpu_texture_hud's memset left two of its 13 pointers as the stack had them and
   handed one to free (free(1), the hooks' thread, 19:48 that day) */
static inline void *xenon_thread_stack_top(void *stack, size_t bytes)
{
	return (void *)(((uintptr_t)stack + bytes - 0x100) & ~(uintptr_t)15);
}

#endif

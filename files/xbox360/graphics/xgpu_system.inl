/* xgpu_system.inl: the system layer's draw (system/, its own repo).
   Part of xbox360/graphics/xgpu.c, which #includes it at its end: not compiled on its own. One translation unit,
   so the layer's file-scope variables stay static and GCC addresses them as before;
   they, the types and the #defines are in xgpu.c. */

static void system_draw(void)
{
	if (sys_draw(xe))
		system_forget_constants();
}

/* after the system layer's draw: none of the constants given is known any more (system_draw) */
static void system_forget_constants(void)
{
	all_given = 0;
	memset(constants_given, 0xFF, sizeof(constants_given));
}

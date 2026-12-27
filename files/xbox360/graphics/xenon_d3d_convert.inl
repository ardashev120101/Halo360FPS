/* xenon_d3d_convert.inl: the hooks' working state (2026-12-18; simplified for
direct draws, 2026-12-21). Part of xenon_d3d.inl.

One set for each converter: whoever turns the game's draw calls into the GPU's. Each thread that records has one
(xenon_cv_own); the check mode has another (xenon_memo_check). It is passed down the hooks as their first argument, `cv`. The old names are macros
for the fields of `cv`, so the hooks' code reads as before.

xenon_d3d_memo.inl says what the memo is for. */

/* which part of a draw's translation a word of the game's state belongs to */
enum
{
	XENON_FOR_KEY = 1,          /* the pixel shader's key: which shader draws */
	XENON_FOR_CONSTANTS = 2,    /* the pixel shader's constants the game gives */
	XENON_FOR_STATE = 4,        /* depth, stencil, culling, the channels kept, blending */
	XENON_FOR_EXTRA = 8,        /* vertex constants 192 to 196 */
	XENON_FOR_TEXTURES = 16,    /* how a stage's texture is bound (looked at by xenon_binding_get itself) */
	XENON_FOR_ALL = 31
};

/* a texture at a stage, as the console's GPU takes it */
struct xenon_binding
{
	/* what it was made from (xenon_binding_get). states: the stage's texture mode, addressing and filter; others: the
	HUD's pictures made and the pictures drawn into, counted; frame: xenon_memo's, 0 for none */
	const D3DBaseTexture *texture;
	DWORD data, format, size, states;
	unsigned int generation, write_serial, others;
	unsigned long frame;
	/* what struct xenon_gpu_draw is given for it */
	int handle;
	unsigned char levels, address_u, address_v, filter;
	/* and the pixel shader: the sampler's kind; a HUD picture's flags (xenon_texture.hires); the texture's scale */
	unsigned char sampler, reads_screen, hires;
	unsigned char keep;                   /* its pixels cannot change without `generation` or `write_serial` telling */
	float scale[4];
} __attribute__((aligned(64)));
#define XENON_BINDINGS 128u

struct xenon_memo
{
	/* the game's state at the last draw */
	DWORD render[D3DRS_MAX] __attribute__((aligned(16)));
	DWORD stage[D3DTSS_MAXSTAGES * D3DTSS_MAX] __attribute__((aligned(16)));
	float viewport[2][4], fade[4], scale[D3DTSS_MAXSTAGES][4] __attribute__((aligned(16)));
	struct xenon_view_place place;        /* the viewport's, on the screen */
	unsigned int view_from, view_to;      /* its corners as a draw's scissor has them; 0: the whole picture */
	const D3DSurface *surface;            /* and of which picture it is (xenon_into.surface) */
	long ui_offset;
	int target;
	unsigned int level;
	unsigned char hires;                  /* stage 0's binding's */
	unsigned char loading_screen;         /* device.loading_screen's: the draw is one of its two */
	const struct xenon_program *program;
	unsigned long frame;                  /* the frame it is of, + 1 */
	unsigned int again;                   /* parts to make again whatever the state says (an experiment changed the draw) */
	/* what has changed since the last draw handed over: XENON_GPU_SAME_* bits that do not hold */
	unsigned int owed;
	int shader, pixel_shader;             /* of the last draw handed over */
	struct nv2a_pixel_shader_key key;
	struct xenon_binding bindings[XENON_BINDINGS];
	/* (looked: textures the game's cache does not hold, whose pixels are looked at again for every draw; the last one) */
	struct { unsigned long draws, shaders, constants, states, bindings, looked; DWORD looked_data, looked_format; } counts;
};

#define XENON_PROGRAMS 256

/* what of a vertex shader's inputs the streams give: worked out when a program is drawn with another declaration, or with
other streams set, than the last time (it asked every element for every input, for every draw, until 2026-12-21) */
struct xenon_supply
{
	const void *declaration;
	unsigned char streams;       /* 1, 2: stream 0, 1 is set */
	unsigned char used;          /* 1, 2: the shader's vertices come from stream 0, 1; 4: from a third (never kept) */
	unsigned int missing;        /* the inputs no stream gives, a bit each */
	/* (2026-12-22, xenon_vertices_own) how the game's vertices lie, for the program's form that reads them as they are;
	NULL: it has none for these. own_known: that has been asked, with these strides */
	const struct xvp_layout *own;
	unsigned long own_strides[2];
	unsigned char own_known;
	unsigned long converted;     /* bytes converted for the frame alone since the log's last line of them */
};

struct xenon_cv
{
	struct xenon_gpu_recorder *gpu;       /* xbox360/graphics's side of this recorder */
	float hudcode_uv[2];
	int hudcode_uv_known, hudcode_sheet;
	unsigned long skips[NUMBER_OF_XENON_SKIPS], drawn;
	unsigned long served;                 /* draws from a kept copy of their vertices */
	unsigned long own;                    /* and from the level's own */
	/* (2026-12-21) vertices converted: [0] for the frame alone, [1] into kept copies (time base ticks); and this frame's of
	both */
	struct { unsigned long times, bytes, ticks; } converted[2];
	unsigned long converted_in_frame;
	struct xenon_gpu_draw draw;           /* the last draw's description, brought up to date for the next */
	struct xenon_memo memo;
	struct xenon_supply supplies[XENON_PROGRAMS];   /* by the vertex program's place in xenon_programs */
	unsigned char lately[64];             /* where a vertex program was found last (xenon_program_get) */
	unsigned char *scratch;               /* (HALO_XENON_CONVERT_SCRATCH, xenon_vertices_convert) */
	unsigned long scratch_bytes;
	/* (the arrays on 16-byte boundaries, as the static arrays they were) */
	float submit_constants[XENON_GPU_VERTEX_CONSTANTS - 192][4] __attribute__((aligned(16)));   /* (registers 192 to 196) */
	float pixel_constants[XENON_GPU_PIXEL_CONSTANTS + 192][4] __attribute__((aligned(16)));    /* (with the HUD code's table) */
} __attribute__((aligned(128)));   /* (no line shared with another converter or another thread's data) */

/* every recorder's, by the scheduler's slot of its thread (0: the game's), and which is this thread's
(xenon_recorder_begin, xenon_d3d_direct.inl) */
#define XENON_RECORDERS 6
static struct xenon_cv xenon_cv_main;
static struct xenon_cv *xenon_cvs[XENON_RECORDERS] = { &xenon_cv_main };
static RECORDER_LOCAL struct xenon_cv *xenon_cv_own = &xenon_cv_main;
static struct { unsigned long parts, spilled; } xenon_part_counts;   /* (xenon_d3d_direct.inl, the parts) */

/* ---------- the tables' lock

The recorders share the tables of vertex programs, pixel shaders, textures and kept vertices, and xbox360/graphics's own behind
them. What nearly every draw asks for is found without this lock: a vertex program (xenon_program_get), a texture as this
recorder found it before in the frame (xenon_binding_get), vertices in a kept copy (xenon_span_quick), the pixel shader of
the last draw. The rest is asked for with it: a few hundred times a frame, a few tenths of a microsecond each. It is held
for longer only while something is made (a texture, a shader), which others may be about to ask for anyway; a copy of vertices
is made without it (xenon_span_copy).
Whoever waits naps; nothing is waited for while it is held. */
static struct { volatile int held; } xenon_tables_lock __attribute__((aligned(128)));
static struct { unsigned long waits, wait_ticks, longest; } xenon_tables_waits __attribute__((aligned(128)));

static void xenon_tables_enter(void)
{
	int none = 0;
	unsigned int began;

	if (__builtin_expect(__atomic_compare_exchange_n(&xenon_tables_lock.held, &none, 1, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED), 1))
		return;
	began = xenon_gpu_ticks();
	do
	{
		extern void xenon_thread_nap(void);

		while (xenon_tables_lock.held)
		{
			xenon_thread_nap();
			if (__builtin_expect(xenon_gpu_ticks() - began > 2u * 49875000u, 0))
			{
				platform_log("xenon: FAULT: the drawing's tables have been locked for two seconds");
				began = xenon_gpu_ticks();
			}
		}
		none = 0;
	}
	while (!__atomic_compare_exchange_n(&xenon_tables_lock.held, &none, 1, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED));
	/* (counted with the lock held) */
	began = xenon_gpu_ticks() - began;
	xenon_tables_waits.waits++;
	xenon_tables_waits.wait_ticks += began;
	if (began > xenon_tables_waits.longest)
		xenon_tables_waits.longest = began;
}

static void xenon_tables_leave(void)
{
	__atomic_store_n(&xenon_tables_lock.held, 0, __ATOMIC_RELEASE);
}

#define xenon_skips (cv->skips)
#define xenon_drawn (cv->drawn)
#define xenon_hudcode_uv (cv->hudcode_uv)
#define xenon_hudcode_uv_known (cv->hudcode_uv_known)
#define xenon_hudcode_sheet (cv->hudcode_sheet)

/* xgpu_direct.h: draws written straight as the GPU's command words (2026-12-21).

A writer (struct xd_writer) knows what the GPU's registers will hold once every word it has written has run, and writes
only what a draw needs changed: the control words, the two shaders, the shader constants, the fetch constants, the
draw. One thread owns a writer; nothing in it is shared.

  xd_page       the words go here from now on (a page: memory the GPU reads, on a 128-byte line). The registers carry
                over from one page to the next: the GPU keeps them between indirect buffers
  xd_begin      a cut: something else drew in between (a resolve, libxenon's own draws). Nothing is taken as known any
                more, and the target's own registers are written
  xd_home       where the game keeps the vertex shader's first 192 constants: they are taken from there, not copied here
  xd_home_new   groups of four of them that the game has given new values (it has compared them already)
  xd_constants  registers first, first + 1 ... of the 512 (from 192 on; from 256 the pixel shader's) are to hold these
                values from the next draw on
  xd_texture    the six words that describe the texture at a stage, from the next draw on
  xd_draw       a draw with this state. same: the parts of the state that are as at the last xd_draw (XD_SAME_*): not
                looked at again

Rules of this GPU the writer keeps (each measured or read):
  - shader constants only in whole groups of 4 registers (written singly they hang it);
  - values of constants and fetch constants start on 16 bytes (libxenon pads with no-op words before the header);
  - 0x2007 and 0x2102 once a cut, never between draws (each then waits for the draw before);
  - a fetch flush after fetch constants change, as libxenon.
And one of this processor: a store into a line that is in no cache first reads the line from memory (about 200 ns), though
all of it is about to be written. So the page's lines are claimed before they are written (XD_CLAIM, dcbz on the console).

Plain C, no console calls.sh). */
#ifndef XGPU_DIRECT_H
#define XGPU_DIRECT_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>
#if defined(__ALTIVEC__) && defined(__powerpc__)
#include <altivec.h>
#define XD_VECTORS 1
#undef bool
#undef vector
#undef pixel
#endif

#define XD_REGISTERS 512u            /* shader constants: 256 of the vertex shader's, then 256 of the pixel shader's */
#define XD_GROUPS (XD_REGISTERS / 4u)
#define XD_MASK_WORDS (XD_GROUPS / 32u)
#define XD_STAGES 4u
#define XD_HOME_GROUPS 48u           /* the 192 constants the game keeps itself */
#define XD_NOP 0x80000000u           /* a word that does nothing (type 2) */
#define XD_PAGE_ALIGN 128u           /* an indirect buffer starts on a line, or the GPU hangs */
#define XD_LINE_WORDS 32u
/* a whole line that is about to be written: taken without reading it. What it held is gone */
#ifndef XD_CLAIM
#define XD_CLAIM(line) ((void)(line))
#endif

/* The most words one draw can take: every group of constants behind, each alone (16 words, a header, at most 3 to
align), the fetch constants (4 stages and the vertices: 30, two headers, 6 to align, the flush 4), control 10, stencil
3, blend colour 5, depth slope 9, shaders 10, the window 3, the farthest depth 2, the draw 5; and a cut's own words (xd_begin: 36) */
#define XD_DRAW_WORDS (XD_GROUPS * 20u + 46u + 47u + 36u)

struct xd_target                     /* what is drawn into */
{
	uint32_t surface_info, color_info, depth_info;   /* 0x2000 to 0x2002 */
	uint32_t width, height;
};

struct xd_program                    /* a pair of shaders in the GPU's memory */
{
	uint32_t pixel_address, pixel_words, vertex_address, vertex_words;   /* what the load packets take */
	uint32_t control, misc;          /* 0x2180, 0x2181: the two shaders' together */
};

struct xd_state                      /* a draw, in the GPU's numbers */
{
	uint32_t control[9];             /* 0x2200 to 0x2208 */
	uint32_t stencil;                /* reference, mask, write mask (both faces); used when control[0]'s bit 0 is set */
	uint32_t blend_color;            /* the game's: alpha, red, green, blue; used when blend_reads_color is */
	uint32_t slope;                  /* the depth added for a surface's tilt, a float's bits */
	int blend_reads_color;
	const struct xd_program *program;
	uint32_t vertices, vertex_words; /* where its vertex 0 is, and the words from there it may read */
	uint32_t second, second_words;   /* the same of a second stream; 0: none */
	uint32_t primitive, count;       /* the GPU's kind; vertices, or indices */
	uint32_t indices;                /* 16-bit ones, where they are; 0: not indexed */
	uint32_t window_from, window_to; /* the corners of the part of the target it may change (0x2081, 0x2082); window_to 0: all */
	uint32_t farthest;               /* every point at the farthest depth, 0 (the viewport's depth scale, 0x2113) */
};

struct xd_counts { unsigned long draws, cuts, control, program, constant, fetch, draw; };   /* words, by kind */

enum { XD_SAME_CONTROL = 1 /* control, stencil, blend colour, slope */, XD_SAME_PROGRAM = 2 };

enum { XD_KNOWN_CONTROL = 1, XD_KNOWN_STENCIL = 2, XD_KNOWN_BLEND = 4, XD_KNOWN_SLOPE = 8, XD_KNOWN_PROGRAM = 16,
	XD_KNOWN_VERTICES = 32, XD_KNOWN_FETCH = 64 /* and 128, 256, 512: a bit a stage */ };

struct xd_writer
{
	uint32_t *at, *end;              /* the next word; the page's end */
	uint32_t *page;                  /* the page's first word */
	uint32_t *claimed;               /* the page's lines before this are ours (XD_CLAIM) */
	const uint32_t (*home)[4];       /* the vertex shader's first 192 constants, on 16 bytes (xd_home) */
	unsigned int known;              /* XD_KNOWN_*: what of the fields below the GPU holds */
	uint32_t control[9], stencil, blend_color, slope;
	uint32_t window_from, window_to, whole;   /* what 0x2081 and 0x2082 hold; the target's far corner */
	uint32_t farthest;               /* what 0x2113 holds: 1 for 0.0, 0 for 1.0 */
	struct xd_program program;
	uint32_t fetch[XD_STAGES][6], vertices, vertex_words, second, second_words;
	uint32_t used[XD_MASK_WORDS];    /* groups that have been given values */
	uint32_t behind[XD_MASK_WORDS];  /* groups whose values the GPU does not hold yet */
	struct xd_counts counts;
	uint32_t constants[XD_REGISTERS][4] __attribute__((aligned(16)));
} __attribute__((aligned(128)));

static inline void xd_page(struct xd_writer *w, uint32_t *words, unsigned int count)
{
	w->page = w->at = w->claimed = words;
	w->end = words + count;
}

/* the lines of the next `count` words */
static inline void xd_claim(struct xd_writer *w, unsigned int count)
{
	const uint32_t *to = (size_t)(w->end - w->at) < count ? w->end : w->at + count;

	for (; w->claimed < to; w->claimed += XD_LINE_WORDS)
		XD_CLAIM(w->claimed);
}

/* room for one more draw (and a cut's start) in the page */
static inline int xd_room(const struct xd_writer *w)
{
	return w->at && (size_t)(w->end - w->at) >= XD_DRAW_WORDS;
}

static inline void xd_word(struct xd_writer *w, uint32_t word) { *w->at++ = word; }

/* `count` registers from `reg` on follow */
static inline void xd_registers(struct xd_writer *w, unsigned int reg, unsigned int count)
{
	*w->at++ = ((count - 1u) << 16) | reg;
}

/* the same, the values starting on 16 bytes (from the page's start, itself on a line) */
static inline void xd_registers_aligned(struct xd_writer *w, unsigned int reg, unsigned int count)
{
	while (((size_t)(w->at - w->page) & 3u) != 3u)
		*w->at++ = XD_NOP;
	xd_registers(w, reg, count);
}

static inline uint32_t xd_float(float value)
{
	uint32_t word;

	memcpy(&word, &value, 4);
	return word;
}

static inline void xd_begin(struct xd_writer *w, const struct xd_target *t)
{
	unsigned int i;

	w->known = 0;
	xd_claim(w, 40);
	for (i = 0; i < XD_MASK_WORDS; i++)
		w->behind[i] = w->used[i];
	w->counts.cuts++;
	w->farthest = 0;
	w->window_from = 0;
	w->window_to = w->whole = t->width | (t->height << 16);
	xd_registers(w, 0x2080, 3);      /* the window: offset 0, 0; corners */
	xd_word(w, 0);
	xd_word(w, 0);
	xd_word(w, w->whole);
	xd_registers(w, 0x2000, 3);
	xd_word(w, t->surface_info);
	xd_word(w, t->color_info);
	xd_word(w, t->depth_info);
	xd_registers(w, 0x200d, 1);
	xd_word(w, 0);
	xd_registers(w, 0x2100, 3);      /* the indices' limits, and the index offset (0x2102) */
	xd_word(w, 0x00ffffff);
	xd_word(w, 0);
	xd_word(w, 0);
	xd_registers(w, 0x2104, 1);      /* every colour channel (a draw that leaves some alone does it with its blend) */
	xd_word(w, 0xf);
	/* (the alpha reference, unused; the viewport, drawn half a pixel up and left: xgpu_draw.inl viewport_half_pixel) */
	xd_registers(w, 0x210e, 7);
	xd_word(w, 0);
	xd_word(w, xd_float((float)t->width * 0.5f));
	xd_word(w, xd_float((float)t->width * 0.5f - 0.5f));
	xd_word(w, xd_float(-(float)t->height * 0.5f));
	xd_word(w, xd_float((float)t->height * 0.5f - 0.5f));
	xd_word(w, xd_float(1.0f));
	xd_word(w, 0);
	xd_registers(w, 0x2301, 1);      /* no multisampling */
	xd_word(w, 0);
	xd_registers(w, 0x2312, 1);
	xd_word(w, 0xffff);
	xd_registers(w, 0x2007, 1);
	xd_word(w, 0);
}

/* register `reg` is to hold these 16 bytes */
static inline void xd_constant(struct xd_writer *w, unsigned int reg, const void *value)
{
	uint32_t *held = w->constants[reg];
	unsigned int group = reg >> 2;
#ifdef XD_VECTORS
	/* (any address: two loads and a permute; one compare) */
	__vector unsigned int a = vec_ld(0, (const unsigned int *)value), b = vec_ld(15, (const unsigned int *)value);
	__vector unsigned int want = vec_perm(a, b, vec_lvsl(0, (const unsigned char *)value));

	if (vec_all_eq(want, vec_ld(0, (const unsigned int *)held)) && (w->used[group >> 5] >> (group & 31u) & 1u))
		return;
	vec_st(want, 0, (unsigned int *)held);
#else
	if (!memcmp(held, value, 16) && (w->used[group >> 5] >> (group & 31u) & 1u))
		return;
	memcpy(held, value, 16);
#endif
	w->used[group >> 5] |= 1u << (group & 31u);
	w->behind[group >> 5] |= 1u << (group & 31u);
}

static inline void xd_constants(struct xd_writer *w, unsigned int first, const float *values, unsigned int count)
{
	unsigned int i;

	for (i = 0; i < count; i++)
		xd_constant(w, first + i, values + i * 4);
}

static inline void xd_home(struct xd_writer *w, const float *values) { w->home = (const uint32_t (*)[4])(const void *)values; }

/* groups 0 to 31, and 32 to 47, a bit each: written by the game since the last call */
static inline void xd_home_new(struct xd_writer *w, uint32_t first, uint32_t rest)
{
	w->used[0] |= first;
	w->behind[0] |= first;
	w->used[1] |= rest & 0xffffu;
	w->behind[1] |= rest & 0xffffu;
}

/* what register `reg` is to hold: the game's own, or what xd_constant gave */
static inline const uint32_t *xd_held(const struct xd_writer *w, unsigned int reg)
{
	return reg < XD_HOME_GROUPS * 4u ? w->home[reg] : w->constants[reg];
}

static inline void xd_texture(struct xd_writer *w, unsigned int stage, const uint32_t words[6])
{
	uint32_t *held = w->fetch[stage], differ = 0;
	unsigned int i;

	for (i = 0; i < 6; i++)
	{
		differ |= held[i] ^ words[i];
		held[i] = words[i];
	}
	if (differ)
		w->known &= ~(XD_KNOWN_FETCH << stage);
}

/* the groups behind, written: runs of neighbours in one packet */
static inline void xd_constants_write(struct xd_writer *w)
{
	unsigned int word;

	for (word = 0; word < XD_MASK_WORDS; word++)
	{
		uint32_t behind = w->behind[word];

		while (behind)
		{
			unsigned int first = (unsigned int)__builtin_ctz(behind), count = 1, i;
			const uint32_t *from;
			uint32_t *to;

			behind >>= first;
			while (count < 32u - first && (behind >> count & 1u))
				count++;
			/* (the game's own constants lie apart from the others) */
			if (word == 1 && first < 16u && first + count > 16u)
				count = 16u - first;
			behind = first + count == 32u ? 0 : (behind >> count) << (first + count);
			xd_claim(w, count * 16u + 4u);
			xd_registers_aligned(w, 0x4000u + (word * 32u + first) * 16u, count * 16u);
			from = xd_held(w, (word * 32u + first) * 4u);
			/* (the place is kept here while a group is copied: a vector's store may be anywhere for all the compiler knows,
			so w->at was read back after each one, just stored, 40 cycles a time: 0.24 ms a frame of a30's fight, the
			profile of 2026-12-21) */
			to = w->at;
			for (i = 0; i < count; i++, from += 16, to += 16)
			{
#ifdef XD_VECTORS
				const __vector unsigned int a = vec_ld(0, (const unsigned int *)from), b = vec_ld(16, (const unsigned int *)from);
				const __vector unsigned int c = vec_ld(32, (const unsigned int *)from), d = vec_ld(48, (const unsigned int *)from);

				vec_st(a, 0, (unsigned int *)to);
				vec_st(b, 16, (unsigned int *)to);
				vec_st(c, 32, (unsigned int *)to);
				vec_st(d, 48, (unsigned int *)to);
#else
				memcpy(to, from, 64);
#endif
			}
			w->at = to;
		}
		w->behind[word] = 0;
	}
}

/* the control words and what belongs to them */
static inline void xd_control(struct xd_writer *w, const struct xd_state *s)
{
	/* from the first that changed to the last */
	{
		unsigned int first = 0, last = 9;

		if (w->known & XD_KNOWN_CONTROL)
		{
			while (first < 9 && s->control[first] == w->control[first])
				first++;
			while (last > first && s->control[last - 1] == w->control[last - 1])
				last--;
		}
		if (first < last)
		{
			unsigned int i;

			xd_registers(w, 0x2200u + first, last - first);
			for (i = first; i < last; i++)
				xd_word(w, w->control[i] = s->control[i]);
		}
	}
	if ((s->control[0] & 1u) && !((w->known & XD_KNOWN_STENCIL) && w->stencil == s->stencil))
	{
		w->stencil = s->stencil;
		w->known |= XD_KNOWN_STENCIL;
		xd_registers(w, 0x210c, 2);
		xd_word(w, s->stencil);
		xd_word(w, s->stencil);
	}
	if (s->blend_reads_color && !((w->known & XD_KNOWN_BLEND) && w->blend_color == s->blend_color))
	{
		w->blend_color = s->blend_color;
		w->known |= XD_KNOWN_BLEND;
		xd_registers(w, 0x2105, 4);  /* red, green, blue, alpha */
		xd_word(w, xd_float((float)(s->blend_color >> 16 & 0xffu) / 255.0f));
		xd_word(w, xd_float((float)(s->blend_color >> 8 & 0xffu) / 255.0f));
		xd_word(w, xd_float((float)(s->blend_color & 0xffu) / 255.0f));
		xd_word(w, xd_float((float)(s->blend_color >> 24) / 255.0f));
	}
	if (!((w->known & XD_KNOWN_SLOPE) && w->slope == s->slope))
	{
		/* (front and back faces' scale and offset; the four after them are written as libxenon does, once a cut) */
		unsigned int count = w->known & XD_KNOWN_SLOPE ? 4 : 8, i;

		w->slope = s->slope;
		xd_registers(w, 0x2380, count);
		xd_word(w, s->slope);
		xd_word(w, 0);
		xd_word(w, s->slope);
		for (i = 3; i < count; i++)
			xd_word(w, 0);
	}
}

static inline void xd_draw(struct xd_writer *w, const struct xd_state *s, unsigned int same)
{
	uint32_t *before = w->at;
	unsigned int stage;
	int fetched = 0;

	/* (all but the constants: 139 words at the most) */
	xd_claim(w, 139);
	if (!(same & XD_SAME_CONTROL) || !(w->known & XD_KNOWN_CONTROL))
		xd_control(w, s);
	{
		const uint32_t from = s->window_to ? s->window_from : 0, to = s->window_to ? s->window_to : w->whole;

		if (from != w->window_from || to != w->window_to)
		{
			xd_registers(w, 0x2081, 2);
			xd_word(w, w->window_from = from);
			xd_word(w, w->window_to = to);
		}
	}
	if (s->farthest != w->farthest)
	{
		w->farthest = s->farthest;
		xd_registers(w, 0x2113, 1);
		xd_word(w, xd_float(s->farthest ? 0.0f : 1.0f));
	}
	w->counts.control += (unsigned long)(w->at - before);
	before = w->at;
	/* the shaders: only the one that changed is loaded */
	if (!(same & XD_SAME_PROGRAM) || !(w->known & XD_KNOWN_PROGRAM))
	{
		const struct xd_program *p = s->program;
		int pixel = !(w->known & XD_KNOWN_PROGRAM) || p->pixel_address != w->program.pixel_address;
		int vertex = !(w->known & XD_KNOWN_PROGRAM) || p->vertex_address != w->program.vertex_address;

		if (pixel)
		{
			xd_word(w, 0xc0012700u);
			xd_word(w, p->pixel_address | 1u);
			xd_word(w, p->pixel_words);
		}
		if (vertex)
		{
			xd_word(w, 0xc0012700u);
			xd_word(w, p->vertex_address);
			xd_word(w, p->vertex_words);
		}
		if (pixel || vertex)
		{
			xd_registers(w, 0x2180, 3);
			xd_word(w, p->control);
			xd_word(w, p->misc);
			xd_word(w, 0xffffffffu);
			w->program = *p;
		}
	}
	w->counts.program += (unsigned long)(w->at - before);
	before = w->at;
	xd_constants_write(w);
	w->counts.constant += (unsigned long)(w->at - before);
	before = w->at;
	xd_claim(w, 60);
	/* the textures that changed: neighbours in one packet */
	for (stage = 0; stage < XD_STAGES; stage++)
	{
		unsigned int last = stage, i;

		while (last < XD_STAGES && !(w->known & (XD_KNOWN_FETCH << last)))
			last++;
		if (last == stage)
			continue;
		xd_registers_aligned(w, 0x4800u + stage * 6u, (last - stage) * 6u);
		for (i = stage * 6u; i < last * 6u; i++)
			xd_word(w, w->fetch[0][i]);
		fetched = 1;
		stage = last;
	}
	/* the vertices: the last two words of a group of three slots, written whole; a second stream's the two before them */
	if (!((w->known & XD_KNOWN_VERTICES) && w->vertices == s->vertices && w->vertex_words == s->vertex_words &&
		w->second == s->second && w->second_words == s->second_words))
	{
		w->vertices = s->vertices;
		w->vertex_words = s->vertex_words;
		w->second = s->second;
		w->second_words = s->second_words;
		xd_registers_aligned(w, 0x4800u + 186u, 6);
		xd_word(w, 0);
		xd_word(w, 0);
		xd_word(w, s->second ? s->second | 3u : 0);
		xd_word(w, s->second ? 0x10000002u | ((s->second_words > 0xffffffu ? 0xffffffu : s->second_words) << 2) : 0);
		xd_word(w, s->vertices | 3u);
		xd_word(w, 0x10000002u | ((s->vertex_words > 0xffffffu ? 0xffffffu : s->vertex_words) << 2));
		fetched = 1;
	}
	if (fetched)
	{
		xd_registers(w, 0x5000, 3);
		xd_word(w, 0);
		xd_word(w, 0x00025000);
		xd_word(w, 0);
	}
	w->known |= XD_KNOWN_CONTROL | XD_KNOWN_SLOPE | XD_KNOWN_PROGRAM | XD_KNOWN_VERTICES | (XD_KNOWN_FETCH * 15u);
	w->counts.fetch += (unsigned long)(w->at - before);
	before = w->at;
	if (s->indices)
	{
		xd_word(w, 0xc0032201u);
		xd_word(w, 0);
		xd_word(w, s->primitive | (s->count << 16));
		xd_word(w, s->indices);
		xd_word(w, s->count | 0x40000000u);
	}
	else
	{
		xd_word(w, 0xc0012201u);
		xd_word(w, 0);
		xd_word(w, 0x80u | s->primitive | (s->count << 16));
	}
	w->counts.draw += (unsigned long)(w->at - before);
	w->counts.draws++;
}

#ifdef XENON_XGPU_H
/* what is drawn, of one of the game's draws (xgpu.h): the kind, and the vertices of that many points, lines, a line strip,
triangles, a fan, a strip, rectangles, quads */
static inline void xd_count_of(struct xd_state *s, const struct xenon_gpu_draw *d)
{
	uint32_t n = d->primitive_count;

	s->primitive = (uint32_t)d->primitive;
	s->count = d->primitive == 1 ? n : d->primitive == 2 ? n * 2u : d->primitive == 3 ? n + 1u : d->primitive == 4 ||
		d->primitive == 8 ? n * 3u : d->primitive == 13 ? n * 4u : n + 2u;
}

/* the rest of it as the GPU's numbers: everything but its shaders, textures, vertices and indices.
has_depth: what it draws into has a depth buffer (the screen, the 320x240 picture); hiz: its RB_HIZCONTROL word.
The same words libxenon's setters make of it in xgpu_draw.inl's draw_emit */
static inline void xd_state_of(struct xd_state *s, const struct xenon_gpu_draw *d, int has_depth, uint32_t hiz)
{
	uint32_t source = d->blend ? d->blend_source : 1u, destination = d->blend ? d->blend_destination : 0u;
	uint32_t operation = d->blend ? d->blend_operation : 0u, color, alpha;

	s->control[0] = 0x80u | ((uint32_t)d->depth_function << 4) | (has_depth && d->depth_test ? 2u : 0u) |
		(has_depth && d->depth_write ? 4u : 0u);
	if (d->stencil && !d->target)
	{
		uint32_t face = (uint32_t)d->stencil_function | ((uint32_t)d->stencil_fail << 3) | ((uint32_t)d->stencil_pass << 6) |
			((uint32_t)d->stencil_depth_fail << 9);

		s->control[0] |= 1u | (face << 8) | (face << 20);
		s->stencil = (uint32_t)d->stencil_reference | ((uint32_t)d->stencil_mask << 8) | ((uint32_t)d->stencil_write_mask << 16);
	}
	else
		s->control[0] |= (7u << 8) | (7u << 20);
	/* (a channel the draw leaves alone: nothing of the new, all of the old) */
	color = d->keep_color ? 1u << 8 : source | (operation << 5) | (destination << 8);
	alpha = d->keep_alpha ? 1u << 8 : source | (operation << 5) | (destination << 8);
	s->control[1] = color | (alpha << 16);
	s->control[2] = 0x87000007u;
	s->control[3] = hiz;
	s->control[4] = 0x00080000u;
	s->control[5] = 0x00010000u | d->cull | (d->depth_slope != 0.0f ? 0x1800u : 0u);
	s->control[6] = 0x0000043fu;
	s->control[7] = 0;
	s->control[8] = 4;
	s->slope = d->depth_slope != 0.0f ? xd_float(d->depth_slope * 16.0f) : 0;
	s->blend_reads_color = d->blend && ((source >= 12 && source <= 15) || (destination >= 12 && destination <= 15));
	s->blend_color = d->blend_color;
	xd_count_of(s, d);
}
#endif

#endif

/* shader_index.h: the shader file's shaders found by their fingerprint without a walk through all of them (2026-12-21).

   A shader is looked for at its first use, and the two of a trimmed pair at the pair's first draw: until now each time from
   the list's start, up to 3,755 entries of 44 bytes, 165 KB that the picture's own data had pushed out of the cache. Here a
   fingerprint leads to a chain of the entries that may have it, in the list's order, so the first that fits is the one the
   walk found. (Several entries can share a fingerprint: a vertex and a pixel shader, a trimmed one and a whole one; the
   caller looks at the entry, as before.) No GPU in it. */
#ifndef SHADER_INDEX_H
#define SHADER_INDEX_H

#include <stdint.h>

#define SHADER_INDEX_CHAINS 4096u   /* (a power of two) */

struct shader_index
{
	/* an entry's place + 1; 0: none */
	unsigned short first[SHADER_INDEX_CHAINS], last[SHADER_INDEX_CHAINS];
	unsigned short next[MAXIMUM_SHADERS];
};

static unsigned int shader_index_chain(uint32_t hash)
{
	return (hash ^ hash >> 12 ^ hash >> 24) & (SHADER_INDEX_CHAINS - 1);
}

/* the entry at `place`, whose fingerprint is `hash`: the entries are given in the list's order, each once */
static void shader_index_add(struct shader_index *x, unsigned int place, uint32_t hash)
{
	unsigned int chain = shader_index_chain(hash);

	x->next[place] = 0;
	if (x->last[chain])
		x->next[x->last[chain] - 1] = (unsigned short)(place + 1);
	else
		x->first[chain] = (unsigned short)(place + 1);
	x->last[chain] = (unsigned short)(place + 1);
}

/* for (at = shader_index_first(x, hash); at; at = x->next[at - 1]) ... shaders[at - 1], whose hash may be another */
static unsigned int shader_index_first(const struct shader_index *x, uint32_t hash)
{
	return x->first[shader_index_chain(hash)];
}

#endif

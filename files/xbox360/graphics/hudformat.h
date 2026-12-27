/* hudformat: the high-res HUD's sheets in the GPU's smaller texture formats (HUD memory techniques,
   2026-12-04).

   Header only, plain C, no libxenon: the same code encodes on the console (xbox360/graphics/xgpu.c,
   xenon_gpu_texture_hud), in the format bench and on the Mac.

   Input: one level of 32-bit words 0xAARRGGBB, width x height. Output: the level's blocks (or texels)
   in rows, little-endian bytes, as a .dds file holds them: the GPU reads them with endian 0 ("as
   stored", xbox360/graphics/xtexture.h), as it reads the maps' DXT blocks. hudfmt_decode turns them back
   into 0xAARRGGBB the way the GPU is expected to (the bench checks that against the GPU itself).

   Single-channel formats (L8, DXT5A, DXT3A, DXT3A_AS_1_1_1_1) hold one value a texel: the sheet's
   alpha. The GPU hands it to every channel (swizzle), which is right for the sheets whose red, green,
   blue and alpha are equal (all the HUD's grey sheets), and for
   the white ones with the colour channels made one (class W). Two-channel formats (DXN, CTX1, 8_8)
   hold grey and alpha (class LA). */
#ifndef HUDFORMAT_H
#define HUDFORMAT_H

#include <stdint.h>
#include <string.h>

/* (not every user calls every function) */
#if defined(__GNUC__)
#define HUDFMT_FN static __attribute__((unused))
#define HUDFMT_DATA __attribute__((unused))
#else
#define HUDFMT_FN static
#define HUDFMT_DATA
#endif

enum
{
	HUDFMT_ARGB8888,   /* 32 bits a texel, as today */
	HUDFMT_ARGB4444,   /* 16 */
	HUDFMT_ARGB1555,   /* 16, alpha one bit */
	HUDFMT_RGB565,     /* 16, no alpha (opaque) */
	HUDFMT_DXT1,       /* 4, alpha one bit (below half: transparent black) */
	HUDFMT_DXT3,       /* 8, alpha 4 bits */
	HUDFMT_DXT5,       /* 8, alpha interpolated */
	HUDFMT_L8,         /* 8, one channel exact (k_8) */
	HUDFMT_DXT5A,      /* 4, one channel interpolated (BC4) */
	HUDFMT_DXT3A,      /* 4, one channel 4 bits */
	HUDFMT_DXT3A_1111, /* 4, four 1-bit channels; here one mask, in every bit */
	HUDFMT_DXN,        /* 8, two channels interpolated (BC5): grey, alpha */
	HUDFMT_CTX1,       /* 4, two channels on a line between two end points: grey, alpha */
	HUDFMT_L8A8,       /* 16, two channels exact (k_8_8): grey, alpha */
	HUDFMT_COUNT
};

static const char *const hudfmt_names[HUDFMT_COUNT] HUDFMT_DATA = {
	"argb8888", "4444", "1555", "565", "dxt1", "dxt3", "dxt5", "l8", "dxt5a", "dxt3a", "1111", "dxn", "ctx1", "l8a8" };

/* the GPU's format numbers (Xenia's xenos.h TextureFormat; xsdk's texture.c for DXN 49 and DXT5A 59) */
static const unsigned int hudfmt_gpu_format[HUDFMT_COUNT] HUDFMT_DATA = { 6, 15, 3, 4, 18, 19, 20, 2, 59, 58, 61, 49, 60, 10 };
/* texels across a block (1 or 4) and bytes a block */
static const unsigned int hudfmt_block_texels[HUDFMT_COUNT] HUDFMT_DATA = { 1, 1, 1, 1, 4, 4, 4, 1, 4, 4, 4, 4, 4, 1 };
static const unsigned int hudfmt_block_bytes[HUDFMT_COUNT] HUDFMT_DATA = { 4, 2, 2, 2, 8, 16, 16, 1, 8, 8, 8, 16, 8, 2 };
/* channels it keeps: 4 (colour and alpha), 2 (grey and alpha), 1 (one value) */
static const unsigned int hudfmt_channels[HUDFMT_COUNT] HUDFMT_DATA = { 4, 4, 4, 4, 4, 4, 4, 1, 1, 1, 1, 2, 2, 2 };

HUDFMT_FN unsigned int hudfmt_find(const char *name)
{
	unsigned int index;

	for (index = 0; name && index < HUDFMT_COUNT; index++)
		if (!strcmp(name, hudfmt_names[index]))
			return index;
	return HUDFMT_COUNT;
}

/* bytes of one level */
HUDFMT_FN unsigned long hudfmt_level_bytes(unsigned int format, unsigned int width, unsigned int height)
{
	unsigned int b = hudfmt_block_texels[format];

	return (unsigned long)((width + b - 1) / b) * ((height + b - 1) / b) * hudfmt_block_bytes[format];
}

/* ---- helpers ---- */
HUDFMT_FN inline unsigned int hudfmt_ch(uint32_t word, int c) { return (word >> (c * 8)) & 255u; }   /* 0 b, 1 g, 2 r, 3 a */
HUDFMT_FN inline void hudfmt_put16(unsigned char *p, unsigned int v) { p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8); }
HUDFMT_FN inline unsigned int hudfmt_get16(const unsigned char *p) { return p[0] | ((unsigned int)p[1] << 8); }
HUDFMT_FN inline unsigned int hudfmt_q(unsigned int v, unsigned int bits)
{
	unsigned int max = (1u << bits) - 1;

	return (v * max + 127) / 255;
}
HUDFMT_FN inline unsigned int hudfmt_x(unsigned int v, unsigned int bits)
{
	unsigned int max = (1u << bits) - 1;

	return (v * 255 + max / 2) / max;
}

/* the 4x4 block at (bx, by), edge texels repeated */
HUDFMT_FN void hudfmt_block(const uint32_t *argb, unsigned int width, unsigned int height, unsigned int bx, unsigned int by,
	uint32_t texels[16])
{
	unsigned int x, y;

	for (y = 0; y < 4; y++)
		for (x = 0; x < 4; x++)
		{
			unsigned int sx = bx * 4 + x, sy = by * 4 + y;

			if (sx >= width) sx = width - 1;
			if (sy >= height) sy = height - 1;
			texels[y * 4 + x] = argb[sy * width + sx];
		}
}

/* ---- one interpolated channel (DXT5's alpha, DXT5A, DXN): 8 bytes ---- */
HUDFMT_FN void hudfmt_bc4_palette(unsigned int a0, unsigned int a1, unsigned int p[8])
{
	unsigned int i;

	p[0] = a0; p[1] = a1;
	if (a0 > a1)
		for (i = 1; i < 7; i++)
			p[i + 1] = ((7 - i) * a0 + i * a1 + 3) / 7;
	else
	{
		for (i = 1; i < 5; i++)
			p[i + 1] = ((5 - i) * a0 + i * a1 + 2) / 5;
		p[6] = 0; p[7] = 255;
	}
}

HUDFMT_FN unsigned long hudfmt_bc4_try(const unsigned char v[16], unsigned int a0, unsigned int a1, unsigned char index[16])
{
	unsigned int p[8], i, k;
	unsigned long error = 0;

	hudfmt_bc4_palette(a0, a1, p);
	for (i = 0; i < 16; i++)
	{
		unsigned int best = 0, best_d = ~0u;

		for (k = 0; k < 8; k++)
		{
			unsigned int d = v[i] > p[k] ? v[i] - p[k] : p[k] - v[i];

			if (d < best_d)
			{
				best_d = d;
				best = k;
			}
		}
		index[i] = (unsigned char)best;
		error += (unsigned long)best_d * best_d;
	}
	return error;
}

HUDFMT_FN void hudfmt_bc4_encode(const unsigned char v[16], unsigned char out[8])
{
	unsigned int lo = 255, hi = 0, lo6 = 255, hi6 = 0, i;
	unsigned char index[16], index6[16];
	unsigned long error, error6;
	uint64_t bits = 0;

	for (i = 0; i < 16; i++)
	{
		if (v[i] < lo) lo = v[i];
		if (v[i] > hi) hi = v[i];
		if (v[i] != 0 && v[i] != 255)
		{
			if (v[i] < lo6) lo6 = v[i];
			if (v[i] > hi6) hi6 = v[i];
		}
	}
	if (lo6 > hi6)
		lo6 = hi6 = lo;
	/* eight values from hi to lo (a0 > a1), or six from lo6 to hi6 with 0 and 255 exact (a0 <= a1) */
	if (hi == lo)
	{
		out[0] = out[1] = (unsigned char)hi;
		memset(out + 2, 0, 6);
		return;
	}
	error = hudfmt_bc4_try(v, hi, lo, index);
	error6 = hudfmt_bc4_try(v, lo6, hi6, index6);
	if (error6 < error)
	{
		out[0] = (unsigned char)lo6;
		out[1] = (unsigned char)hi6;
		memcpy(index, index6, 16);
	}
	else
	{
		out[0] = (unsigned char)hi;
		out[1] = (unsigned char)lo;
	}
	for (i = 0; i < 16; i++)
		bits |= (uint64_t)index[i] << (3 * i);
	for (i = 0; i < 6; i++)
		out[2 + i] = (unsigned char)(bits >> (8 * i));
}

HUDFMT_FN void hudfmt_bc4_decode(const unsigned char in[8], unsigned char v[16])
{
	unsigned int p[8], i;
	uint64_t bits = 0;

	hudfmt_bc4_palette(in[0], in[1], p);
	for (i = 0; i < 6; i++)
		bits |= (uint64_t)in[2 + i] << (8 * i);
	for (i = 0; i < 16; i++)
		v[i] = (unsigned char)p[(bits >> (3 * i)) & 7];
}

/* ---- DXT colour block (DXT1, DXT3, DXT5): 8 bytes ---- */
HUDFMT_FN unsigned int hudfmt_565(unsigned int r, unsigned int g, unsigned int b)
{
	return (hudfmt_q(r, 5) << 11) | (hudfmt_q(g, 6) << 5) | hudfmt_q(b, 5);
}

HUDFMT_FN void hudfmt_565_rgb(unsigned int c, unsigned int rgb[3])
{
	rgb[0] = hudfmt_x(c >> 11, 5);
	rgb[1] = hudfmt_x((c >> 5) & 63, 6);
	rgb[2] = hudfmt_x(c & 31, 5);
}

HUDFMT_FN void hudfmt_colour_palette(unsigned int c0, unsigned int c1, int four, unsigned int p[4][3])
{
	unsigned int k;

	hudfmt_565_rgb(c0, p[0]);
	hudfmt_565_rgb(c1, p[1]);
	for (k = 0; k < 3; k++)
		if (four)
		{
			p[2][k] = (2 * p[0][k] + p[1][k] + 1) / 3;
			p[3][k] = (p[0][k] + 2 * p[1][k] + 1) / 3;
		}
		else
		{
			p[2][k] = (p[0][k] + p[1][k]) / 2;
			p[3][k] = 0;
		}
}

/* transparent[i]: texel i is left out (DXT1's 1-bit alpha); force_four: always the four-colour mode */
HUDFMT_FN void hudfmt_colour_encode(const uint32_t texels[16], const unsigned char transparent[16], int force_four,
	unsigned char out[8])
{
	unsigned int lo[3] = { 255, 255, 255 }, hi[3] = { 0, 0, 0 }, i, k, any_transparent = 0, used = 0;
	unsigned int c0, c1, p[4][3], bits = 0, pass;
	int four;

	for (i = 0; i < 16; i++)
	{
		if (transparent && transparent[i])
		{
			any_transparent = 1;
			continue;
		}
		used++;
		for (k = 0; k < 3; k++)
		{
			unsigned int v = hudfmt_ch(texels[i], 2 - (int)k);

			if (v < lo[k]) lo[k] = v;
			if (v > hi[k]) hi[k] = v;
		}
	}
	if (!used)
	{
		/* all left out: three-colour mode, every index 3 */
		hudfmt_put16(out, 0);
		hudfmt_put16(out + 2, 0);
		out[4] = out[5] = out[6] = out[7] = 0xFF;
		return;
	}
	four = force_four || !any_transparent;
	/* the box's diagonal, turned to follow the colours' slope (range fit), then two least-squares passes */
	{
		long cov[3] = { 0, 0, 0 };
		unsigned int mean[3] = { 0, 0, 0 };

		for (i = 0; i < 16; i++)
			if (!(transparent && transparent[i]))
				for (k = 0; k < 3; k++)
					mean[k] += hudfmt_ch(texels[i], 2 - (int)k);
		for (k = 0; k < 3; k++)
			mean[k] /= used;
		for (i = 0; i < 16; i++)
			if (!(transparent && transparent[i]))
			{
				int d0 = (int)hudfmt_ch(texels[i], 2) - (int)mean[0];

				cov[1] += d0 * ((int)hudfmt_ch(texels[i], 1) - (int)mean[1]);
				cov[2] += d0 * ((int)hudfmt_ch(texels[i], 0) - (int)mean[2]);
			}
		for (k = 1; k < 3; k++)
			if (cov[k] < 0)
			{
				unsigned int t = lo[k];

				lo[k] = hi[k];
				hi[k] = t;
			}
	}
	{
		float e0[3], e1[3];

		for (k = 0; k < 3; k++)
		{
			e0[k] = (float)hi[k];
			e1[k] = (float)lo[k];
		}
		for (pass = 0; pass < 3; pass++)
		{
			float axis[3], length = 0.0f, a = 0, b = 0, c = 0, r0[3] = { 0, 0, 0 }, r1[3] = { 0, 0, 0 }, det;
			unsigned int steps = four ? 3 : 2;

			for (k = 0; k < 3; k++)
			{
				axis[k] = e1[k] - e0[k];
				length += axis[k] * axis[k];
			}
			if (length < 1.0f)
				break;
			for (i = 0; i < 16; i++)
			{
				float t = 0.0f, w;

				if (transparent && transparent[i])
					continue;
				for (k = 0; k < 3; k++)
					t += ((float)hudfmt_ch(texels[i], 2 - (int)k) - e0[k]) * axis[k];
				t /= length;
				if (t < 0.0f) t = 0.0f;
				if (t > 1.0f) t = 1.0f;
				t = (float)(int)(t * (float)steps + 0.5f) / (float)steps;
				w = 1.0f - t;
				a += w * w; b += w * t; c += t * t;
				for (k = 0; k < 3; k++)
				{
					r0[k] += w * (float)hudfmt_ch(texels[i], 2 - (int)k);
					r1[k] += t * (float)hudfmt_ch(texels[i], 2 - (int)k);
				}
			}
			det = a * c - b * b;
			if (det < 1e-3f && det > -1e-3f)
				break;
			for (k = 0; k < 3; k++)
			{
				float n0 = (r0[k] * c - r1[k] * b) / det, n1 = (r1[k] * a - r0[k] * b) / det;

				e0[k] = n0 < 0 ? 0 : n0 > 255 ? 255 : n0;
				e1[k] = n1 < 0 ? 0 : n1 > 255 ? 255 : n1;
			}
		}
		c0 = hudfmt_565((unsigned int)(e0[0] + 0.5f), (unsigned int)(e0[1] + 0.5f), (unsigned int)(e0[2] + 0.5f));
		c1 = hudfmt_565((unsigned int)(e1[0] + 0.5f), (unsigned int)(e1[1] + 0.5f), (unsigned int)(e1[2] + 0.5f));
	}
	if (four)
	{
		if (c0 < c1)
		{
			unsigned int t = c0;

			c0 = c1;
			c1 = t;
		}
		if (c0 == c1)
		{
			/* one colour: c0 > c1 needs a difference, index 0 everywhere */
			if (c1 > 0) c1--; else c0++;
		}
	}
	else if (c0 > c1)
	{
		unsigned int t = c0;

		c0 = c1;
		c1 = t;
	}
	hudfmt_colour_palette(c0, c1, four, p);
	for (i = 0; i < 16; i++)
	{
		unsigned int best = 0, best_d = ~0u;

		if (transparent && transparent[i])
			best = 3;
		else
			for (k = 0; k < (four ? 4u : 3u); k++)
			{
				int dr = (int)hudfmt_ch(texels[i], 2) - (int)p[k][0], dg = (int)hudfmt_ch(texels[i], 1) - (int)p[k][1];
				int db = (int)hudfmt_ch(texels[i], 0) - (int)p[k][2];
				unsigned int d = (unsigned int)(dr * dr + dg * dg + db * db);

				if (d < best_d)
				{
					best_d = d;
					best = k;
				}
			}
		bits |= best << (2 * i);
	}
	hudfmt_put16(out, c0);
	hudfmt_put16(out + 2, c1);
	hudfmt_put16(out + 4, bits & 0xFFFF);
	hudfmt_put16(out + 6, bits >> 16);
}

/* rgb of the 16 texels; transparent[i] set where DXT1's three-colour mode left it out */
HUDFMT_FN void hudfmt_colour_decode(const unsigned char in[8], int force_four, unsigned int rgb[16][3], unsigned char transparent[16])
{
	unsigned int c0 = hudfmt_get16(in), c1 = hudfmt_get16(in + 2), p[4][3], i, k;
	unsigned int bits = hudfmt_get16(in + 4) | (hudfmt_get16(in + 6) << 16);
	int four = force_four || c0 > c1;

	hudfmt_colour_palette(c0, c1, four, p);
	for (i = 0; i < 16; i++)
	{
		unsigned int index = (bits >> (2 * i)) & 3;

		for (k = 0; k < 3; k++)
			rgb[i][k] = p[index][k];
		transparent[i] = (unsigned char)(!four && index == 3);
	}
}

/* ---- CTX1: two channels, two 8.8 end points and 2-bit indices: 8 bytes (layout as Xenia reads it:
   x0, y0, x1, y1, then 32 bits of indices, texel 0 lowest; the bench checks it) ---- */
HUDFMT_FN void hudfmt_ctx1_encode(const unsigned char x[16], const unsigned char y[16], unsigned char out[8])
{
	unsigned int i, k, best_i = 0, best_j = 0, bits = 0;
	unsigned long best = ~0ul;
	unsigned int xlo = 255, xhi = 0, ylo = 255, yhi = 0;
	unsigned int cand[4][2];

	for (i = 0; i < 16; i++)
	{
		if (x[i] < xlo) xlo = x[i];
		if (x[i] > xhi) xhi = x[i];
		if (y[i] < ylo) ylo = y[i];
		if (y[i] > yhi) yhi = y[i];
	}
	/* the two diagonals of the box, each way round */
	cand[0][0] = xlo; cand[0][1] = ylo; cand[1][0] = xhi; cand[1][1] = yhi;
	cand[2][0] = xlo; cand[2][1] = yhi; cand[3][0] = xhi; cand[3][1] = ylo;
	for (k = 0; k < 2; k++)
	{
		unsigned int a = k * 2, b = k * 2 + 1, p[4][2], j;
		unsigned long error = 0;

		for (j = 0; j < 2; j++)
		{
			p[0][j] = cand[a][j]; p[1][j] = cand[b][j];
			p[2][j] = (2 * cand[a][j] + cand[b][j] + 1) / 3; p[3][j] = (cand[a][j] + 2 * cand[b][j] + 1) / 3;
		}
		for (i = 0; i < 16; i++)
		{
			unsigned long d_best = ~0ul;

			for (j = 0; j < 4; j++)
			{
				long dx = (long)x[i] - (long)p[j][0], dy = (long)y[i] - (long)p[j][1];
				unsigned long d = (unsigned long)(dx * dx + dy * dy);

				if (d < d_best) d_best = d;
			}
			error += d_best;
		}
		if (error < best)
		{
			best = error;
			best_i = a;
			best_j = b;
		}
	}
	{
		unsigned int p[4][2], j;

		for (j = 0; j < 2; j++)
		{
			p[0][j] = cand[best_i][j]; p[1][j] = cand[best_j][j];
			p[2][j] = (2 * cand[best_i][j] + cand[best_j][j] + 1) / 3; p[3][j] = (cand[best_i][j] + 2 * cand[best_j][j] + 1) / 3;
		}
		for (i = 0; i < 16; i++)
		{
			unsigned long d_best = ~0ul;
			unsigned int pick = 0;

			for (j = 0; j < 4; j++)
			{
				long dx = (long)x[i] - (long)p[j][0], dy = (long)y[i] - (long)p[j][1];
				unsigned long d = (unsigned long)(dx * dx + dy * dy);

				if (d < d_best)
				{
					d_best = d;
					pick = j;
				}
			}
			bits |= pick << (2 * i);
		}
	}
	out[0] = (unsigned char)cand[best_i][0]; out[1] = (unsigned char)cand[best_i][1];
	out[2] = (unsigned char)cand[best_j][0]; out[3] = (unsigned char)cand[best_j][1];
	out[4] = (unsigned char)bits; out[5] = (unsigned char)(bits >> 8); out[6] = (unsigned char)(bits >> 16); out[7] = (unsigned char)(bits >> 24);
}

HUDFMT_FN void hudfmt_ctx1_decode(const unsigned char in[8], unsigned char x[16], unsigned char y[16])
{
	unsigned int p[4][2], i, j, bits = in[4] | (in[5] << 8) | (in[6] << 16) | ((unsigned int)in[7] << 24);

	for (j = 0; j < 2; j++)
	{
		p[0][j] = in[j]; p[1][j] = in[2 + j];
		p[2][j] = (2 * p[0][j] + p[1][j] + 1) / 3; p[3][j] = (p[0][j] + 2 * p[1][j] + 1) / 3;
	}
	for (i = 0; i < 16; i++)
	{
		x[i] = (unsigned char)p[(bits >> (2 * i)) & 3][0];
		y[i] = (unsigned char)p[(bits >> (2 * i)) & 3][1];
	}
}

/* ---- the whole level ---- */

/* the value a single-channel format keeps from a texel: alpha (equal to red, green and blue in the grey sheets) */
HUDFMT_FN inline unsigned int hudfmt_one(uint32_t word) { return word >> 24; }
/* grey for the two-channel formats: green (red, green and blue are equal in the sheets they are used for,
   class LA; a mean of the three, divided by 3 in a loop, crashed libxenon's GCC 16.2 vectorizer) */
HUDFMT_FN inline unsigned int hudfmt_grey(uint32_t word) { return hudfmt_ch(word, 1); }

/* encodes one level; returns its bytes (hudfmt_level_bytes) */
HUDFMT_FN unsigned long hudfmt_encode(unsigned int format, const uint32_t *argb, unsigned int width, unsigned int height,
	unsigned char *out)
{
	unsigned long at = 0;
	unsigned int x, y, i;

	if (hudfmt_block_texels[format] == 1)
	{
		for (y = 0; y < height; y++)
			for (x = 0; x < width; x++)
			{
				uint32_t w = argb[y * width + x];
				unsigned int a = w >> 24, r = hudfmt_ch(w, 2), g = hudfmt_ch(w, 1), b = hudfmt_ch(w, 0);

				switch (format)
				{
				case HUDFMT_ARGB8888: out[at++] = (unsigned char)b; out[at++] = (unsigned char)g; out[at++] = (unsigned char)r; out[at++] = (unsigned char)a; break;
				case HUDFMT_ARGB4444: hudfmt_put16(out + at, (hudfmt_q(a, 4) << 12) | (hudfmt_q(r, 4) << 8) | (hudfmt_q(g, 4) << 4) | hudfmt_q(b, 4)); at += 2; break;
				case HUDFMT_ARGB1555: hudfmt_put16(out + at, ((a >= 128) << 15) | (hudfmt_q(r, 5) << 10) | (hudfmt_q(g, 5) << 5) | hudfmt_q(b, 5)); at += 2; break;
				case HUDFMT_RGB565: hudfmt_put16(out + at, hudfmt_565(r, g, b)); at += 2; break;
				case HUDFMT_L8: out[at++] = (unsigned char)a; break;
				case HUDFMT_L8A8: out[at++] = (unsigned char)hudfmt_grey(w); out[at++] = (unsigned char)a; break;
				}
			}
		return at;
	}
	for (y = 0; y < (height + 3) / 4; y++)
		for (x = 0; x < (width + 3) / 4; x++)
		{
			uint32_t texels[16];
			unsigned char one[16], two[16], transparent[16];
			unsigned char *block = out + at;

			hudfmt_block(argb, width, height, x, y, texels);
			for (i = 0; i < 16; i++)
			{
				one[i] = (unsigned char)hudfmt_one(texels[i]);
				two[i] = (unsigned char)hudfmt_grey(texels[i]);
				transparent[i] = (unsigned char)(one[i] < 128);
			}
			switch (format)
			{
			case HUDFMT_DXT1:
				hudfmt_colour_encode(texels, transparent, 0, block);
				break;
			case HUDFMT_DXT3:
				for (i = 0; i < 8; i++)
					block[i] = (unsigned char)(hudfmt_q(one[i * 2], 4) | (hudfmt_q(one[i * 2 + 1], 4) << 4));
				hudfmt_colour_encode(texels, NULL, 1, block + 8);
				break;
			case HUDFMT_DXT5:
				hudfmt_bc4_encode(one, block);
				hudfmt_colour_encode(texels, NULL, 1, block + 8);
				break;
			case HUDFMT_DXT5A:
				hudfmt_bc4_encode(one, block);
				break;
			case HUDFMT_DXT3A:
				for (i = 0; i < 8; i++)
					block[i] = (unsigned char)(hudfmt_q(one[i * 2], 4) | (hudfmt_q(one[i * 2 + 1], 4) << 4));
				break;
			case HUDFMT_DXT3A_1111:
				/* one mask (alpha at least half) in all four bits of each texel's nibble */
				for (i = 0; i < 8; i++)
					block[i] = (unsigned char)((one[i * 2] >= 128 ? 0x0F : 0) | (one[i * 2 + 1] >= 128 ? 0xF0 : 0));
				break;
			case HUDFMT_DXN:
				hudfmt_bc4_encode(two, block);
				hudfmt_bc4_encode(one, block + 8);
				break;
			case HUDFMT_CTX1:
				hudfmt_ctx1_encode(two, one, block);
				break;
			}
			at += hudfmt_block_bytes[format];
		}
	return at;
}

/* what the GPU should read back, as 0xAARRGGBB: single-channel formats' value in all four; two-channel
   formats' grey in red, green and blue, the second in alpha */
HUDFMT_FN void hudfmt_decode(unsigned int format, const unsigned char *in, unsigned int width, unsigned int height, uint32_t *argb)
{
	unsigned long at = 0;
	unsigned int x, y, i;

	if (hudfmt_block_texels[format] == 1)
	{
		for (y = 0; y < height; y++)
			for (x = 0; x < width; x++)
			{
				unsigned int a = 255, r = 0, g = 0, b = 0, v;

				switch (format)
				{
				case HUDFMT_ARGB8888: b = in[at]; g = in[at + 1]; r = in[at + 2]; a = in[at + 3]; at += 4; break;
				case HUDFMT_ARGB4444: v = hudfmt_get16(in + at); at += 2;
					a = hudfmt_x(v >> 12, 4); r = hudfmt_x((v >> 8) & 15, 4); g = hudfmt_x((v >> 4) & 15, 4); b = hudfmt_x(v & 15, 4); break;
				case HUDFMT_ARGB1555: v = hudfmt_get16(in + at); at += 2;
					a = (v >> 15) ? 255 : 0; r = hudfmt_x((v >> 10) & 31, 5); g = hudfmt_x((v >> 5) & 31, 5); b = hudfmt_x(v & 31, 5); break;
				case HUDFMT_RGB565: { unsigned int rgb[3]; hudfmt_565_rgb(hudfmt_get16(in + at), rgb); at += 2; r = rgb[0]; g = rgb[1]; b = rgb[2]; } break;
				case HUDFMT_L8: a = r = g = b = in[at++]; break;
				case HUDFMT_L8A8: r = g = b = in[at]; a = in[at + 1]; at += 2; break;
				}
				argb[y * width + x] = ((uint32_t)a << 24) | (r << 16) | (g << 8) | b;
			}
		return;
	}
	for (y = 0; y < (height + 3) / 4; y++)
		for (x = 0; x < (width + 3) / 4; x++)
		{
			const unsigned char *block = in + at;
			unsigned int rgb[16][3];
			unsigned char one[16], two[16], transparent[16];
			uint32_t texels[16];
			unsigned int tx, ty;

			memset(transparent, 0, sizeof(transparent));
			switch (format)
			{
			case HUDFMT_DXT1:
				hudfmt_colour_decode(block, 0, rgb, transparent);
				for (i = 0; i < 16; i++)
					texels[i] = (transparent[i] ? 0u : 0xFF000000u) | (transparent[i] ? 0u : (rgb[i][0] << 16) | (rgb[i][1] << 8) | rgb[i][2]);
				break;
			case HUDFMT_DXT3:
				hudfmt_colour_decode(block + 8, 1, rgb, transparent);
				for (i = 0; i < 16; i++)
					texels[i] = ((uint32_t)hudfmt_x((block[i / 2] >> ((i & 1) * 4)) & 15, 4) << 24) | (rgb[i][0] << 16) | (rgb[i][1] << 8) | rgb[i][2];
				break;
			case HUDFMT_DXT5:
				hudfmt_bc4_decode(block, one);
				hudfmt_colour_decode(block + 8, 1, rgb, transparent);
				for (i = 0; i < 16; i++)
					texels[i] = ((uint32_t)one[i] << 24) | (rgb[i][0] << 16) | (rgb[i][1] << 8) | rgb[i][2];
				break;
			case HUDFMT_DXT5A:
				hudfmt_bc4_decode(block, one);
				for (i = 0; i < 16; i++)
					texels[i] = one[i] * 0x01010101u;
				break;
			case HUDFMT_DXT3A:
				for (i = 0; i < 16; i++)
					texels[i] = hudfmt_x((block[i / 2] >> ((i & 1) * 4)) & 15, 4) * 0x01010101u;
				break;
			case HUDFMT_DXT3A_1111:
				for (i = 0; i < 16; i++)
					texels[i] = ((block[i / 2] >> ((i & 1) * 4)) & 1) ? 0xFFFFFFFFu : 0u;
				break;
			case HUDFMT_DXN:
				hudfmt_bc4_decode(block, two);
				hudfmt_bc4_decode(block + 8, one);
				for (i = 0; i < 16; i++)
					texels[i] = ((uint32_t)one[i] << 24) | two[i] * 0x010101u;
				break;
			case HUDFMT_CTX1:
				hudfmt_ctx1_decode(block, two, one);
				for (i = 0; i < 16; i++)
					texels[i] = ((uint32_t)one[i] << 24) | two[i] * 0x010101u;
				break;
			}
			for (ty = 0; ty < 4; ty++)
				for (tx = 0; tx < 4; tx++)
					if (x * 4 + tx < width && y * 4 + ty < height)
						argb[(y * 4 + ty) * width + x * 4 + tx] = texels[ty * 4 + tx];
			at += hudfmt_block_bytes[format];
		}
}

#endif

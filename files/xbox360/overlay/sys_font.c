/* sys_font: see sys_font.h. */
#include <string.h>
#include "sys_draw.h"
#include "sys_font.h"
#include "xbox360/overlay/made/sys_font_data.h"

#define LETTERS ((int)(sizeof(sys_font_letters) / sizeof(sys_font_letters[0])))

const struct sys_font *sys_font(void)
{
	static const struct sys_font font = { SYS_FONT_EM, SYS_FONT_SPREAD, SYS_FONT_CAPITAL, SYS_FONT_DISC_RADIUS,
		SYS_FONT_DISC_X, SYS_FONT_DISC_Y, SYS_FONT_SHEET_WIDTH, SYS_FONT_SHEET_HEIGHT };

	return &font;
}

const struct sys_letter *sys_font_letter(unsigned int code)
{
	int index;

	/* (the sheet's letters are in order from the space) */
	if (code >= 32 && code < 127)
		return &sys_font_letters[code - 32];
	for (index = 127 - 32; index < LETTERS; index++)
		if (sys_font_letters[index].code == code)
			return &sys_font_letters[index];
	return &sys_font_letters['?' - 32];
}

/* runs of zeros are a 0 and the run's length (tools/make_font.py, packed) */
void sys_font_unpack(unsigned char *pixels)
{
	const unsigned char *from = sys_font_packed, *end = sys_font_packed + SYS_FONT_PACKED_BYTES;
	unsigned char *to = pixels, *last = pixels + SYS_FONT_SHEET_WIDTH * SYS_FONT_SHEET_HEIGHT;

	while (from < end && to < last)
	{
		if (*from)
			*to++ = *from++;
		else
		{
			int run = from + 1 < end ? from[1] : 1;

			while (run-- && to < last)
				*to++ = 0;
			from += 2;
		}
	}
	while (to < last)
		*to++ = 0;
}

/* the next letter's code; moves the text on. A byte that is not UTF-8 gives a code the font lacks. */
static unsigned int next_code(const char **text)
{
	const unsigned char *c = (const unsigned char *)*text;
	unsigned int code = c[0];
	int more = code < 0x80 ? 0 : code >= 0xC0 && code < 0xE0 ? 1 : code >= 0xE0 && code < 0xF0 ? 2 : -1, index;

	if (more < 0)
	{
		*text += 1;
		return 0xFFFD;
	}
	if (more)
		code &= more == 1 ? 0x1Fu : 0x0Fu;
	for (index = 1; index <= more; index++)
	{
		if ((c[index] & 0xC0) != 0x80)
		{
			*text += index;
			return 0xFFFD;
		}
		code = code << 6 | (c[index] & 0x3Fu);
	}
	*text += 1 + more;
	return code;
}

float sys_text_width(const char *line, float size, float spacing)
{
	float width = 0.0f;

	while (*line)
		width += sys_font_letter(next_code(&line))->advance * size / (float)SYS_FONT_EM + spacing;
	return width;
}

void sys_text_shaded(struct sys_list *list, const char *line, float left, float base, float size, float spacing,
	float top, struct sys_rgba upper, float bottom, struct sys_rgba lower)
{
	float scale = size / (float)SYS_FONT_EM;

	while (*line)
	{
		const struct sys_letter *letter = sys_font_letter(next_code(&line));

		if (letter->width)
		{
			float x0 = left + (float)letter->left * scale, y0 = base + (float)letter->top * scale;
			float x1 = x0 + (float)letter->width * scale, y1 = y0 + (float)letter->height * scale;
			float x[4] = { x0, x1, x1, x0 }, y[4] = { y0, y0, y1, y1 };
			float t0 = bottom > top ? (y0 - top) / (bottom - top) : 0.0f, t1 = bottom > top ? (y1 - top) / (bottom - top) : 0.0f;

			sys_sheet_piece(list, x, y, (float)letter->x, (float)letter->y, (float)(letter->x + letter->width),
				(float)(letter->y + letter->height), scale, sys_mix(upper, lower, t0), sys_mix(upper, lower, t1));
		}
		left += letter->advance * scale + spacing;
	}
}

void sys_text(struct sys_list *list, const char *line, float left, float base, float size, float spacing,
	struct sys_rgba colour)
{
	sys_text_shaded(list, line, left, base, size, spacing, 0.0f, colour, 0.0f, colour);
}

void sys_text_turned(struct sys_list *list, const char *line, float x, float y, float size, struct sys_rgba colour)
{
	float scale = size / (float)SYS_FONT_EM, length = sys_text_width(line, size, 0.0f);
	/* along the line goes down the screen; "up" for the letters is to the right. The line's middle (half a capital
	   above its base) is at (x, y) */
	float along = y - length * 0.5f, base_x = x - (float)SYS_FONT_CAPITAL * scale * 0.5f;

	while (*line)
	{
		const struct sys_letter *letter = sys_font_letter(next_code(&line));

		if (letter->width)
		{
			/* the letter's own corners (a from the pen along the line, b from the base, up negative) */
			float a0 = (float)letter->left * scale, a1 = a0 + (float)letter->width * scale;
			float b0 = (float)letter->top * scale, b1 = b0 + (float)letter->height * scale;
			/* turned: screen x = base_x - b, screen y = along + a */
			float cx[4] = { base_x - b0, base_x - b0, base_x - b1, base_x - b1 };
			float cy[4] = { along + a0, along + a1, along + a1, along + a0 };

			sys_sheet_piece(list, cx, cy, (float)letter->x, (float)letter->y, (float)(letter->x + letter->width),
				(float)(letter->y + letter->height), scale, colour, colour);
		}
		along += letter->advance * scale;
	}
}

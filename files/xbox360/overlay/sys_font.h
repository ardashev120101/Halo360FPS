/* sys_font: the system layer's letters and its sheet of distances (made by tools/make_font.py), and lines of text
   drawn with them. Plain C. Text is UTF-8. */
#ifndef SYS_FONT_H
#define SYS_FONT_H

struct sys_list;
struct sys_rgba;

struct sys_letter
{
	unsigned int code;
	int x, y, width, height;   /* on the sheet */
	int left, top;             /* the cell's corner from the pen, on the line the letter stands on */
	float advance;
};

struct sys_font
{
	int em, spread, capital, disc_radius, disc_x, disc_y, sheet_width, sheet_height;
};

const struct sys_font *sys_font(void);
const struct sys_letter *sys_font_letter(unsigned int code);
/* the sheet, a byte a pixel, sheet_width * sheet_height of them */
void sys_font_unpack(unsigned char *pixels);

/* how wide the line is at this size (units); spacing: units added after every letter */
float sys_text_width(const char *line, float size, float spacing);
/* the line from left, standing on base, one colour */
void sys_text(struct sys_list *list, const char *line, float left, float base, float size, float spacing,
	struct sys_rgba colour);
/* the same, the colour going from upper at top to lower at bottom (units on the screen) */
void sys_text_shaded(struct sys_list *list, const char *line, float left, float base, float size, float spacing,
	float top, struct sys_rgba upper, float bottom, struct sys_rgba lower);
/* the line turned a quarter clockwise (read from top to bottom), its middle at (x, y) */
void sys_text_turned(struct sys_list *list, const char *line, float x, float y, float size, struct sys_rgba colour);

#endif

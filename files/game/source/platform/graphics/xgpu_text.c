/*
XGPU_TEXT.C

A growable string for the shader translators.
*/

#include "xgpu.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

/* Halo 360 FPS (2026-12-21): the pieces of a shader's text are put together here, not by the C library's printf. A shader's
first use cost the console's picture about 0.3 ms, four fifths of it its text: some 200 pieces, each through a whole vsnprintf.
The pieces use %s, %c, %d, %lu and %%, without widths; a format with anything else goes to the C library, as before. The same
characters.

As vsnprintf: at most size - 1 characters and a zero; what the whole needs is returned. -1: the format has something else */
static int text_quick(char *out, unsigned long size, const char *format, va_list arguments)
{
	unsigned long at = 0;
	char c;

	for (; (c = *format++) != 0; )
	{
		char digits[24];
		const char *piece;
		unsigned long value;
		int count = 0, negative = 0;

		if (c != '%')
		{
			if (at + 1 < size)
				out[at] = c;
			at++;
			continue;
		}
		switch (*format++)
		{
		case 's':
			for (piece = va_arg(arguments, const char *); (c = *piece) != 0; piece++, at++)
				if (at + 1 < size)
					out[at] = c;
			continue;
		case 'c':
			c = (char)va_arg(arguments, int);
			if (at + 1 < size)
				out[at] = c;
			at++;
			continue;
		case '%':
			if (at + 1 < size)
				out[at] = '%';
			at++;
			continue;
		case 'd':
		{
			int number = va_arg(arguments, int);

			negative = number < 0;
			value = negative ? 0UL - (unsigned long)(long)number : (unsigned long)number;
			break;
		}
		case 'l':
			if (*format++ != 'u')
				return -1;
			value = va_arg(arguments, unsigned long);
			break;
		default:
			return -1;
		}
		do
			digits[count++] = (char)('0' + value % 10);
		while ((value /= 10) != 0);
		if (negative)
			digits[count++] = '-';
		while (count)
		{
			c = digits[--count];
			if (at + 1 < size)
				out[at] = c;
			at++;
		}
	}
	if (size)
		out[at < size ? at : size - 1] = 0;
	return (int)at;
}

int xgpu_text_print(char *out, unsigned long size, const char *format, ...)
{
	va_list arguments;
	int needed;

	va_start(arguments, format);
	needed = text_quick(out, size, format, arguments);
	va_end(arguments);
	if (needed < 0)
	{
		va_start(arguments, format);
		needed = vsnprintf(out, size, format, arguments);
		va_end(arguments);
	}
	return needed;
}

/* (most shaders' texts are 3 to 12 KB: the first room, so that few are moved as they grow) */
#define FIRST_ROOM 8192

void xgpu_text_append(struct xgpu_text *text, const char *format, ...)
{
	va_list arguments;
	int needed;

	for (;;)
	{
		char *to = text->buffer ? text->buffer + text->length : NULL;
		unsigned long room = text->buffer ? text->capacity - text->length : 0;

		va_start(arguments, format);
		needed = text_quick(to, room, format, arguments);
		va_end(arguments);
		if (needed < 0)
		{
			va_start(arguments, format);
			needed = vsnprintf(to, room, format, arguments);
			va_end(arguments);
		}
		if (text->buffer && text->length + (unsigned long)needed < text->capacity)
		{
			text->length += (unsigned long)needed;
			return;
		}
		{
			unsigned long capacity = (text->capacity + (unsigned long)needed + 1) * 2;
			char *buffer;

			if (capacity < FIRST_ROOM)
				capacity = FIRST_ROOM;
			buffer = realloc(text->buffer, capacity);

			/* (out of memory: the text stays as it is, short) */
			if (!buffer)
				return;
			text->buffer = buffer;
			text->capacity = capacity;
		}
	}
}

/* Halo 360 FPS (2026-12-05): a byte's value over 255, as the processor's division gives it, in a table.

A colour's four bytes were each made into a float by a division (color_to_vec4: 19 colours, 76
divisions, for every draw on the console; the vertex colours and bytes the same, for every vertex).
The division is exact to the nearest float, and so is the compiler's when it works out a constant
one, so (float)n / 255.0f written here gives the very bits the division gives at run time. (Multiplying by 1/255 instead is not the same: it differs on 126 of the 256.)

The words of the floats are there too (.word): the console's vertex conversion copies them without
loading them as floats (xenon_vertex_convert.h). */
#ifndef D3D8_UNIT_TABLES_H
#define D3D8_UNIT_TABLES_H

union d3d8_unit
{
	float value;
	unsigned int word;
};

/* (the table's entries for 0 to 3, 0 to 15 ... from a function of the index) */
#define D3D8_UNIT_4(f, b) f(b), f((b) + 1), f((b) + 2), f((b) + 3)
#define D3D8_UNIT_16(f, b) D3D8_UNIT_4(f, b), D3D8_UNIT_4(f, (b) + 4), D3D8_UNIT_4(f, (b) + 8), D3D8_UNIT_4(f, (b) + 12)
#define D3D8_UNIT_64(f, b) D3D8_UNIT_16(f, b), D3D8_UNIT_16(f, (b) + 16), D3D8_UNIT_16(f, (b) + 32), D3D8_UNIT_16(f, (b) + 48)
#define D3D8_UNIT_256(f, b) D3D8_UNIT_64(f, b), D3D8_UNIT_64(f, (b) + 64), D3D8_UNIT_64(f, (b) + 128), D3D8_UNIT_64(f, (b) + 192)
#define D3D8_UNIT_1024(f, b) D3D8_UNIT_256(f, b), D3D8_UNIT_256(f, (b) + 256), D3D8_UNIT_256(f, (b) + 512), D3D8_UNIT_256(f, (b) + 768)

#define D3D8_UNIT_BYTE(n) { (float)(n) / 255.0f }
static const union d3d8_unit d3d8_unit_byte[256] = { D3D8_UNIT_256(D3D8_UNIT_BYTE, 0) };

#endif

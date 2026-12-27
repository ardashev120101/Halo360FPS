/* chip_registers.h: the graphics chip's registers that say how it shares its work out (clocks, threads, export room, the memory's referee), read from the chip and said in lines of eight. The two versions start the chip in different ways,
libxenon's and the Xbox's own: what differs here is what one of them lacks. Tests only. */
#ifndef CHIP_REGISTERS_H
#define CHIP_REGISTERS_H
#include <stdint.h>

static const uint16_t chip_register_ranges[][2] = {   /* by the register's number, the first and one past the last; its address is four times that */
	{ 0x0038, 0x0040 }, { 0x0060, 0x00B0 }, { 0x0130, 0x0150 }, { 0x0390, 0x03A0 }, { 0x0A00, 0x0A10 }, { 0x0A28, 0x0A60 }, { 0x0C00, 0x0C48 }, { 0x0C80, 0x0C88 }, { 0x0CC0, 0x0CC8 }, { 0x0D00, 0x0D18 },
	{ 0x0DAE, 0x0DB8 }, { 0x0E00, 0x0E48 }, { 0x0F00, 0x0F04 }, { 0x0F20, 0x0F28 },
};

/* `say`: a line without its end */
static inline void chip_registers_told(volatile const uint32_t *chip, const char *when, void (*say)(const char *line))
{
	unsigned int range, at, i, used;
	char line[160];
	static const char digits[] = "0123456789abcdef";

	(void)when;
	for (range = 0; range < sizeof(chip_register_ranges) / sizeof(chip_register_ranges[0]); range++)
		for (at = chip_register_ranges[range][0]; at < chip_register_ranges[range][1]; at += 8)
		{
			const char *w = "chip registers, ";

			used = 0;
			while (*w) line[used++] = *w++;
			for (w = when; *w && used < 60; ) line[used++] = *w++;
			line[used++] = ':'; line[used++] = ' ';
			for (i = 0; i < 4; i++) line[used++] = digits[at >> (12 - 4 * i) & 15];
			for (i = at; i < at + 8 && i < chip_register_ranges[range][1]; i++)
			{
				const uint32_t value = chip[i];
				int k;

				line[used++] = ' ';
				for (k = 28; k >= 0; k -= 4) line[used++] = digits[value >> k & 15];
			}
			line[used] = 0;
			say(line);
		}
}
#endif

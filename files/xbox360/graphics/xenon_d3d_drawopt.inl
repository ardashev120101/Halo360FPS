/* xenon_d3d_drawopt.inl: Halo 360 FPS drawopt (HALO_XENON_DRAWOPT, game/source/platform/graphics/xenon_drawopt.h), the hooks'
side: the checks of bit 32. Part of xenon_d3d.inl. */

/* bit 32's counts, logged when one first differs and then every 4,096 checked */
static struct
{
	unsigned long rebase_checked, rebase_differ, range_differ;
} xenon_drawopt_counts;

static void xenon_drawopt_log(const char *what, unsigned long checked, unsigned long differ, BOOL now)
{
	if (now || !(checked & 4095))
		platform_log("xenon: drawopt check %s: %lu checked, %lu differ", what, checked, differ);
}

/* bit 1 with 32: the range the game's thread gave against the one found here, and the vector rebase against the
plain one (each draw) */
static void xenon_drawopt_check_rebase(const unsigned short *out, const unsigned short *indices, unsigned long count,
	unsigned long minimum, unsigned long maximum, int known)
{
	unsigned long low, high, index;
	BOOL differ = FALSE;

	xenon_df_index_range_plain(indices, count, &low, &high);
	if (known && (low != minimum || high != maximum))
	{
		xenon_drawopt_counts.range_differ++;
		differ = TRUE;
	}
	for (index = 0; index < count; index++)
	{
		if (out[index] != (unsigned short)(indices[index] - minimum))
		{
			differ = TRUE;
			break;
		}
	}
	xenon_drawopt_counts.rebase_checked++;
	if (differ)
		xenon_drawopt_counts.rebase_differ++;
	xenon_drawopt_log("indices (range from the game's thread, rebase)", xenon_drawopt_counts.rebase_checked,
		xenon_drawopt_counts.rebase_differ + xenon_drawopt_counts.range_differ,
		differ && !((xenon_drawopt_counts.rebase_differ + xenon_drawopt_counts.range_differ) &
			(xenon_drawopt_counts.rebase_differ + xenon_drawopt_counts.range_differ - 1)));
}

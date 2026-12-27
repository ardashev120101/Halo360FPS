/* xgpu_buffers.inl: the frame's vertex and index buffers, the kept vertices, the memory peaks.
   Part of xbox360/graphics/xgpu.c, which #includes it at its end: not compiled on its own. One translation unit,
   so the layer's file-scope variables stay static and GCC addresses them as before;
   they, the types and the #defines are in xgpu.c. */

void *xenon_gpu_vertex_space(struct xenon_gpu_recorder *r, unsigned int bytes, unsigned int *offset)
{
	if (direct_on)
	{
		const uint32_t place = direct_space(r, bytes);

		if (place == FR_NONE)
			return NULL;
		*offset = place;
		return direct.data.base + place;
	}
	gpu_before_frame_write();
	bytes = (bytes + 15) & ~15u;
	if (state > 0 && vertex_used + bytes > VERTEX_BYTES)
	{
		peaks.vertex_full++;
		if (bytes <= VERTEX_BYTES && frame_buffer_wrap(1))
			;
		else
		{
			statistics.dropped_full++;
			return NULL;
		}
	}
	if (state <= 0)
	{
		statistics.dropped_full++;
		return NULL;
	}
	*offset = vertex_used;
	vertex_used += bytes;
	return (char *)vertices->base + *offset;
}

int xenon_gpu_kept_full(void)
{
	return kept_full;
}

/* Empties the room. Every draw noted so far is handed to the GPU and finished first. 0: it was not (the GPU or the hand-off stands still) */
static int kept_empty(void)
{
	int finished = 1;

	if (direct_on)
		finished = direct_drain(direct.recorders[0]);   /* (every frame that reads the room drawn first) */
	else
	{
		job_wait();
		gpu_finish_frame();
		flush_deferred();
		gpu_finish_frame();
	}
	if (kept_used > peaks.kept_bytes)
		peaks.kept_bytes = kept_used;
	kept_used = 0;
	kept_full = 0;
	kept_resets++;
	return finished;
}

/* ... because it is full; the caller forgets where its kept copies were */
void xenon_gpu_kept_reset(void)
{
	if (!xenon_gpu_ready())
		return;
	kept_empty();
	peaks.kept_resets++;
}

/* The level is over and the caller forgets its copies: the room's pieces are given back, once the frames that read them are drawn. Returns their bytes; 0: there were
   none, or the GPU did not come back and may read them still: they stay the room's */
unsigned int xenon_gpu_kept_level_ends(void)
{
	unsigned int index, bytes = 0;

	if (state <= 0)
		return 0;
	for (index = 0; index < KEPT_PIECES_MOST; index++)
		bytes += kept_pieces[index].base ? KEPT_PIECE_BYTES : 0u;
	if (!bytes || !kept_empty())
		return 0;
	for (index = 0; index < KEPT_PIECES_MOST; index++)
	{
		free(kept_pieces[index].base);
		memset(&kept_pieces[index], 0, sizeof(kept_pieces[index]));
	}
	return bytes;
}

/* no copy lies across a multiple of this: the caller joins no two pieces of left room across one */
unsigned int xenon_gpu_kept_border(void)
{
	return KEPT_PIECE_BYTES;
}

/* the piece of the room that this place lies in, asked for if the level has not needed it yet. 0: there is no memory for it. That is not "the room is full": emptying
   it would help nobody, and the draws are converted for their frame until there is some (asked again every ten seconds) */
static int kept_piece_there(unsigned int place)
{
	struct XenosVertexBuffer *const piece = kept_piece(place);
	static uint64_t refused;

	if (piece->base)
		return 1;
	if (refused && tb_diff_msec(mftb(), refused) < 10000)
		return 0;
	piece->base = memalign(4096, KEPT_PIECE_BYTES);
	refused = piece->base ? 0u : mftb();
	printf("xgpu: the kept vertices' room: %s MB %u to %u\n", piece->base ? "takes" : "NO ROOM in memory for", place / KEPT_PIECE_BYTES * (KEPT_PIECE_BYTES >> 20),
		(place / KEPT_PIECE_BYTES + 1u) * (KEPT_PIECE_BYTES >> 20));
	piece->phys_base = chip_address(piece->base);
	piece->space = KEPT_PIECE_BYTES;
	return piece->base != NULL;
}

/* room that stays (until xenon_gpu_kept_reset); NULL when full. The caller
   fills it and calls xenon_gpu_kept_done before drawing from it. */
void *xenon_gpu_kept_space(unsigned int bytes, unsigned int *offset)
{
	/* (room never used before is nothing the GPU reads; once the room has been emptied and is
	   used a second time, the frame before may still be drawn from it) */
	if (direct_on)
		;   /* (xenon_gpu_kept_reset has waited for every frame that read it) */
	else if (kept_resets)
		gpu_finish_frame();
	else
		gpu_before_frame_write();
	bytes = (bytes + 15) & ~15u;
	if (state <= 0)
		return NULL;
	{
		const unsigned int place = kept_place(kept_used, bytes, KEPT_BYTES);

		if (place == KEPT_NO_MORE)
			kept_full = 1;
		if (place == KEPT_NO_MORE || place == KEPT_TOO_LARGE || !kept_piece_there(place))
			return NULL;
		*offset = place;
		kept_used = place + bytes;
		return (char *)kept_piece(place)->base + place % KEPT_PIECE_BYTES;
	}
}

/* room in the kept vertices' buffer that was used before, to be written again: the frame the
   GPU may still be drawing, and every draw noted so far, are finished first */
void *xenon_gpu_kept_again(unsigned int offset)
{
	char *at;

	if (state <= 0 || offset >= KEPT_BYTES || !kept_piece(offset)->base)
		return NULL;
	at = (char *)kept_piece(offset)->base + offset % KEPT_PIECE_BYTES;
	/* (direct draws: the caller takes room again only once no unfinished frame reads it: OpenCE xenon_vertex_spans.h,
	XENON_ROOM_WAIT) */
	if (direct_on)
		return at;
	job_wait();
	gpu_finish_frame();
	flush_deferred();
	gpu_finish_frame();
	return at;
}

void xenon_gpu_kept_done(unsigned int offset, unsigned int bytes)
{
	if (direct_on)
	{
		direct_changed((char *)kept_piece(offset)->base + offset % KEPT_PIECE_BYTES, bytes);
		return;
	}
	job_wait();
	Xe_VB_Lock(xe, kept_piece(offset), (int)(offset % KEPT_PIECE_BYTES), (int)bytes, XE_LOCK_WRITE);
	Xe_VB_Unlock(xe, kept_piece(offset));
}

/* (for a check of the kept copies against the game's vertices: where a kept copy's bytes are) */
const void *xenon_gpu_kept_bytes(unsigned int offset)
{
	return state > 0 && offset < KEPT_BYTES && kept_piece(offset)->base ? (const unsigned char *)kept_piece(offset)->base + offset % KEPT_PIECE_BYTES : NULL;
}

unsigned int xenon_gpu_kept_used(void)
{
	return kept_used;
}

/* (T1, temporary: replaced by the multithreaded game loop) */
/* the room's size (0 before the GPU is started): with the draw calls on another thread the game's
   thread keeps the room's accounts (xbox360/graphics/xenon_d3d.inl, xenon_main_span) */
unsigned int xenon_gpu_kept_capacity(void)
{
	return state > 0 ? KEPT_BYTES : 0;
}

unsigned short *xenon_gpu_index_space(struct xenon_gpu_recorder *r, unsigned int count, unsigned int *first)
{
	if (direct_on)
	{
		const uint32_t place = direct_space(r, count * 2u);

		if (place == FR_NONE)
			return NULL;
		*first = place / 2u;
		return (unsigned short *)(direct.data.base + place);
	}
	gpu_before_frame_write();
	if (state > 0 && index_used + count > INDEX_COUNT)
	{
		peaks.index_full++;
		if (count <= INDEX_COUNT && frame_buffer_wrap(0))
			;
		else
		{
			statistics.dropped_full++;
			return NULL;
		}
	}
	if (state <= 0)
	{
		statistics.dropped_full++;
		return NULL;
	}
	*first = index_used;
	index_used += count;
	return (unsigned short *)indices->base + *first;
}

/* (2026-12-04, memfix) A frame's vertex (vertex 1) or index buffer is full: the draws noted so far go to
   the GPU and are waited for (as a timed batch is, gpu_sync_us), so nothing the GPU still has to read is
   in the buffer, and it is used again from its start. The draw that asked keeps what it already wrote in
   the other buffer: that was handed over with the rest. A stall, but no draw is lost; counted in the
   memory log's "wraps". 0: not done (HALO_XENON_FRAME_WRAP=0): the draw is dropped as before. */
static int frame_buffer_wrap(int vertex)
{
	if (!frame_wrap_on())
		return 0;
	job_wait();
	gpu_finish_frame();
	flush_deferred();
	/* (gpu_sync_us gives up after 5 seconds: said, never silent; the buffer is used again anyway) */
	if (gpu_sync_us() >= 5000000u)
	{
		static unsigned int gave_up;

		if (gave_up++ < 8)
			printf("xgpu: a full frame %s buffer: the GPU did not finish the draws so far within 5 seconds; "
				"the buffer is used again without waiting (%u times)\n", vertex ? "vertex" : "index", gave_up);
	}
	if (vertex)
	{
		if (vertex_used > peaks.vertex_bytes)
			peaks.vertex_bytes = vertex_used;
		vertex_used = vertex_synced = 0;
	}
	else
	{
		if (index_used > peaks.indices)
			peaks.indices = index_used;
		index_used = index_synced = 0;
	}
	peaks.wraps++;
	return 1;
}

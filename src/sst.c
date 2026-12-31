/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: texturas .sst. */
#include "ee/sst.h"
#include "ee/ee.h"

#include <string.h>

#define SST_HEAD_FIRST 33
#define SST_HEAD_NEXT 19

int ee_sst_parse(const void *data, size_t size, ee_sst_info *info)
{
	const unsigned char *p = (const unsigned char *)data;
	size_t pos = 0;
	int first = 1;

	if (!p || !info || size < SST_HEAD_FIRST)
		return -1;

	memset(info, 0, sizeof *info);

	while (pos < size) {
		size_t hsize = first ? SST_HEAD_FIRST : SST_HEAD_NEXT;
		const unsigned char *h;
		uint16_t w, hgt;
		uint8_t bpp;
		size_t fb;

		if (pos + hsize > size)
			return 1;
		h = p + pos;
		if (first) {
			info->flags = h[1];
			info->variant = h[2];
			w = ee_u16(h + 6);
			hgt = ee_u16(h + 10);
			bpp = h[31];
			if (ee_u16(h + 27) != w || ee_u16(h + 29) != hgt)
				return -1;
		} else {
			w = ee_u16(h + 13);
			hgt = ee_u16(h + 15);
			bpp = h[17];
		}
		if (w == 0 || hgt == 0 || (bpp != 24 && bpp != 32))
			return first ? -1 : 1;
		fb = (size_t)w * (size_t)hgt * (bpp / 8u);
		if (pos + hsize + fb > size)
			return 1;
		if (info->n_frames >= EE_SST_MAX_FRAMES)
			return 1;

		if (first) {
			info->width = w;
			info->height = hgt;
			info->bpp = bpp;
		}
		info->frames[info->n_frames].width = w;
		info->frames[info->n_frames].height = hgt;
		info->frames[info->n_frames].bpp = bpp;
		info->frames[info->n_frames].offset = pos + hsize;
		info->n_frames++;

		pos += hsize + fb;
		first = 0;
	}

	return pos == size ? 0 : 1;
}

int ee_sst_decode(const void *data, size_t size, const ee_sst_info *info, int frame, ee_image *out)
{
	const unsigned char *p = (const unsigned char *)data;
	const ee_sst_frame *f;
	const unsigned char *src;
	unsigned char *dst;
	size_t i, n, fb;

	if (!p || !info || !out || frame < 0 || frame >= info->n_frames)
		return -1;
	f = &info->frames[frame];
	fb = (size_t)f->width * (size_t)f->height * (f->bpp / 8u);
	if (f->offset + fb > size)
		return -1;
	if (ee_image_alloc(out, f->width, f->height) != 0)
		return -1;

	src = p + f->offset;
	dst = out->px;
	n = (size_t)f->width * (size_t)f->height;
	for (i = 0; i < n; i++) {
		dst[0] = src[2]; /* BGR -> RGB */
		dst[1] = src[1];
		dst[2] = src[0];
		dst[3] = (f->bpp == 32) ? src[3] : 255;
		src += f->bpp / 8u;
		dst += 4;
	}
	return 0;
}

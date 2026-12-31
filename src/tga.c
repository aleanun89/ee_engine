/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: imagenes .tga. */
#include "ee/tga.h"
#include "ee/ee.h"

#include <stdlib.h>
#include <string.h>

static int read_pixel(const unsigned char *src, int bpp, unsigned char *dst)
{
	if (bpp == 32) {
		dst[0] = src[2];
		dst[1] = src[1];
		dst[2] = src[0];
		dst[3] = src[3];
	} else if (bpp == 24) {
		dst[0] = src[2];
		dst[1] = src[1];
		dst[2] = src[0];
		dst[3] = 255;
	} else {
		dst[0] = dst[1] = dst[2] = src[0];
		dst[3] = 255;
	}
	return 0;
}

int ee_tga_decode(const void *data, size_t size, ee_image *out)
{
	const unsigned char *p = (const unsigned char *)data;
	int idlen, cmap, type, width, height, bpp, top;
	size_t pos, n, i;
	unsigned char *px;

	if (!p || !out || size < 18)
		return -1;

	idlen = p[0];
	cmap = p[1];
	type = p[2];
	width = ee_u16(p + 12);
	height = ee_u16(p + 14);
	bpp = p[16];
	top = (p[17] & 0x20) != 0;

	if (width <= 0 || height <= 0 || cmap != 0)
		return -1;
	if (type != 2 && type != 3 && type != 10 && type != 11)
		return -1;
	if (bpp != 8 && bpp != 24 && bpp != 32)
		return -1;
	if (type == 3 || type == 11) {
		if (bpp != 8)
			return -1;
	} else if (bpp == 8) {
		return -1;
	}

	pos = 18 + (size_t)idlen;
	if (pos > size)
		return -1;
	if (ee_image_alloc(out, width, height) != 0)
		return -1;
	px = out->px;
	n = (size_t)width * (size_t)height;

	if (type == 2 || type == 3) {
		size_t need = n * (size_t)(bpp / 8);

		if (pos + need > size)
			return -1;
		for (i = 0; i < n; i++)
			read_pixel(p + pos + i * (size_t)(bpp / 8), bpp, px + i * 4);
	} else {
		size_t done = 0;
		int bytes = bpp / 8;

		while (done < n) {
			int count;
			size_t j;

			if (pos >= size)
				return -1;
			count = p[pos++];
			if (count & 0x80) {
				count = (count & 0x7F) + 1;
				if (pos + (size_t)bytes > size)
					return -1;
				for (j = 0; j < (size_t)count && done < n; j++, done++)
					read_pixel(p + pos, bpp, px + done * 4);
				pos += (size_t)bytes;
			} else {
				count = count + 1;
				if (pos + (size_t)count * (size_t)bytes > size)
					return -1;
				for (j = 0; j < (size_t)count && done < n; j++, done++)
					read_pixel(p + pos + j * (size_t)bytes, bpp, px + done * 4);
				pos += (size_t)count * (size_t)bytes;
			}
		}
	}

	if (!top) {
		size_t row_bytes = (size_t)width * 4;
		unsigned char *tmp = (unsigned char *)ee_malloc(row_bytes);
		int y;

		for (y = 0; y < height / 2; y++) {
			unsigned char *a = px + (size_t)y * row_bytes;
			unsigned char *b = px + (size_t)(height - 1 - y) * row_bytes;
			memcpy(tmp, a, row_bytes);
			memcpy(a, b, row_bytes);
			memcpy(b, tmp, row_bytes);
		}
		free(tmp);
	}

	return 0;
}

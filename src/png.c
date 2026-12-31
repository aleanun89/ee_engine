/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: imagenes en memoria y salida PNG.
 *
 * El PNG se escribe con bloques deflate "stored" (sin compresion), para no
 * depender de zlib ni de ninguna biblioteca externa.
 */
#include "ee/img.h"
#include "ee/ee.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void ee_image_init(ee_image *img)
{
	img->width = 0;
	img->height = 0;
	img->px = NULL;
	img->mips = NULL;
	img->n_mips = 0;
}

void ee_image_free(ee_image *img)
{
	if (!img)
		return;
	free(img->px);
	free(img->mips);
	ee_image_init(img);
}

int ee_image_alloc(ee_image *img, int width, int height)
{
	if (width <= 0 || height <= 0)
		return -1;
	ee_image_free(img);
	img->width = width;
	img->height = height;
	img->px = (unsigned char *)ee_calloc((size_t)width * (size_t)height, 4);
	return 0;
}

/* ---- PNG ---- */

static unsigned long crc_table[256];
static int crc_ready = 0;

static void crc_init(void)
{
	unsigned long c;
	int n, k;

	for (n = 0; n < 256; n++) {
		c = (unsigned long)n;
		for (k = 0; k < 8; k++)
			c = (c & 1) ? (0xEDB88320UL ^ (c >> 1)) : (c >> 1);
		crc_table[n] = c;
	}
	crc_ready = 1;
}

static unsigned long crc32_update(unsigned long crc, const unsigned char *buf, size_t len)
{
	size_t i;

	if (!crc_ready)
		crc_init();
	crc ^= 0xFFFFFFFFUL;
	for (i = 0; i < len; i++)
		crc = crc_table[(crc ^ buf[i]) & 0xFF] ^ (crc >> 8);
	return crc ^ 0xFFFFFFFFUL;
}

static void put_be32(unsigned char *p, unsigned long v)
{
	p[0] = (unsigned char)(v >> 24);
	p[1] = (unsigned char)(v >> 16);
	p[2] = (unsigned char)(v >> 8);
	p[3] = (unsigned char)v;
}

static int write_chunk(FILE *f, const char *type, const unsigned char *data, size_t len)
{
	unsigned char hdr[8], tail[4];
	unsigned long crc;

	hdr[0] = (unsigned char)(len >> 24);
	hdr[1] = (unsigned char)(len >> 16);
	hdr[2] = (unsigned char)(len >> 8);
	hdr[3] = (unsigned char)len;
	memcpy(hdr + 4, type, 4);
	if (fwrite(hdr, 1, 8, f) != 8)
		return -1;
	if (len && fwrite(data, 1, len, f) != len)
		return -1;
	crc = crc32_update(0, (const unsigned char *)type, 4);
	if (len)
		crc = crc32_update(crc, data, len);
	put_be32(tail, crc);
	if (fwrite(tail, 1, 4, f) != 4)
		return -1;
	return 0;
}

int ee_image_write_png(const ee_image *img, const char *path)
{
	static const unsigned char sig[8] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
	unsigned char ihdr[13];
	unsigned char *raw = NULL, *z = NULL;
	size_t row, raw_len, z_len, pos, zpos = 0;
	unsigned long a = 1, b = 0;
	FILE *f;
	size_t i;
	int rc = -1;

	if (!img || !img->px || img->width <= 0 || img->height <= 0)
		return -1;

	raw_len = (size_t)img->height * (1 + (size_t)img->width * 4);
	raw = (unsigned char *)ee_malloc(raw_len);
	pos = 0;
	for (row = 0; row < (size_t)img->height; row++) {
		raw[pos++] = 0; /* filtro "none" */
		memcpy(raw + pos, img->px + row * (size_t)img->width * 4, (size_t)img->width * 4);
		pos += (size_t)img->width * 4;
	}

	/* zlib con bloques stored: 2 bytes de cabecera + bloques + adler32 */
	z_len = 2 + ((raw_len + 65534) / 65535) * 5 + raw_len + 4;
	z = (unsigned char *)ee_malloc(z_len);
	z[zpos++] = 0x78;
	z[zpos++] = 0x01;
	pos = 0;
	while (pos < raw_len) {
		size_t n = raw_len - pos;
		if (n > 65535)
			n = 65535;
		z[zpos++] = (pos + n >= raw_len) ? 1 : 0;
		z[zpos++] = (unsigned char)(n & 0xFF);
		z[zpos++] = (unsigned char)(n >> 8);
		z[zpos++] = (unsigned char)(~n & 0xFF);
		z[zpos++] = (unsigned char)((~n >> 8) & 0xFF);
		memcpy(z + zpos, raw + pos, n);
		zpos += n;
		pos += n;
	}
	for (i = 0; i < raw_len; i++) {
		a = (a + raw[i]) % 65521UL;
		b = (b + a) % 65521UL;
	}
	put_be32(z + zpos, (b << 16) | a);
	zpos += 4;

	f = fopen(path, "wb");
	if (!f)
		goto out;
	if (fwrite(sig, 1, 8, f) != 8)
		goto out_f;
	put_be32(ihdr, (unsigned long)img->width);
	put_be32(ihdr + 4, (unsigned long)img->height);
	ihdr[8] = 8;  /* bits por canal */
	ihdr[9] = 6;  /* RGBA */
	ihdr[10] = 0;
	ihdr[11] = 0;
	ihdr[12] = 0;
	if (write_chunk(f, "IHDR", ihdr, sizeof ihdr) != 0)
		goto out_f;
	if (write_chunk(f, "IDAT", z, zpos) != 0)
		goto out_f;
	if (write_chunk(f, "IEND", NULL, 0) != 0)
		goto out_f;
	rc = 0;

out_f:
	fclose(f);
out:
	free(raw);
	free(z);
	return rc;
}

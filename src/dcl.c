/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor libre para Empire Earth: descompresion PKWARE DCL (implode). */
#include "ee/dcl.h"
#include "ee/ee.h"

#include <stdlib.h>
#include <string.h>

#define MAXBITS 13

/* Longitudes de codigo empaquetadas: cada byte es (repeticiones-1)<<4 | longitud. */
static const unsigned char litlen[] = {
	11, 124, 8, 7, 28, 7, 188, 13, 76, 4, 10, 8, 12, 10, 12, 10, 8, 23, 8,
	9, 7, 6, 7, 8, 7, 6, 55, 8, 23, 24, 12, 11, 7, 9, 11, 12, 6, 7, 22, 5,
	7, 24, 6, 11, 9, 6, 7, 22, 7, 11, 38, 7, 9, 8, 25, 11, 8, 11, 9, 12,
	8, 12, 5, 38, 5, 38, 5, 11, 7, 5, 6, 21, 6, 10, 53, 8, 7, 24, 10, 27,
	44, 253, 253, 253, 252, 252, 252, 13, 12, 45, 12, 45, 12, 61, 12, 45,
	44, 173
};
static const unsigned char lenlen[] = { 2, 35, 36, 53, 38, 23 };
static const unsigned char distlen[] = { 2, 20, 53, 230, 247, 151, 248 };

static const unsigned short base_len[16] = {
	3, 2, 4, 5, 6, 7, 8, 9, 10, 12, 16, 24, 40, 72, 136, 264
};
static const unsigned char extra_len[16] = {
	0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8
};

typedef struct {
	short count[MAXBITS + 2];
	short symbol[256];
} ee_huff;

static void huff_build(ee_huff *h, const unsigned char *rep, size_t nrep)
{
	unsigned char length[256];
	short offs[MAXBITS + 3];
	size_t i, n = 0;
	int L;

	for (i = 0; i < nrep && n < sizeof length; i++) {
		unsigned cnt = ((unsigned)rep[i] >> 4) + 1;
		unsigned len = rep[i] & 15;
		while (cnt-- && n < sizeof length)
			length[n++] = (unsigned char)len;
	}

	memset(h->count, 0, sizeof h->count);
	for (i = 0; i < n; i++)
		h->count[length[i]]++;
	h->count[0] = 0;

	offs[1] = 0;
	for (L = 1; L <= MAXBITS; L++)
		offs[L + 1] = (short)(offs[L] + h->count[L]);

	for (i = 0; i < n; i++) {
		unsigned len = length[i];
		if (len)
			h->symbol[offs[len]++] = (short)i;
	}
}

typedef struct {
	const unsigned char *data;
	size_t size;
	size_t pos;
	unsigned bitbuf;
	int bitcnt;
	int error;
} ee_bits;

static int getbit(ee_bits *b)
{
	int v;

	if (b->bitcnt == 0) {
		if (b->pos >= b->size) {
			b->error = 1;
			return 0;
		}
		b->bitbuf = b->data[b->pos++];
		b->bitcnt = 8;
	}
	v = (int)(b->bitbuf & 1u);
	b->bitbuf >>= 1;
	b->bitcnt--;
	return v;
}

static unsigned getbits(ee_bits *b, int n)
{
	unsigned v = 0;
	int i;

	for (i = 0; i < n; i++)
		v |= (unsigned)getbit(b) << i;
	return v;
}

static int huff_decode(ee_bits *b, const ee_huff *h)
{
	int code = 0, first = 0, index = 0, L;

	for (L = 1; L <= MAXBITS; L++) {
		int cnt;
		code |= (getbit(b) ^ 1);
		if (b->error)
			return -1;
		cnt = h->count[L];
		if (code < first + cnt)
			return h->symbol[index + (code - first)];
		index += cnt;
		first = (first + cnt) << 1;
		code <<= 1;
	}
	return -1;
}

int ee_dcl_is_block(const void *data, size_t size)
{
	return data && size >= 12 && memcmp(data, "PK01", 4) == 0;
}

uint32_t ee_dcl_declared_size(const void *data, size_t size)
{
	if (!ee_dcl_is_block(data, size))
		return 0;
	return ee_u32((const unsigned char *)data + 4);
}

/* Las tablas se montan una vez. Puede pasar en dos hilos a la vez, el del juego y el del
 * audio: el que llega segundo espera a que acabe el primero. */
static ee_huff lit, lenc, distc;

static void monta_tablas(void)
{
	static int estado; /* atomico: 0 sin montar, 1 en ello, 2 listas */
	int nada = 0;

	if (__atomic_load_n(&estado, __ATOMIC_ACQUIRE) == 2)
		return;
	if (__atomic_compare_exchange_n(&estado, &nada, 1, 0, __ATOMIC_ACQUIRE, __ATOMIC_ACQUIRE)) {
		huff_build(&lit, litlen, sizeof litlen);
		huff_build(&lenc, lenlen, sizeof lenlen);
		huff_build(&distc, distlen, sizeof distlen);
		__atomic_store_n(&estado, 2, __ATOMIC_RELEASE);
	}
	while (__atomic_load_n(&estado, __ATOMIC_ACQUIRE) != 2)
		;
}

int ee_dcl_explode(const void *in, size_t in_size, void *out, size_t out_size, size_t *written)
{
	ee_bits b;
	const unsigned char *src = (const unsigned char *)in;
	unsigned char *dst = (unsigned char *)out;
	size_t o = 0;
	int lit_coded, dict;

	if (!in || !out || in_size < 14)
		return -1;

	monta_tablas();

	b.data = src + 12;
	b.size = in_size - 12;
	b.pos = 0;
	b.bitbuf = 0;
	b.bitcnt = 0;
	b.error = 0;

	lit_coded = (int)getbits(&b, 8);
	dict = (int)getbits(&b, 8);
	if (lit_coded > 1 || dict < 4 || dict > 6)
		return -2;

	for (;;) {
		if (getbits(&b, 1)) {
			int s = huff_decode(&b, &lenc);
			unsigned len, dist;
			int shift, ds;
			size_t from;

			if (s < 0 || s > 15)
				return -3;
			len = (unsigned)base_len[s] + getbits(&b, extra_len[s]);
			if (len == 519)
				break;
			shift = (len == 2) ? 2 : dict;
			ds = huff_decode(&b, &distc);
			if (ds < 0)
				return -3;
			dist = ((unsigned)ds << shift) + getbits(&b, shift) + 1u;
			if (b.error)
				return -4;
			if (dist > o)
				return -5;
			if (o + len > out_size)
				return -6;
			from = o - dist;
			/* Copia con solape permitida: byte a byte. */
			if (dist >= len) {
				memcpy(dst + o, dst + from, len);
			} else {
				unsigned i;
				for (i = 0; i < len; i++)
					dst[o + i] = dst[from + i];
			}
			o += len;
		} else {
			int v = lit_coded ? huff_decode(&b, &lit) : (int)getbits(&b, 8);

			if (b.error)
				return -4;
			if (v < 0 || v > 255)
				return -3;
			if (o + 1 > out_size)
				return -6;
			dst[o++] = (unsigned char)v;
		}
	}

	if (written)
		*written = o;
	return 0;
}

int ee_dcl_unpack(const void *block, size_t size, void **out, size_t *out_size)
{
	uint32_t declared;
	void *buf;
	size_t written = 0;
	int rc;

	if (!ee_dcl_is_block(block, size))
		return -1;
	declared = ee_dcl_declared_size(block, size);
	buf = ee_malloc(declared ? declared : 1);
	rc = ee_dcl_explode(block, size, buf, declared, &written);
	if (rc != 0 || written != declared) {
		free(buf);
		return rc != 0 ? rc : -7;
	}
	*out = buf;
	*out_size = written;
	return 0;
}

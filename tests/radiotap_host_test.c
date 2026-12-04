/* SPDX-License-Identifier: GPL-2.0 */
/* Host regression harness: links production HDD parser + kernel iterator. */
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <linux/skbuff.h>
#include <net/ieee80211_radiotap.h>
#include "wlan_hdd_frame_inject.h"

static unsigned int cases;
static const u8 frame[] = {
	0xd0, 0x00, 0, 0, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 2, 0, 0, 0, 0, 1,
	0, 0x25, 0, 0xff, 0x94, 0x73, 0, 0,
	0x7f, 0, 0x17, 0xf2, 8,
};

static void *allocate(size_t n)
{
	void *p = malloc(n ? n : 1);
	assert(p);
	return p;
}

static void skb_init(struct sk_buff *skb, const u8 *bytes, unsigned int len,
		     unsigned int headlen, bool unaligned)
{
	unsigned int pad = unaligned ? 1 : 0;

	memset(skb, 0, sizeof(*skb));
	assert(headlen <= len);
	skb->allocation = allocate(headlen + pad);
	skb->data = skb->allocation + pad;
	memcpy(skb->data, bytes, headlen);
	skb->headlen = headlen;
	skb->len = len;
	skb->fragment_len = len - headlen;
	skb->fragment = allocate(skb->fragment_len);
	memcpy(skb->fragment, bytes + headlen, skb->fragment_len);
}

static void skb_destroy(struct sk_buff *skb)
{
	free(skb->allocation);
	free(skb->fragment);
}

int pskb_may_pull(struct sk_buff *skb, unsigned int len)
{
	u8 *head, *frag;
	unsigned int pull;

	if (len <= skb->headlen)
		return 1;
	if (len > skb->len || skb->fail_pull)
		return 0;
	pull = len - skb->headlen;
	assert(pull <= skb->fragment_len);
	/* Always relocate: catches using a radiotap pointer after may_pull. */
	head = allocate(len);
	memcpy(head, skb->data, skb->headlen);
	memcpy(head + skb->headlen, skb->fragment, pull);
	frag = allocate(skb->fragment_len - pull);
	memcpy(frag, skb->fragment + pull, skb->fragment_len - pull);
	free(skb->allocation);
	free(skb->fragment);
	skb->allocation = skb->data = head;
	skb->fragment = frag;
	skb->headlen = len;
	skb->fragment_len -= pull;
	skb->pulls++;
	return 1;
}

int pskb_trim(struct sk_buff *skb, unsigned int len)
{
	if (skb->fail_trim)
		return -ENOMEM;
	assert(len <= skb->len);
	skb->trims++;
	skb->len = len;
	if (len < skb->headlen) {
		skb->headlen = len;
		skb->fragment_len = 0;
	} else {
		skb->fragment_len = len - skb->headlen;
	}
	return 0;
}

void *skb_pull(struct sk_buff *skb, unsigned int len)
{
	assert(len <= skb->headlen && len <= skb->len);
	skb->data += len;
	skb->headlen -= len;
	skb->len -= len;
	return skb->data;
}

int skb_linearize(struct sk_buff *skb)
{
	u8 *linear;

	skb->linearizes++;
	if (!skb->fragment_len)
		return 0;
	if (skb->fail_linearize)
		return -ENOMEM;
	assert(skb->len == skb->headlen + skb->fragment_len);
	linear = allocate(skb->len);
	memcpy(linear, skb->data, skb->headlen);
	memcpy(linear + skb->headlen, skb->fragment, skb->fragment_len);
	free(skb->allocation);
	skb->allocation = skb->data = linear;
	skb->headlen = skb->len;
	skb->fragment_len = 0;
	return 0;
}

static unsigned int packet(u8 *out, const u8 *header, unsigned int hlen,
			   bool fcs)
{
	static const u8 trailer[] = {0xde, 0xad, 0xbe, 0xef};

	memcpy(out, header, hlen);
	memcpy(out + hlen, frame, sizeof(frame));
	if (fcs)
		memcpy(out + hlen + sizeof(frame), trailer, sizeof(trailer));
	return hlen + sizeof(frame) + (fcs ? sizeof(trailer) : 0);
}

static void check(const char *name, const u8 *bytes, unsigned int len,
		  unsigned int headlen, bool unaligned, int expected,
		  u8 expected_rate, bool expected_noack, unsigned int failure)
{
	struct sk_buff skb;
	u8 rate = 0xff;
	bool noack = true;
	int ret;

	skb_init(&skb, bytes, len, headlen, unaligned);
	skb.fail_pull = failure == 1;
	skb.fail_trim = failure == 2;
	skb.fail_linearize = failure == 3;
	ret = hdd_mon_strip_radiotap(&skb, &rate, &noack);
	if (ret != expected || (!ret && (rate != expected_rate ||
	    noack != expected_noack || skb.len != sizeof(frame) ||
	    skb.fragment_len || memcmp(skb.data, frame, sizeof(frame))))) {
		fprintf(stderr, "FAIL %s: ret=%d expected=%d rate=%u noack=%d len=%u\n",
			name, ret, expected, rate, noack, skb.len);
		abort();
	}
	if (!ret)
		assert(skb.linearizes == 1);
	skb_destroy(&skb);
	cases++;
}

static void vectors(void)
{
	u8 buf[128];
	u8 empty[] = {0, 0, 8, 0, 0, 0, 0, 0};
	u8 rate[] = {0, 0, 9, 0, 4, 0, 0, 0, 108};
	u8 noack[] = {0, 0, 12, 0, 4, 0x80, 0, 0, 24, 0xa5, 8, 0};
	u8 flags[] = {0, 0, 9, 0, 2, 0, 0, 0, 0};
	u8 mcs[] = {0, 0, 11, 0, 0, 0, 8, 0, 7, 0, 7};
	u8 vht[20] = {0, 0, 20, 0, 0, 0, 0x20, 0};
	u8 ext[] = {0, 0, 13, 0, 4, 0, 0, 0x80, 0, 0, 0, 0, 108};
	u8 unknown_namespace[] = {0, 0, 8, 0, 0, 0, 4, 0x20};
	u8 aligned[] = {0, 0, 20, 0, 7, 0x80, 0, 0,
		0, 1, 2, 3, 4, 5, 6, 7, 0x10, 108, 8, 0};
	unsigned int len, i, split;
	const u8 badflags[] = {4, 8, 0x20, 0x40};
	const u8 badtx[] = {1, 2, 4, 0x10, 0x80};

	len = packet(buf, empty, sizeof(empty), false);
	check("default8", buf, len, len, false, 0, 0, false, 0);
	check("unaligned8", buf, len, len, true, 0, 0, false, 0);
	len = packet(buf, rate, sizeof(rate), false);
	check("CrossPair RATE9", buf, len, len, false, 0, 108, false, 0);
	for (split = 0; split <= len; split++)
		check("RATE9 every nonlinear split", buf, len, split, true,
		      0, 108, false, 0);
	check("initial pull failure", buf, len, 3, false,
	      -EINVAL, 0, false, 1);
	check("radiotap pull failure", buf, len, 8, false,
	      -EINVAL, 0, false, 1);
	check("linearize failure", buf, len, 9, false,
	      -ENOMEM, 0, false, 3);
	len = packet(buf, noack, sizeof(noack), false);
	check("CrossPair aligned NOACK12", buf, len, len, true,
	      0, 24, true, 0);
	for (i = 0; i < sizeof(badtx); i++) {
		noack[10] = badtx[i];
		len = packet(buf, noack, sizeof(noack), false);
		check("unsupported TX_FLAGS", buf, len, 0, false,
		      -EOPNOTSUPP, 0, false, 0);
	}
	noack[10] = 0;
	noack[11] = 0x80;
	len = packet(buf, noack, sizeof(noack), false);
	check("unsupported high TX_FLAGS", buf, len, len, false,
	      -EOPNOTSUPP, 0, false, 0);
	len = packet(buf, mcs, sizeof(mcs), false);
	check("unsupported MCS", buf, len, len, false,
	      -EOPNOTSUPP, 0, false, 0);
	len = packet(buf, vht, sizeof(vht), false);
	check("unsupported VHT", buf, len, len, false,
	      -EOPNOTSUPP, 0, false, 0);
	for (i = 0; i < sizeof(badflags); i++) {
		flags[8] = badflags[i];
		len = packet(buf, flags, sizeof(flags), false);
		check("unsupported FLAGS", buf, len, len, false,
		      -EOPNOTSUPP, 0, false, 0);
	}
	flags[8] = IEEE80211_RADIOTAP_F_FCS;
	len = packet(buf, flags, sizeof(flags), true);
	for (split = 0; split <= len; split++)
		check("FCS every nonlinear split", buf, len, split, true,
		      0, 0, false, 0);
	check("FCS trim failure", buf, len, 9, false,
	      -EINVAL, 0, false, 2);
	memcpy(buf, flags, sizeof(flags));
	memset(buf + sizeof(flags), 0, 4);
	check("FCS without payload", buf, 13, 13, false,
	      -EINVAL, 0, false, 0);
	check("FCS shorter than trailer", buf, 12, 12, false,
	      -EINVAL, 0, false, 0);
	len = packet(buf, aligned, sizeof(aligned), true);
	check("TSFT alignment plus FLAGS RATE TX", buf, len, 3, true,
	      0, 108, true, 0);
	len = packet(buf, ext, sizeof(ext), false);
	check("unsupported extended bitmap and RATE", buf, len, 3, true,
	      -EOPNOTSUPP, 0, false, 0);
	len = packet(buf, unknown_namespace, sizeof(unknown_namespace), false);
	check("undefined field18 plus namespace29 regression", buf, len, 0, true,
	      -EOPNOTSUPP, 0, false, 0);
	unknown_namespace[6] = 0;
	unknown_namespace[7] = 0x40;
	len = packet(buf, unknown_namespace, sizeof(unknown_namespace), false);
	check("unsupported vendor namespace", buf, len, len, false,
	      -EOPNOTSUPP, 0, false, 0);
	unknown_namespace[6] = 0x40;
	unknown_namespace[7] = 0;
	len = packet(buf, unknown_namespace, sizeof(unknown_namespace), false);
	check("unsupported timestamp field", buf, len, len, false,
	      -EOPNOTSUPP, 0, false, 0);
	for (i = 0; i < 8; i++)
		check("truncated base header", buf, i, i, false,
		      -EINVAL, 0, false, 0);
	len = packet(buf, empty, sizeof(empty), false);
	buf[0] = 1;
	check("unsupported version", buf, len, len, false,
	      -EINVAL, 0, false, 0);
	buf[0] = 0;
	buf[2] = 7;
	check("short advertised length", buf, len, len, false,
	      -EINVAL, 0, false, 0);
	buf[2] = len + 1;
	check("advertised length beyond packet", buf, len, len, false,
	      -EINVAL, 0, false, 0);
	buf[2] = len;
	check("no 802.11 payload", buf, len, len, false,
	      -EINVAL, 0, false, 0);
	buf[2] = 8;
	buf[4] = 4;
	check("RATE present without value", buf, len, len, false,
	      -EINVAL, 0, false, 0);
	buf[4] = 0;
	buf[5] = 0x80;
	buf[2] = 9;
	check("TX_FLAGS truncated after alignment", buf, len, len, false,
	      -EINVAL, 0, false, 0);
	buf[2] = 8;
	buf[5] = 0;
	buf[7] = 0x80;
	check("EXT rejected before missing bitmap", buf, len, len, false,
	      -EOPNOTSUPP, 0, false, 0);
	buf[2] = 12;
	memset(buf + 8, 0, 4);
	buf[11] = 0x80;
	check("EXT rejected before unterminated chain", buf, len, len, false,
	      -EOPNOTSUPP, 0, false, 0);
}

static uint32_t next_random(uint32_t *state)
{
	*state ^= *state << 13;
	*state ^= *state >> 17;
	*state ^= *state << 5;
	return *state;
}

static void malformed_corpus(void)
{
	uint32_t state = 0x4e414255;
	unsigned int i, j;

	for (i = 0; i < 50000; i++) {
		u8 bytes[256], rate;
		bool noack;
		struct sk_buff skb;
		unsigned int len = next_random(&state) % sizeof(bytes);
		unsigned int head = next_random(&state) % (len + 1);
		int ret;

		for (j = 0; j < len; j++)
			bytes[j] = next_random(&state);
		if (len >= 8) {
			bytes[0] = i % 3 ? 0 : 1;
			bytes[2] = next_random(&state) % (len + 1);
			bytes[3] = 0;
			/* Also stress bounds within the accepted field subset. */
			if (i % 4 == 0) {
				bytes[6] &= 3;
				bytes[7] = 0;
			}
		}
		skb_init(&skb, bytes, len, head, true);
		ret = hdd_mon_strip_radiotap(&skb, &rate, &noack);
		assert(ret <= 0);
		if (!ret) {
			assert(skb.len > 0 && skb.len < len);
			assert(!skb.fragment_len);
		}
		skb_destroy(&skb);
	}
	printf("PASS %u regression vectors and 50000 deterministic malformed inputs\n",
	       cases);
}

int main(void)
{
	vectors();
	malformed_corpus();
	return 0;
}

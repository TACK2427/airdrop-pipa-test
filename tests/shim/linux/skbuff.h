/* SPDX-License-Identifier: GPL-2.0 */
#ifndef CROSSPAIR_HOST_SKBUFF_H
#define CROSSPAIR_HOST_SKBUFF_H
#include <linux/types.h>

/* Only the operations used by hdd_mon_strip_radiotap are modeled. */
struct sk_buff {
	u8 *data;
	unsigned int len;
	u8 *allocation;
	u8 *fragment;
	unsigned int headlen;
	unsigned int fragment_len;
	unsigned int pulls, trims, linearizes;
	bool fail_pull, fail_trim, fail_linearize;
};
int pskb_may_pull(struct sk_buff *skb, unsigned int len);
int pskb_trim(struct sk_buff *skb, unsigned int len);
void *skb_pull(struct sk_buff *skb, unsigned int len);
int skb_linearize(struct sk_buff *skb);
#endif

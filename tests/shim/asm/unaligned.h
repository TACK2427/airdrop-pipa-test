/* SPDX-License-Identifier: GPL-2.0 */
#ifndef CROSSPAIR_HOST_UNALIGNED_H
#define CROSSPAIR_HOST_UNALIGNED_H
#include <linux/types.h>
static inline u16 get_unaligned_le16(const void *p)
{
	const u8 *b = p;
	return (u16)b[0] | ((u16)b[1] << 8);
}
static inline u32 get_unaligned_le32(const void *p)
{
	const u8 *b = p;
	return (u32)b[0] | ((u32)b[1] << 8) |
	       ((u32)b[2] << 16) | ((u32)b[3] << 24);
}
#endif

/* SPDX-License-Identifier: GPL-2.0 */
#ifndef CROSSPAIR_HOST_TYPES_H
#define CROSSPAIR_HOST_TYPES_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint16_t __le16;
typedef uint32_t __le32;
#define __packed __attribute__((packed))
#endif

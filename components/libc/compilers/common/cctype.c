/*
 * Copyright (c) 2006-2022, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2022-06-07     Meco Man     The first version.
 */

#include "posix/ctype.h"

#if !(defined(__ICCARM__) && (__VER__ > 9000000)) /* IAR9.0 has defined */
#ifndef isascii /* some toolchain use macro to define it */
/**
 * @brief Checks whether an integer is a 7-bit ASCII character.
 *
 * @param c is the integer to be checked.
 *
 * @return Returns 1 if the integer is in the range 0x00 to 0x7F, otherwise returns 0.
 */
int isascii(int c)
{
    return c >= 0x00 && c <= 0x7f;
}
#endif
#endif /* !(defined(__ICCARM__) && (__VER__ > 9000000)) */

#ifndef toascii
/**
 * @brief Converts an integer to a 7-bit ASCII character.
 *
 * @param c is the integer to be converted.
 *
 * @return Returns the low 7 bits of the integer.
 */
int toascii(int c)
{
    return (c)&0177;
}
#endif

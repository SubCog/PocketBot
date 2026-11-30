// Jon Daniel's qboolean fix for x86_64 and C23

#pragma once

#ifndef __cplusplus

#if defined __STDC_VERSION__ && __STDC_VERSION__ > 201710L
/* bool, true and false are keywords.  */
#else
#define bool	_Bool
#define true	1
#define false	0
#endif

#else /* __cplusplus */

/* Supporting _Bool in C++ is a GCC extension.  */
#ifndef _MSC_VER
#define _Bool	bool
#endif
#endif /* __cplusplus */

/* Signal that all the definitions are present.  */
#define __bool_true_false_are_defined	1

#ifdef OPENGL
#include <KHR/khrplatform.h>
#else
#ifndef KHRONOS_MAX_ENUM
#define KHRONOS_MAX_ENUM 0x7FFFFFFF
#endif
typedef enum {
    KHRONOS_FALSE = (const int)false,
    KHRONOS_TRUE  = (const int)true,
    KHRONOS_BOOLEAN_ENUM_FORCE_SIZE = KHRONOS_MAX_ENUM
} khronos_boolean_enum_t;
#endif
typedef khronos_boolean_enum_t qboolean;

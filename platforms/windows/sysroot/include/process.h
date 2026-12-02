#ifndef _PROCESS_H
#define _PROCESS_H
#include <stdint.h>
typedef uintptr_t (__cdecl *_beginthreadex_proc_type)(void *);
uintptr_t _beginthreadex(void *security, unsigned stack_size, unsigned (__stdcall *start_address)(void *), void *arglist, unsigned initflag, unsigned *thrdaddr);
void _endthreadex(unsigned retval);
#endif

#define _PSP2KERN_KERNEL_CPU_H_
#define ENTER_SYSCALL(s) ((void)(s = 0))
#define EXIT_SYSCALL(s) ((void)(s))

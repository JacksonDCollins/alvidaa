/* SPDX-License-Identifier: GPL-2.0-or-later
 * Same child-execution boundary as the research Qt gate, without Qt. */
#define _GNU_SOURCE
#include <stddef.h>
#include <errno.h>
#include <linux/audit.h>
#include <linux/filter.h>
#include <linux/seccomp.h>
#include <sched.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
int alvidaa_loader_prepare_client(void)
{
#if defined(__arm__)
#define ARCHITECTURE AUDIT_ARCH_ARM
#elif defined(__x86_64__)
#define ARCHITECTURE AUDIT_ARCH_X86_64
#else
    return 0;
#endif
#ifdef ARCHITECTURE
    struct sock_filter filters[]={
        BPF_STMT(BPF_LD|BPF_W|BPF_ABS,offsetof(struct seccomp_data,arch)),
        BPF_JUMP(BPF_JMP|BPF_JEQ|BPF_K,ARCHITECTURE,1,0),
        BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_ERRNO|EPERM),
        BPF_STMT(BPF_LD|BPF_W|BPF_ABS,offsetof(struct seccomp_data,nr)),
        BPF_JUMP(BPF_JMP|BPF_JSET|BPF_K,0x40000000,0,1),
        BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_ERRNO|EPERM),
#define DENY(number,error) BPF_JUMP(BPF_JMP|BPF_JEQ|BPF_K,number,0,1), BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_ERRNO|error)
        DENY(__NR_execve,EPERM),
#ifdef __NR_execveat
        DENY(__NR_execveat,EPERM),
#endif
#ifdef __NR_fork
        DENY(__NR_fork,EPERM),
#endif
#ifdef __NR_vfork
        DENY(__NR_vfork,EPERM),
#endif
#ifdef __NR_clone3
        DENY(__NR_clone3,ENOSYS),
#endif
        BPF_JUMP(BPF_JMP|BPF_JEQ|BPF_K,__NR_clone,0,4),
        BPF_STMT(BPF_LD|BPF_W|BPF_ABS,offsetof(struct seccomp_data,args[0])),
        BPF_JUMP(BPF_JMP|BPF_JSET|BPF_K,CLONE_THREAD,1,0),
        BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_ERRNO|EPERM),
        BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_ALLOW),
        BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_ALLOW)
    };
    struct sock_fprog program={sizeof(filters)/sizeof(filters[0]),filters};
    return prctl(PR_SET_NO_NEW_PRIVS,1UL,0UL,0UL,0UL)==0 && prctl(PR_SET_SECCOMP,SECCOMP_MODE_FILTER,&program)==0;
#endif
}

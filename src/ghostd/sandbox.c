/*
 * Least privilege for ghostd.
 *
 * Registering /dev/gpio/msg and the "ghostboard" name needs root; serving
 * them does not. ghostd is also the one GhostBoard process that talks to the
 * network (the bench page). So once its names are registered, and before its
 * web server starts, it locks away what a hijacked daemon would want, becomes
 * an unprivileged user, and checks that the way back is really closed.
 *
 * SPDX-FileCopyrightText: 2026 Mohit Rawat
 * SPDX-License-Identifier: Apache-2.0
 */
#include "ghostd.h"

#include <errno.h>
#include <grp.h>
#include <string.h>
#include <sys/iofunc.h>
#include <sys/dispatch.h>
#include <sys/procmgr.h>
#include <unistd.h>

/* True if this process could still claim a path, the way a fake device would. */
static int can_register_path(void)
{
    static resmgr_connect_funcs_t connect_funcs;
    static resmgr_io_funcs_t io_funcs;
    static iofunc_attr_t attr;
    resmgr_attr_t rattr;
    dispatch_t *dpp = dispatch_create();
    if (!dpp) return 0;
    memset(&rattr, 0, sizeof rattr);
    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &connect_funcs, _RESMGR_IO_NFUNCS, &io_funcs);
    iofunc_attr_init(&attr, S_IFNAM | 0600, NULL, NULL);
    int id = resmgr_attach(dpp, &rattr, "/dev/ghostboard-probe", _FTYPE_ANY, 0, &connect_funcs, &io_funcs, &attr);
    if (id != -1) resmgr_detach(dpp, id, _RESMGR_DETACH_ALL);
    dispatch_destroy(dpp);
    return id != -1;
}

int gbd_drop_root(uid_t uid, gid_t gid)
{
    /* Deny each ability for when the process is no longer root, and lock the
     * setting so that nothing can grant it again. Spawning and forking are
     * allowed to unprivileged processes by default; the rest are root's. */
    const unsigned lock = PROCMGR_ADN_NONROOT | PROCMGR_AOP_DENY | PROCMGR_AOP_LOCK;
    int rc = procmgr_ability(0,
                             lock | PROCMGR_AID_SPAWN, lock | PROCMGR_AID_FORK,     /* start no programs */
                             lock | PROCMGR_AID_PROT_WRITE_AND_EXEC,                /* no writable code */
                             lock | PROCMGR_AID_PATHSPACE,                          /* register no names */
                             lock | PROCMGR_AID_SETUID, lock | PROCMGR_AID_SETGID,  /* no way back */
                             lock | PROCMGR_AID_SPAWN_SETUID, lock | PROCMGR_AID_SPAWN_SETGID,
                             lock | PROCMGR_AID_IO, lock | PROCMGR_AID_INTERRUPT,   /* no hardware */
                             lock | PROCMGR_AID_MEM_PHYS,
                             PROCMGR_AID_EOL);
    if (rc != EOK) {
        gbd_logf("procmgr_ability: %s", strerror(rc));
        return -1;
    }
    if (setgroups(0, NULL) == -1 || setgid(gid) == -1 || setuid(uid) == -1) {
        gbd_logf("cannot become uid %u: %s", (unsigned)uid, strerror(errno));
        return -1;
    }
    /* The door must now be closed: no root, and no new names. */
    if (setuid(0) == 0) {
        gbd_logf("privilege check failed: still able to become root");
        return -1;
    }
    if (can_register_path()) {
        gbd_logf("privilege check failed: still able to register a path");
        return -1;
    }
    gbd_logf("running as uid %u; spawn, fork, setuid, path space, I/O, interrupts and physical memory locked",
             (unsigned)uid);
    return 0;
}

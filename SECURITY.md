# Security policy

## Supported versions

GhostBoard is released from `main`, and only the latest release is supported.

| Version | Supported |
|---|---|
| 1.2 | yes |
| 1.1 and older | no |

## Reporting a vulnerability

Report it privately, with GitHub's private vulnerability reporting: on the repository's **Security** tab choose **Report a vulnerability**, or go to <https://github.com/Mohit242-bit/ghostboard/security/advisories/new>. Please do not open a public issue for it.

Say what is affected, how to reproduce it, and what an attacker gains. I aim to answer within 7 days, and to agree with you on when the fix and its advisory are published.

A defect in QNX's own code, such as its sample programs or the drivers in its board support package, is QNX's to fix: report it to QNX. GhostBoard keeps its fixes for QNX's code as patches in [`docs/upstream/`](docs/upstream) and [`src/bsp/`](src/bsp).

## What is exposed

GhostBoard is a test bench for a developer's computer. It runs QNX 8.0 in a QEMU virtual machine, and it is not meant for a device in the field or for a network other people can reach.

- **The web bench** is served by `ghostd` inside the virtual machine. It has no authentication: whoever reaches it can change every part and inject faults. `tools/ghost` forwards it, and the virtual machine's SSH port, to 127.0.0.1 on the host only. Do not forward either to another interface.
- **`ghostd`** needs root only to register `/dev/gpio/msg` and its name. Before its web server starts, it locks away root's abilities with `procmgr_ability()`, becomes uid and gid 1100, and checks that it cannot become root again ([`src/ghostd/sandbox.c`](src/ghostd/sandbox.c)). A message that crashes it, gives it back a privilege, or makes it read or write outside its own parts is a vulnerability.
- **The MCP server** ([`tools/ghost_mcp.py`](tools/ghost_mcp.py)) runs on the host and gives a coding agent the control `tools/ghost` has: start a board, set inputs, inject faults, read the bus log, and install and run programs from the repository on the virtual machine, as root there. It offers no general shell on the host, and it checks every name and argument it is given. Register it only with an agent you would let run code in that virtual machine.
- **The virtual machine's SSH key** is created by `tools/ghost up` in `.dev/`, which git ignores. It is for that virtual machine only.
- **Downloads.** [`tools/fetch-bsp.sh`](tools/fetch-bsp.sh) fetches the source of QNX's Raspberry Pi 4 drivers at a pinned commit and checks each file's SHA-256, and `make realchips` does the same for the recordings of physical chips. [`tools/fetch-third-party.sh`](tools/fetch-third-party.sh) checks out QNX's samples at pinned commits.

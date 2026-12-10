# GhostBoard for AI coding agents

`tools/ghost_mcp.py` exposes GhostBoard as tools over the Model Context Protocol (MCP). An AI coding agent can then test the QNX hardware code it writes, against virtual parts it is free to break. It uses only the Python standard library, talks only to the local target (`127.0.0.1`), and offers no general shell.

| Tool | What it does |
|---|---|
| `list_boards` | board files, and the programs installed on the target |
| `start_board` | start GhostBoard on QNX with a board file |
| `board_state` | every part: its address or pins, its state, any injected fault |
| `set_input` | change what a part senses (`climate.temp = 31.5`), or press a button |
| `inject_fault` | `unplugged`, `nack`, `bitflip`, `stuck`, `glitch` or `none`, with a rate and a seed |
| `read_bus_log` | the latest I2C/SPI transfers, as the virtual hardware saw them |
| `run_program` | run a program on QNX for a few seconds and return what it printed |
| `install_program` | copy a binary built with `qcc` in the repository to the target |
| `run_campaign` | grade programs under every fault (see [faults.md](faults.md)) |

## Use it

With the target up (`tools/ghost up && tools/ghost deploy`), any MCP client started in the repository picks up [`.mcp.json`](../.mcp.json). In Claude Code, for example, approve the `ghostboard` server when asked, then give a task:

> Write a QNX driver program for the TMP102 temperature sensor at 0x48 on I2C bus 1, using QNX's rpi_i2c library and the datasheet. Test it on the `chip-tmp102` board with GhostBoard, check the bus log, then make it robust: run the fault campaign on it and fix what fails.

The agent writes the C code and builds it with `qcc`. It installs the program, runs it, and compares what it printed with the value it set through `set_input`. When the two disagree, the bus log shows the register traffic, so it can see a wrong pointer write or a byte-order mistake. Then it injects faults and hardens the code until a NACK or a flipped bit is reported, not printed as a temperature.

## Why

You cannot let an agent experiment on real actuators: a wrong GPIO write can move a motor or energize a relay. Virtual parts can be broken freely, and every fault is reproducible from a seed. The agent gets the same feedback a developer gets on a bench with a logic analyser, without the bench.

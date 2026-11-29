# Adding a chip without writing C

Most I2C parts are a table of registers. GhostBoard's `chip` part reads that table from a text file, so adding a sensor you do not own takes about ten lines.

## 1. Read the datasheet's register map

You need, for each register: its address, size in bytes, whether it is read-only, its reset value, and for measurement registers how a real-world value turns into the number in the register.

## 2. Write `chips/<name>.chip`

```
chip MCP9808 digital temperature sensor
unit 2                       # bytes per register address (16-bit registers)
endian be                    # byte order inside a register
autoinc no                   # does the pointer advance during a burst read?
key temp -40 125 25 C        # an input you can move in the bench: name min max default unit
reg ambient  0x05 2 ro 0 from=temp mul=16 mask=0x1FFF
reg manuf_id 0x06 2 ro 0x0054
```

`reg <name> <addr> <bytes> <ro|rw|wo> <reset> [from=<key> mul=<f> add=<f> shift=<n> mask=<hex>]`

With `from=`, the register always holds `round(key * mul + add) << shift`, as two's complement, masked to the bits the datasheet gives it. The MCP9808 ambient register is 13 bits at 0.0625 C per count, so `mul=16 mask=0x1FFF`.

## 3. Put it on a board

```
chip name=temp addr=0x18 def=mcp9808
```

`def` names the file in `chips/`. `addr` is the 7-bit I2C address, `bus` defaults to 1.

## 4. Check it against the datasheet, not against itself

Add the examples from the datasheet to `tests/host/test_parts.c` (see `test_declarative_chips`). The MCP9808 datasheet says +25 C reads `0x0190`; the test asserts exactly that.

## What it does not cover

Devices driven by command streams rather than a register pointer (SHT3x, the HD44780 LCD) and SPI devices need a C model in `src/parts/`. Calibration maths (INA219 current, BMP280 compensation) is not modelled.

## Shipped chip files

| File | Part | Address | Source |
|---|---|---|---|
| `mcp9808.chip` | MCP9808 temperature | 0x18 | DS25095 |
| `tmp102.chip` | TMP102 temperature | 0x48 | SBOS397 |
| `ina219.chip` | INA219 voltage monitor (simplified) | 0x40 | SBOS448 |
| `mpu6050.chip` | MPU-6050 motion sensor | 0x68 | RM-MPU-6000A |

Unit tests cover MCP9808 (datasheet example), MPU-6050 and INA219 bus voltage. TMP102, INA219 and MPU-6050 register addresses and scale factors were cross-checked against Zephyr's driver headers (Apache-2.0; facts only, no code copied). TMP102 and INA219 reset values come from the datasheets and are not covered by tests.

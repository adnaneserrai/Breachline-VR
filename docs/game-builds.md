# Game builds

One `breachline.exe` runs on several builds of the game. Functions and read-only
data keep their addresses between the known builds. The writable data section moves
as one block, so a build is described by a single number: its data shift.

| | April 2020 (1.1.2.1279292) | February 2021 |
| --- | --- | --- |
| `MW2CR.exe` size | 14,803,528 bytes | 14,803,144 bytes |
| PE timestamp | `0x5EAB60CD` | `0x6023ED08` |
| Data section starts at | `0x140BE7000` | `0x140BE8000` |
| Data shift | `0` | `0x1000` |

All addresses in the source are those of the April 2020 build.

## Rules for new code

- Write a data address as `game_build::data(0x14...)`. `game::symbol` and
  `vr::h2::read_only_global` do it already. The result is not a compile-time
  constant: use `const`, not `constexpr`.
- Compare native code with `utils::hook_validation`. It accepts a 32-bit operand
  that differs by exactly the data shift, and nothing else.
- Never write bytes from the source that contain a data address. Compute the
  operand, or keep the bytes that are in memory.

## At startup

1. `game_build::identify` reads the PE headers. A listed timestamp gives the shift.
   For another build, the shift comes from its section table.
2. The loader checks that the file it maps has the same shift.
3. When the game has unpacked its code, `verify_code` in `main.cpp` compares blocks
   from different parts of the image. A mismatch stops the start with a message.
4. Each feature still checks its own signatures before it installs a hook.

An official executable can keep its code encrypted on disk, so step 3 cannot run on
the file in the launcher.

## What has been checked

The February 2021 addresses and signatures match those of the project named in
`NOTICE`, which targets that build. Signature comparison and detection have offline
tests in `tests/loader/game_build_tests.cpp`. We have played the April
2020 build in a headset. One player reported that the February 2021 build starts and
played part of a mission on it, with a Quest 3 over Virtual Desktop (VDXR).

## Adding a build

Add its timestamp and shift to `listed_builds` once somebody has played it. If the
code itself moved, the shift is not enough and `verify_code` refuses the build.

# Nabu Interactive Partition Tool (English CLI)

Files:
- `nabu-multiboot-interactive.sh`: Self-contained interactive script with embedded ARM64 static GPT tool (`nabu-gpt-fix`).
- `nabu-gpt-fix.c`: C source of the embedded GPT writer.

Run on Xiaomi Pad 5 (nabu) in TWRP recovery (or Android root shell), placed in `/tmp` (tmpfs):
```sh
cp nabu-multiboot-interactive.sh /tmp/nabu.sh
chmod 755 /tmp/nabu.sh
sh /tmp/nabu.sh
```

Interactive flow (all prompts in English):
1. Shows total disk capacity and available space for partitioning (after the fixed 11 GiB reserved start).
2. Prompts for `userdata` size (default `60` GB; binary GB = GiB = 1024 MiB; also accepts `M`/`T` suffixes).
3. Prompts for `hakios_system` size (default `10` GB).
4. Computes remaining space for `hakios_data` (all the rest up to GPT `last_usable`), prints the full layout and asks `y/n`.
5. On `y`, backs up GPT to `/tmp/hakios-gpt-backup/`, unmounts userdata, writes backup GPT first then primary GPT, and re-reads partition table.
On `n`, exits without touching anything.

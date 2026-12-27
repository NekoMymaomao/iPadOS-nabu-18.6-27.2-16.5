# Custom NABU Partition Tool

这是单独放置的自定义分区工具，不覆盖上游的 `tools/nabu-gpt.py` / `scripts/hakios-partition.sh`。

## 文件

- `nabu-gpt-fix.c`：GPT 写入工具源码（64 项 GPT，11 GiB 起始，`userdata` / `hakios_system` / `hakios_data` 布局）
- `nabu-multiboot-interactive.sh`：交互式分区脚本，内嵌 ARM64 静态 `nabu-gpt-fix` 二进制
- `README-EN.md`：原始英文说明

## 用法（TWRP 或 Android root）

```sh
cp nabu-multiboot-interactive.sh /tmp/nabu.sh
chmod 755 /tmp/nabu.sh
sh /tmp/nabu.sh
```

默认 `userdata` 60 GiB，`hakios_system` 固定 8 GiB（不再询问），`hakios_data` 占用剩余空间；写入前会备份 GPT 到 `/tmp/hakios-gpt-backup/`，需要确认 `y` 才写。

> 注意：这套脚本使用 27.2 / 18.6.2 的 `hakios_system` / `hakios_data` 分区布局，不是 16.5 的 45 GiB `nabu_system` 布局。

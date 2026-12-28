# 16.5 fusion on the 27.2 base

目标：拿 27.2 当底座，适配和融合 iPadOS 16.5（20F66），不再保留原版 16.5 的 xnu 构建/ADT/安装器。

## 为什么用 27.2 当底座

27.2 已经具备 nabu 需要的平台层：

- `devices/nabu/`：nabu 的 board.dts / soc.dtsi / metal.args
- `firmware/nabu/uefi/`：nabu 的 BootShim / UEFI / DTB
- `arch/arm64/boot/`：UEFI boot image、BootShim、菜单
- `kernel/` + `kernel/patches` + `kernel/overlay`：HakiOS 的新内核/驱动路线
- `darwin/userland/` + `components/`：HakiOS userland/驱动
- `scripts/` + `custom-partition`：27.2 的分区/刷入流程

因此不再需要从零把 HakiOS 新项目移植到 nabu；以 27.2 为底座，把 16.5 的系统内容融进来。

## 目标产物

```text
system16-ipad.apfs
UEFI-NABU.img
```

- `system16-ipad.apfs`：单一 system 镜像
  - 16.5 OS / SystemOS
  - HakiOS userland/驱动
  - `/fw` 固件
  - ID001-r23 NabuInit overlay（如果保留 ID）
- `UEFI-NABU.img`：修补后的 boot 镜像
  - 27.2 的 UEFI/BootShim + 菜单
  - 菜单：Android / Recovery / iPadOS
  - 不是 `fastboot boot` 临时启动

## 不再保留

- 16.5 原版 xnu 作为主线
- 16.5 ID001 安装器
- 临时 Recovery
- `root16-dsu.apfs`
- 45/60 GiB `nabu_system`
- 单独的复杂分区/刷入步骤

## 融合点

1. **系统镜像**：以 27.2 的 `mkimage26.py`/`root26-darwin.sh` 为骨架，改成 16.5 版本；输入 16.5 OS/SystemOS/ID overlay，输出单一 `system16-ipad.apfs`。
2. **用户态/驱动**：27.2 的 HakiOS userland/驱动保留；16.5 需要的用户态/补丁按需移植，不把 16.5 原版 xnu 带回来。
3. **内核兼容**：27.2 当前内核是 xnu-12377；16.5 系统是 20F66（xnu-8796 系）。先测试 27.2 内核启动 16.5 用户态；不兼容时只把 16.5 所需补丁移植进 27.2 内核，不恢复原版 16.5 xnu。
4. **BootShim/菜单**：保留 27.2 现有 HakiOS UEFI 菜单和充电、xnuloader/快速启动、格式化 iPadOS/重置数据、HAKIOS 开机等功能，只新增一个 Recovery 选项；并修补 boot 分区。
5. **分区**：27.2 的 `hakios_system`/`hakios_data` 布局；`hakios_system` 大小可调，按 16.5 系统镜像实际大小计算。

## 迁移路线

见 [MIGRATION.md](MIGRATION.md)：从 27.2 的 xnu 基线开始，逐项搬 HakiOS UEFI/loader/kernel/驱动/用户态，保留回退。

## 当前状态

- 分支：`165-fusion`（从 `27.2` 拉出）
- 已加 `165/scripts/import-165.sh`：Linux 下从 16.5 IPSW 提取 20F66-OS/SystemOS APFS。
- 已加 `165/scripts/build-system.sh` + `165/tools/mkimage16.py`：S0 单一 system 镜像构建器（16.5 OS/SystemOS + 16.5 bootstrap 容器叠加）。
- 尚未完成：实际 16.5 IPSW 输入、镜像构建测试、27.2 内核/16.5 用户态启动测试。

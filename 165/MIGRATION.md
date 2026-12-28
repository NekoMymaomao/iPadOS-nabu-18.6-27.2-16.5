# 从 xnu 基线慢慢搬到 HakiOS

原则：**不搞大爆炸式替换**。先固定 27.2 的 xnu/nabu 基线，再把 HakiOS 新项目的东西逐项搬过来；每一步都保留旧启动项/旧系统镜像作为回退。

## 迁移顺序

| 阶段 | 保留的旧东西 | 搬入的 HakiOS 东西 | 验收 |
|---|---|---|---|
| S0 | 27.2 xnu + nabu 驱动 + UEFI | 16.5 系统内容（OS/SystemOS/ID overlay） | 16.5 能启动；性能/兼容性对比 16.5 基线 |
| S1 | 27.2 内核/驱动 | 保留 HakiOS UEFI 现有菜单/功能，只新增 Recovery 选项 | Recovery 可进；原有 Android/HAKIOS/充电/xnuloader/格式化/关机不受损 |
| S2 | 27.2 xnu 启动项 | HakiOS loader/kernel（先最小启动，保留 27.2 回退项） | HakiOS 内核能起 16.5 用户态；不能起就回退 |
| S3 | 27.2 nabu 驱动 | 逐个搬 HakiOS 设备层驱动：CPU/thermal → 显示/触控 → UFS → GPU → 音频 → Wi-Fi/BT → USB/传感器 | 每个驱动单独测，不达基线不切 |
| S4 | 27.2 系统镜像 | HakiOS userland + 16.5 系统融合为单一 `system16-ipad.apfs` | 单一 system 镜像可启动；ID overlay 不丢 |
| S5 | 27.2 分区/安装脚本 | 修补 boot + 可调 `hakios_system` 分区，最终只交两个文件 | `system16-ipad.apfs` + `UEFI-NABU.img` 可直接用 |

## 为什么从 xnu 方向开始

- 27.2 的 xnu/nabu 驱动已经能在 nabu 上跑，是唯一可靠基线；
- 直接把 HakiOS 新项目全量搬过来，会同时改变内核、驱动、UEFI、用户态和启动链，出了问题无法定位；
- 一次只搬一个子系统，失败可以退回上一步。

## 内核版本注意

- 27.2 当前内核：xnu-12377.121.6；
- 16.5 系统：20F66（xnu-8796 系）；
- HakiOS 新项目：xnu-8796.121.2。

S2 先测试 HakiOS 内核能否启动 16.5 用户态；不能就把 16.5 需要的兼容补丁移植到 HakiOS 内核，**不恢复原版 16.5 xnu 作为最终主线**。

## 每步性能门槛

至少记录：

- 启动到 SpringBoard 时间
- SpringBoard/设置滚动帧率、触控延迟
- Metal/GPU 场景
- Wi-Fi/蓝牙/USB/音频
- APFS 读写/Data 挂载
- 待机功耗/温度
- Apple ID/ID overlay（如保留）
- panic/crash 次数

不达基线就停在当前阶段，不回退到“大爆炸”方案。

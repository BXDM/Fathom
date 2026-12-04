#!/usr/bin/env bash
# 长期授权：为指定 exFAT 分区生成 udev 规则，每次插上都给指定用户加只读 ACL（原生 exFAT 扫描用）。
#   sudo bash tools/exfat-udev.sh install   <分区 UUID> <磁盘序列号> [用户]
#   sudo bash tools/exfat-udev.sh uninstall <分区 UUID> <磁盘序列号> [用户]
# 规则同时匹配：块设备分区、文件系统 exfat、分区 UUID、磁盘序列号（ID_SERIAL_SHORT）。只给 r，不改 disk 组。
# 没有授权时 Fathom 自动回退到普通扫描，不影响使用。
set -euo pipefail
action=${1:?install|uninstall}; uuid=${2:?分区 UUID}; serial=${3:?磁盘序列号}; user=${4:-${SUDO_USER:-}}
[ -n "$user" ] && id "$user" >/dev/null || { echo "用户无效：$user"; exit 2; }
[[ "$uuid" =~ ^[0-9A-Fa-f-]+$ && "$serial" =~ ^[0-9A-Za-z_.-]+$ ]] || { echo "UUID / 序列号格式不对"; exit 2; }
rule=/etc/udev/rules.d/71-fathom-exfat-$uuid.rules
case $action in
  install)
    cat > "$rule" <<RULE
# Fathom 原生 exFAT 扫描：只给 $user 对这一个分区的只读 ACL（tools/exfat-udev.sh 生成）
ACTION=="add|change", SUBSYSTEM=="block", ENV{DEVTYPE}=="partition", ENV{ID_FS_TYPE}=="exfat", ENV{ID_FS_UUID}=="$uuid", ENV{ID_SERIAL_SHORT}=="$serial", RUN+="/usr/bin/setfacl -m u:$user:r \$env{DEVNAME}"
RULE
    chmod 644 "$rule"
    udevadm control --reload
    if dev=$(readlink -f "/dev/disk/by-uuid/$uuid" 2>/dev/null) && [ -b "$dev" ]; then
      udevadm trigger --action=change --sysname-match="$(basename "$dev")" --settle
      getfacl -p "$dev" 2>/dev/null | grep -E "^user"
    fi
    echo "已安装：$rule"
    ;;
  uninstall)
    rm -f "$rule"
    udevadm control --reload
    if dev=$(readlink -f "/dev/disk/by-uuid/$uuid" 2>/dev/null) && [ -b "$dev" ]; then setfacl -x "u:$user" "$dev" || true; fi
    echo "已卸载：$rule"
    ;;
  *) echo "install|uninstall"; exit 2 ;;
esac

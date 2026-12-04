#!/usr/bin/env bash
# 给指定 exFAT 分区加 / 撤销某个用户的只读 ACL（原生 exFAT 扫描实验用）。
#   sudo bash tools/exfat-acl.sh grant  <分区 UUID> <磁盘序列号> [用户]
#   sudo bash tools/exfat-acl.sh revoke <分区 UUID> <磁盘序列号> [用户]
# 只匹配 UUID 与序列号都对上的那一个分区；只给 r（读），不给写；不改 disk 组。
# ACL 挂在当前设备节点上，拔盘或重启后自动消失；验证完请主动 revoke。
set -euo pipefail
action=${1:?grant|revoke}; uuid=${2:?分区 UUID}; serial=${3:?磁盘序列号}; user=${4:-${SUDO_USER:-}}
[ -n "$user" ] || { echo "需要指定用户"; exit 2; }
dev=$(readlink -f "/dev/disk/by-uuid/$uuid") || { echo "找不到 UUID $uuid"; exit 1; }
[ -b "$dev" ] || { echo "$dev 不是块设备"; exit 1; }
[ "$(lsblk -no FSTYPE "$dev")" = exfat ] || { echo "$dev 不是 exFAT"; exit 1; }
disk=/dev/$(lsblk -no PKNAME "$dev")
[ "$(lsblk -dno SERIAL "$disk")" = "$serial" ] || { echo "$disk 序列号不符，拒绝操作"; exit 1; }
case $action in
  grant) setfacl -m "u:$user:r" "$dev" ;;
  revoke) setfacl -x "u:$user" "$dev" ;;
  *) echo "grant|revoke"; exit 2 ;;
esac
echo "$action：$dev（UUID $uuid，序列号 $serial，用户 $user）"
getfacl -p "$dev" 2>/dev/null | grep -E "^(user|group|other)"

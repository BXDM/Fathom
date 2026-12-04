"""对比两份 exfat_check 的 dump（原生 vs POSIX）：路径集合、类型、逻辑大小、实际占用、修改时间逐项核对。

用法：python3 -I tools/exfat_compare.py native.tsv posix.tsv
"""
import sys


def load(p):
    out = {}
    with open(p, encoding="utf-8", errors="surrogateescape") as f:
        for line in f:
            path, kind, size, alloc, mtime = line.rstrip("\n").rsplit("\t", 4)
            out[path] = (kind, int(size), int(alloc), int(mtime))
    return out


a, b = load(sys.argv[1]), load(sys.argv[2])
only_a = sorted(set(a) - set(b))
only_b = sorted(set(b) - set(a))
diff = {"类型": [], "逻辑大小": [], "实际占用": [], "修改时间": []}
for p in set(a) & set(b):
    x, y = a[p], b[p]
    for i, k in enumerate(diff):
        if x[i] != y[i]:
            diff[k].append((p, x[i], y[i]))
print(f"原生 {len(a)} 项，POSIX {len(b)} 项，共同 {len(set(a) & set(b))} 项")
print(f"只在原生：{len(only_a)}", *only_a[:5], sep="\n  ")
print(f"只在 POSIX：{len(only_b)}", *only_b[:5], sep="\n  ")
for k, v in diff.items():
    print(f"{k}不一致：{len(v)}", *[f"{p}: {x} vs {y}" for p, x, y in sorted(v)[:5]], sep="\n  ")
ok = not only_a and not only_b and not any(diff.values())
print("结果：完全一致" if ok else "结果：有差异")
sys.exit(0 if ok else 1)

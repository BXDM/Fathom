// 用途分类规则：查看内置规则（只读，可被覆盖）、增删改自定义规则；保存后后端立即重新分类，无需重扫。
import { DeleteOutlined, EditOutlined } from "@ant-design/icons";
import { Drawer, Input, Select } from "antd";
import { useEffect, useMemo, useState } from "react";
import { api, type RuleDef, type RuleKind } from "../api";
import { notifyMsg } from "../state/actions";
import { setState, useStore } from "../state/store";
import { catColor, CATS, formatBytes, formatCount, KIND_LABEL } from "../theme/tokens";

const KINDS: RuleKind[] = ["dirName", "pathPrefix", "ext", "nameGlob"];
const PLACEHOLDER: Record<RuleKind, string> = {
  dirName: "如 Library|Temp（目录名，| 分隔多个）",
  pathPrefix: "如 Users\\%USER%\\.cache\\huggingface",
  ext: "如 blend|psd（不含点）",
  nameGlob: "如 *.bak 或 ~$*",
};
type Draft = { id?: string; name: string; kind: RuleKind; pattern: string; category: string };
const empty = (): Draft => ({ name: "", kind: "dirName", pattern: "", category: "build" });

export default function RulesDrawer() {
  const mode = useStore((s) => s.mode);
  const draftIn = useStore((s) => s.rulesDraft);
  const hasResult = useStore((s) => !!s.summary?.result);
  const clsGen = useStore((s) => s.clsGen);
  const [rules, setRules] = useState<RuleDef[]>([]);
  const [draft, setDraft] = useState<Draft>(() => (draftIn ? { ...empty(), ...draftIn, name: `自定义：${draftIn.pattern}` } : empty()));
  const [preview, setPreview] = useState<{ alloc: number; files: number; dirs: number } | null>(null);
  const [saving, setSaving] = useState(false);

  useEffect(() => { api.rules().then((r) => setRules(r.rules)).catch(() => {}); }, [clsGen]);
  useEffect(() => () => setState({ rulesDraft: undefined }), []);

  // 预览命中量（防抖）
  useEffect(() => {
    setPreview(null);
    if (!hasResult || !draft.pattern.trim()) return;
    const t = setTimeout(() => {
      api.previewRule({ name: draft.name || "预览", kind: draft.kind, pattern: draft.pattern.trim(), category: draft.category })
        .then(setPreview).catch(() => setPreview(null));
    }, 350);
    return () => clearTimeout(t);
  }, [draft.kind, draft.pattern, draft.category, draft.name, hasResult]);

  const custom = useMemo(() => rules.filter((r) => !r.builtin), [rules]);
  const builtin = useMemo(() => rules.filter((r) => r.builtin), [rules]);

  const save = async (next: Draft[]) => {
    setSaving(true);
    try {
      const r = await api.saveRules(next.map((d, i) => ({ id: d.id ?? `custom:${i + 1}`, name: d.name, kind: d.kind, pattern: d.pattern, category: d.category })));
      setRules(r.rules);
      notifyMsg("success", `已保存，重新分类用时 ${r.ms} ms`);
      return true;
    } catch (e) {
      notifyMsg("error", (e as Error).message);
      return false;
    } finally {
      setSaving(false);
    }
  };
  const asDraft = (r: RuleDef): Draft => ({ id: r.id, name: r.name, kind: r.kind, pattern: r.pattern, category: r.category });
  const submit = async () => {
    const d = { ...draft, name: draft.name.trim() || `自定义：${draft.pattern.trim()}`, pattern: draft.pattern.trim() };
    const list = custom.map(asDraft);
    const idx = d.id ? list.findIndex((x) => x.id === d.id) : -1;
    if (idx >= 0) list[idx] = d; else list.unshift({ ...d, id: undefined });
    if (await save(list)) setDraft(empty());
  };

  const row = (r: RuleDef, editable: boolean) => (
    <div className="rule-row" key={r.id}>
      <span style={{ display: "flex", gap: 7, alignItems: "center", minWidth: 0 }}>
        <span className="dot" style={{ background: catColor(r.category, mode) }} />
        <span className="ell">{r.name}</span>
      </span>
      <span className="hits num">
        <span title={`${formatCount(r.files)} 个文件 · 直接命中 ${formatCount(r.dirs)} 个目录`}>{r.alloc ? formatBytes(r.alloc) : "—"}</span>
        {editable && (
          <>
            <button className="icon-btn" style={{ width: 24, height: 24 }} title="编辑" onClick={() => setDraft(asDraft(r))}><EditOutlined /></button>
            <button className="icon-btn" style={{ width: 24, height: 24 }} title="删除" disabled={saving} onClick={() => save(custom.filter((x) => x.id !== r.id).map(asDraft))}><DeleteOutlined /></button>
          </>
        )}
      </span>
      <span className="meta"><span className="chip">{KIND_LABEL[r.kind]}</span><span className="mono ell" title={r.pattern}>{r.pattern}</span></span>
    </div>
  );

  return (
    <Drawer
      open
      width={480}
      className="rules-drawer"
      onClose={() => setState({ rulesOpen: false })}
      title={<div><div>用途分类规则</div><div className="drawer-sub">自定义规则优先于内置规则 · 保存后立即重新分类，无需重扫</div></div>}
    >
      <div>
        <div className="sec-title"><span>{draft.id ? "编辑自定义规则" : "新增自定义规则"}</span></div>
        <div className="rule-form">
          <span className="t2">匹配方式</span>
          <div className="seg sm">
            {KINDS.map((k) => <button key={k} className={draft.kind === k ? "on" : ""} onClick={() => setDraft({ ...draft, kind: k })}>{KIND_LABEL[k]}</button>)}
          </div>
          <span className="t2">模式</span>
          <Input size="small" className="mono" value={draft.pattern} placeholder={PLACEHOLDER[draft.kind]} onChange={(e) => setDraft({ ...draft, pattern: e.target.value })} />
          <span className="t2">归为</span>
          <Select
            size="small"
            value={draft.category}
            onChange={(v) => setDraft({ ...draft, category: v })}
            options={CATS.map((c) => ({ value: c.key, label: <span style={{ display: "flex", gap: 7, alignItems: "center" }}><span className="dot" style={{ background: c[mode] }} />{c.label}</span> }))}
          />
          <span className="t2">名称</span>
          <Input size="small" value={draft.name} placeholder="可选，用于在检查器里说明依据" onChange={(e) => setDraft({ ...draft, name: e.target.value })} />
          <span className="t2">预览</span>
          <span className="num">
            {!hasResult ? <span className="t3">扫描后可预览命中量</span> : !draft.pattern.trim() ? <span className="t3">输入模式后预览</span> : preview
              ? <>命中 <b>{formatCount(preview.dirs)}</b> 个目录 · <b>{formatBytes(preview.alloc)}</b> · {formatCount(preview.files)} 个文件</>
              : <span className="t3">计算中…</span>}
          </span>
          <span />
          <div style={{ display: "flex", gap: 8 }}>
            <button className="btn sm primary" disabled={!draft.pattern.trim() || saving} onClick={submit}>{draft.id ? "保存修改" : "保存并重新分类"}</button>
            {(draft.id || draft.pattern) && <button className="btn sm ghost" onClick={() => setDraft(empty())}>取消</button>}
          </div>
        </div>
      </div>
      <div>
        <div className="sec-title"><span>自定义规则（{custom.length}）</span></div>
        {custom.length ? custom.map((r) => row(r, true)) : <p className="note" style={{ padding: "0 10px" }}>还没有自定义规则。</p>}
      </div>
      <div>
        <div className="sec-title"><span>内置规则（{builtin.length}）</span><span>只读，可被自定义规则覆盖</span></div>
        {builtin.map((r) => row(r, false))}
      </div>
      <p className="note">分类只描述文件“是什么用途”，不会判定为可删除的垃圾文件；无法判断的文件归为“未分类”。自定义规则保存在 %LOCALAPPDATA%\Fathom\rules.json。</p>
    </Drawer>
  );
}

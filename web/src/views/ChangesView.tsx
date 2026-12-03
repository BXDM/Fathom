// 空间变化：计划于 v0.2 后续版本提供（快照、差异对比、增长趋势）。此处为设计好的空状态。
export default function ChangesView() {
  return (
    <main className="view changes">
      <div className="empty">
        <svg width="148" height="92" viewBox="0 0 148 92" fill="none" aria-hidden>
          <rect x="8" y="14" width="64" height="64" rx="6" fill="var(--ds-surface3)" />
          <rect x="16" y="22" width="26" height="48" rx="2" fill="var(--ds-accent)" opacity=".55" />
          <rect x="45" y="22" width="19" height="22" rx="2" fill="var(--ds-accent)" opacity=".3" />
          <rect x="45" y="47" width="19" height="23" rx="2" fill="var(--ds-accent)" opacity=".2" />
          <rect x="76" y="14" width="64" height="64" rx="6" fill="var(--ds-surface3)" />
          <rect x="84" y="22" width="30" height="48" rx="2" fill="var(--ds-accent)" opacity=".55" />
          <rect x="117" y="22" width="15" height="14" rx="2" fill="var(--ds-danger)" opacity=".7" />
          <rect x="117" y="39" width="15" height="31" rx="2" fill="var(--ds-accent)" opacity=".25" />
          <path d="M68 46h12" stroke="var(--ds-text3)" strokeWidth="1.5" strokeDasharray="2 3" />
        </svg>
        <span className="badge">计划于 v0.2 后续版本提供</span>
        <h2>空间变化</h2>
        <p>保存扫描快照，对比两次扫描之间新增、删除和增长最快的目录，找出空间是在什么时候、被谁占用的。</p>
        <div className="feat">
          <div><b>扫描快照</b>每次扫描后可保存精简索引，本地存储。</div>
          <div><b>差异对比</b>任选两次快照，按目录列出增减量。</div>
          <div><b>增长趋势</b>追踪关注目录的容量随时间变化。</div>
        </div>
      </div>
    </main>
  );
}

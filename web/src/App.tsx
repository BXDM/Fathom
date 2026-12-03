import { App as AntApp, ConfigProvider, theme as antTheme } from "antd";
import zhCN from "antd/locale/zh_CN";
import { lazy, Suspense, useEffect, useMemo } from "react";
import { NodeMenuProvider } from "./components/NodeMenu";
import { ScanStrip } from "./components/ScanStrip";
import { StatusBar } from "./components/StatusBar";
import { TopBar } from "./components/TopBar";
import { useIsMobile } from "./mobile/useIsMobile";
import { connectEvents, setNotifier } from "./state/actions";
import { useStore } from "./state/store";
import { FONT_UI, PALETTES } from "./theme/tokens";
import { BrowseView } from "./views/BrowseView";

const AnalysisView = lazy(() => import("./views/AnalysisView"));
const ChangesView = lazy(() => import("./views/ChangesView"));
const RulesDrawer = lazy(() => import("./components/RulesDrawer"));
const MobileApp = lazy(() => import("./mobile/MobileApp"));

function Notifier() {
  const { message } = AntApp.useApp();
  useEffect(() => {
    setNotifier((kind, text) => message.open({ type: kind, content: text, duration: kind === "error" || kind === "warning" ? 6 : 2.5 }));
  }, [message]);
  return null;
}

export default function App() {
  const mode = useStore((s) => s.mode);
  const view = useStore((s) => s.view);
  const scanning = useStore((s) => s.summary?.state === "scanning");
  const rulesOpen = useStore((s) => s.rulesOpen);
  const p = PALETTES[mode];
  const mobile = useIsMobile();

  useEffect(() => connectEvents(), []);

  // CSS 变量与 antd 主题出自同一份令牌
  useEffect(() => {
    const root = document.documentElement;
    root.dataset.theme = mode;
    for (const [k, v] of Object.entries(p)) if (typeof v === "string") root.style.setProperty(`--ds-${k}`, v);
  }, [mode, p]);

  const themeConfig = useMemo(
    () => ({
      algorithm: mode === "dark" ? antTheme.darkAlgorithm : antTheme.defaultAlgorithm,
      token: {
        colorPrimary: p.accent,
        colorInfo: p.accent,
        colorSuccess: p.ok,
        colorWarning: p.warn,
        colorError: p.danger,
        colorBgLayout: p.bg,
        colorBgContainer: p.surface,
        colorBgElevated: mode === "dark" ? "#1A1E26" : "#FFFFFF",
        colorBorder: p.line2,
        colorBorderSecondary: p.line,
        colorText: p.text,
        colorTextSecondary: p.text2,
        colorTextTertiary: p.text3,
        colorFillSecondary: p.surface3,
        fontFamily: FONT_UI,
        fontSize: 13,
        borderRadius: 6,
        borderRadiusLG: 8,
        controlHeight: 28,
        controlOutline: p.accentSoft,
        boxShadowSecondary: mode === "dark" ? "0 12px 32px rgba(0,0,0,.55)" : "0 10px 30px rgba(16,20,32,.12), 0 2px 6px rgba(16,20,32,.06)",
        motionDurationMid: "0.12s",
      },
      components: {
        Table: { headerBg: p.surface2, rowHoverBg: p.hover, rowSelectedBg: p.accentSoft, cellPaddingBlockSM: 0, borderColor: p.line },
        Select: { optionSelectedBg: p.accentSoft, selectorBg: p.surface3 },
        Drawer: { colorBgElevated: p.surface },
        Dropdown: { controlItemBgHover: p.hover },
        Input: { activeShadow: `0 0 0 2px ${p.accentSoft}` },
      },
    }),
    [mode, p],
  );

  return (
    <ConfigProvider locale={zhCN} theme={themeConfig}>
      <AntApp>
        <Notifier />
        {mobile ? (
          <Suspense fallback={null}><MobileApp /></Suspense>
        ) : (
          <NodeMenuProvider>
            <div className="app">
              <TopBar />
              {scanning && <ScanStrip />}
              {view === "browse" && <BrowseView />}
              <Suspense fallback={<main className="view" />}>
                {view === "analysis" && <AnalysisView />}
                {view === "changes" && <ChangesView />}
              </Suspense>
              <StatusBar />
            </div>
            <Suspense fallback={null}>{rulesOpen && <RulesDrawer />}</Suspense>
          </NodeMenuProvider>
        )}
      </AntApp>
    </ConfigProvider>
  );
}

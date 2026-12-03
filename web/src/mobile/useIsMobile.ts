// 手机界面的判定：窄屏，或触屏且不宽于平板横屏
import { useEffect, useState } from "react";

const QUERY = "(max-width: 760px), (pointer: coarse) and (max-width: 1100px)";

export function useIsMobile() {
  const [m, setM] = useState(() => matchMedia(QUERY).matches);
  useEffect(() => {
    const mq = matchMedia(QUERY);
    const on = () => setM(mq.matches);
    mq.addEventListener("change", on);
    return () => mq.removeEventListener("change", on);
  }, []);
  return m;
}

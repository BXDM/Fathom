// 开发期调试开关：localStorage["ds.debug"] = "nosci,notm"
const f = (localStorage.getItem("ds.debug") ?? "").split(",");
export const DEBUG_NO_SCI = f.includes("nosci");
export const DEBUG_NO_TREEMAP = f.includes("notm");
export const DEBUG_OFF = f;

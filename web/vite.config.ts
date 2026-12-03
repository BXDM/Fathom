import { defineConfig } from "vite";
import react from "@vitejs/plugin-react";

// 开发：Fathom.exe --port 7878 --token dev --no-browser 作为后端
export default defineConfig({
  plugins: [react()],
  base: "./",  // 相对路径：既能在根路径运行，也能挂在反向代理的子路径下
  build: {
    outDir: "dist",
    assetsDir: "assets",
    chunkSizeWarningLimit: 4096,
    sourcemap: false,
  },
  server: {
    port: 5173,
    proxy: {
      "/api": {
        target: "http://127.0.0.1:7878",
        changeOrigin: true,
        configure: (proxy) => {
          // 后端校验 Origin；开发代理去掉浏览器的 Origin
          proxy.on("proxyReq", (req) => req.removeHeader("origin"));
        },
      },
    },
  },
});

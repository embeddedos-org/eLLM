import { defineConfig } from "vite";
import { crx } from "@crxjs/vite-plugin";
import manifest from "./manifest.json";

// Bundle the extension via @crxjs/vite-plugin so manifest paths get
// rewritten to the dist/ output filenames + the dev-server reload
// machinery is wired up automatically when running `vite`.
//
// `vite build --mode firefox` builds for Firefox, which has no service
// workers for extensions and runs background.scripts instead.
export default defineConfig(({ mode }) => ({
    plugins: [
        mode === "firefox"
            // @ts-ignore — manifest type narrowing
            ? crx({
                manifest: {
                    ...manifest,
                    background: {
                        scripts: [manifest.background.service_worker],
                        type: "module",
                    },
                },
                browser: "firefox",
            })
            // @ts-ignore — manifest type narrowing
            : crx({ manifest })
    ],
    build: {
        outDir: mode === "firefox" ? "dist-firefox" : "dist",
        emptyOutDir: true,
        rollupOptions: {
            // Keep individual entries; the extension can't be a single
            // bundled file because MV3 enforces separate background
            // worker / popup / options scripts.
            input: {
                background: "src/background.ts",
                popup:      "src/popup.html",
                options:    "src/options.html"
            }
        }
    }
}));

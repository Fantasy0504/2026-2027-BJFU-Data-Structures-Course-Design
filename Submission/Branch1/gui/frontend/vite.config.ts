import tailwindcss from '@tailwindcss/vite'
import react from '@vitejs/plugin-react'
import { defineConfig, loadEnv } from 'vite'

export default defineConfig(({ mode }) => {
  const env = loadEnv(mode, false, 'GUI_')
  const requestedBase = env.GUI_BASE_PATH || '/'
  const base = requestedBase.endsWith('/') ? requestedBase : `${requestedBase}/`
  if (!/^\/(?:[A-Za-z0-9_-]+\/)*$/.test(base)) {
    throw new Error('GUI_BASE_PATH must be an absolute URL path, such as /stock-analytics/')
  }
  const dependencyLicenses = 'assets/frontend-licenses.txt'
  return {
    plugins: [react(), tailwindcss()],
    envDir: false,
    base,
    define: { 'import.meta.env.GUI_PUBLIC_DEMO': JSON.stringify(env.GUI_PUBLIC_DEMO === '1') },
    build: {
      license: { fileName: dependencyLicenses },
      rolldownOptions: {
        output: {
          postBanner: `/* See ${base}${dependencyLicenses} for bundled dependency licenses. */`,
          // The standalone server rejects URL escapes, including encoded Chinese filenames.
          assetFileNames: ({ names }) => names.some((name) => /(?:CMakeLists\.txt|\.(?:asc|cpp|h|hpp|sh))$/.test(name))
            ? 'assets/course-source-[hash].txt'
            : 'assets/[name]-[hash][extname]',
        },
      },
    },
    server: {
      host: '127.0.0.1',
      port: 5173,
      strictPort: true,
      proxy: {
        [`${base}api`]: {
          target: `http://127.0.0.1:${env.GUI_BACKEND_PORT || '8080'}`,
          changeOrigin: false,
          rewrite: (path) => path.slice(base.length - 1),
        },
      },
    },
  }
})

const basePath = import.meta.env.BASE_URL.slice(0, -1)

export const publicDemo = import.meta.env.GUI_PUBLIC_DEMO === true

export function appUrl(path: string) {
  return `${basePath}${path}`
}

export function appPathname(pathname: string) {
  if (pathname === basePath) return '/'
  return pathname.startsWith(`${basePath}/`) ? pathname.slice(basePath.length) : pathname
}

export function chartStyle(element: HTMLElement) {
  const style = getComputedStyle(element)
  const background = style.getPropertyValue('--background').trim()
  const foreground = style.getPropertyValue('--foreground').trim()
  const accent = style.getPropertyValue('--accent').trim()
  const textStyle = { fontFamily: style.fontFamily, fontWeight: 400, color: foreground }

  return {
    background, foreground, accent, textStyle,
    tooltip: {
      renderMode: 'richText' as const,
      confine: true,
      backgroundColor: background,
      borderColor: foreground,
      borderRadius: 0,
      shadowBlur: 0,
      shadowOffsetX: 0,
      shadowOffsetY: 0,
      textStyle: { ...textStyle, fontSize: 12 },
    },
  }
}

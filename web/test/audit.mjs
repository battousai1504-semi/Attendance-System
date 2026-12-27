// Finds text and buttons too small, too pale or cut off for older eyes
// (docs/SPECIFICATION.md 3.1). Returns a list of faults.
export const audit = `(() => {
  const light = (color) => {
    const v = color.match(/[\\d.]+/g).slice(0, 3).map((x) => { x /= 255; return x <= .03928 ? x / 12.92 : ((x + .055) / 1.055) ** 2.4; });
    return .2126 * v[0] + .7152 * v[1] + .0722 * v[2];
  };
  const behind = (node) => {
    for (; node; node = node.parentElement) {
      const color = getComputedStyle(node).backgroundColor;
      if (color !== 'rgba(0, 0, 0, 0)') return color;
    }
    return 'rgb(255,255,255)';
  };
  const faults = [];
  document.querySelectorAll('body *').forEach((node) => {
    if (!node.getClientRects().length || /^(SCRIPT|STYLE)$/.test(node.tagName)) return;
    const style = getComputedStyle(node), text = (node.innerText || '').slice(0, 30);
    if ([...node.childNodes].some((n) => n.nodeType === 3 && n.data.trim())) {
      if (parseFloat(style.fontSize) < 19.9) faults.push('small text ' + style.fontSize + ': ' + text);
      const a = light(style.color), b = light(behind(node)), ratio = (Math.max(a, b) + .05) / (Math.min(a, b) + .05);
      if (ratio < 7 && !node.disabled) faults.push('pale ' + ratio.toFixed(1) + ': ' + text);
    }
    if (/^(BUTTON|A|SUMMARY)$/.test(node.tagName) && node.offsetHeight < 63.5) faults.push('low button ' + node.offsetHeight + ': ' + text);
    if (node.clientWidth && node.scrollWidth > node.clientWidth + 1) faults.push('cut: ' + text);
  });
  if (document.documentElement.scrollWidth > innerWidth) faults.push('scrolls sideways');
  return faults;
})()`;

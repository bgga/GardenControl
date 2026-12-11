// Applies the stored theme before React renders (no inline script: CSP script-src 'self').
const t = localStorage.getItem("gc-theme") ?? "system";
const dark = t === "dark" || (t === "system" && matchMedia("(prefers-color-scheme: dark)").matches);
document.documentElement.classList.toggle("dark", dark);

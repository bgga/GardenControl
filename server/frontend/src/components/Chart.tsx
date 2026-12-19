import { useEffect, useRef } from "react";
import * as echarts from "echarts/core";
import { BarChart, LineChart } from "echarts/charts";
import { GridComponent, LegendComponent, MarkAreaComponent, TooltipComponent, DatasetComponent } from "echarts/components";
import { CanvasRenderer } from "echarts/renderers";
import type { EChartsOption } from "echarts";

echarts.use([BarChart, LineChart, GridComponent, LegendComponent, MarkAreaComponent, TooltipComponent, DatasetComponent, CanvasRenderer]);

/** A theme token as rgb(): ECharts derives hover shades from colours and does not parse oklch(). */
function token(name: string, fallback: string): string {
  const v = getComputedStyle(document.documentElement).getPropertyValue(name).trim();
  if (!v) return fallback;
  const c = document.createElement("canvas").getContext("2d");
  if (!c) return v;
  c.fillStyle = v;
  c.fillRect(0, 0, 1, 1);
  const [r, g, b] = c.getImageData(0, 0, 1, 1).data;
  return `rgb(${r},${g},${b})`;
}

type Obj = Record<string, unknown>;
const isObj = (v: unknown): v is Obj => !!v && typeof v === "object" && !Array.isArray(v);
/** Page options refine the theme instead of replacing whole sections (axes, tooltip). */
function merge(base: Obj, over: Obj): Obj {
  const out: Obj = { ...base };
  for (const [k, v] of Object.entries(over)) out[k] = isObj(v) && isObj(base[k]) ? merge(base[k] as Obj, v) : v;
  return out;
}

/**
 * Apache ECharts (tree-shaken) styled from the current theme: recessive dashed grid, muted axis text, card-coloured
 * tooltip, rounded thin bars. One value axis per chart (no dual axes). Re-themes when light/dark changes.
 */
export function Chart({ option, height = 260, label, series = 1 }: { option: EChartsOption; height?: number; label: string; series?: 1 | 2 | 3 }) {
  const el = useRef<HTMLDivElement>(null);
  const chart = useRef<echarts.ECharts | null>(null);
  const opt = useRef(option);
  opt.current = option;
  const first = useRef(series);
  first.current = series;
  useEffect(() => {
    if (!el.current) return;
    chart.current = echarts.init(el.current, undefined, { renderer: "canvas" });
    const ro = new ResizeObserver(() => chart.current?.resize());
    ro.observe(el.current);
    const mo = new MutationObserver(() => render());
    mo.observe(document.documentElement, { attributes: true, attributeFilter: ["class"] });
    return () => {
      ro.disconnect();
      mo.disconnect();
      chart.current?.dispose();
    };
  }, []);
  const render = () => {
    const fg = token("--muted-foreground", "#666");
    const grid = token("--border", "#ddd");
    const font = getComputedStyle(document.body).fontFamily;
    const theme: Obj = {
        textStyle: { color: fg, fontFamily: font },
        // Fixed order per measure: watering time = chart-1 (green), water volume = chart-2 (blue), sensor value = chart-3.
        color: [[token("--chart-1", "#007e4c")], [token("--chart-2", "#0079ba")], [token("--chart-3", "#bb2d8c")]][first.current - 1],
        grid: { left: 8, right: 12, top: 16, bottom: 4, outerBoundsMode: "same", outerBoundsContain: "axisLabel" },
        tooltip: {
          trigger: "axis",
          axisPointer: { type: "shadow", shadowStyle: { color: "rgba(127,127,127,0.08)" } },
          backgroundColor: token("--card", "#fff"),
          borderColor: grid,
          textStyle: { color: token("--foreground", "#111"), fontFamily: font, fontSize: 12 },
          extraCssText: "border-radius:10px;box-shadow:0 8px 24px -8px rgba(0,0,0,.25);",
        },
        xAxis: { axisLine: { lineStyle: { color: grid } }, axisTick: { show: false }, axisLabel: { color: fg, hideOverlap: true } },
        yAxis: { splitLine: { lineStyle: { color: grid, type: "dashed" } }, axisLabel: { color: fg } },
    };
    const full = merge(theme, opt.current as Obj);
    // Marked areas are periods of watering on every chart.
    const area = { itemStyle: { color: token("--water", "#0079ba"), opacity: 0.16 } };
    if (Array.isArray(full.series)) full.series = full.series.map((s: Obj) => (isObj(s.markArea) ? { ...s, markArea: { ...area, ...s.markArea } } : s));
    chart.current?.setOption(full as EChartsOption, true);
  };
  useEffect(render, [option]);
  return <div ref={el} role="img" aria-label={label} style={{ height }} className="w-full" />;
}

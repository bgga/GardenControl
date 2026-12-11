import { useEffect, useRef } from "react";
import * as echarts from "echarts/core";
import { BarChart, LineChart } from "echarts/charts";
import { GridComponent, LegendComponent, TooltipComponent, DatasetComponent } from "echarts/components";
import { CanvasRenderer } from "echarts/renderers";
import type { EChartsOption } from "echarts";

echarts.use([BarChart, LineChart, GridComponent, LegendComponent, TooltipComponent, DatasetComponent, CanvasRenderer]);

function css(name: string) {
  return getComputedStyle(document.documentElement).getPropertyValue(name).trim();
}

/** Apache ECharts (tree-shaken) with colours taken from the current theme. */
export function Chart({ option, height = 280, label }: { option: EChartsOption; height?: number; label: string }) {
  const el = useRef<HTMLDivElement>(null);
  const chart = useRef<echarts.ECharts | null>(null);
  useEffect(() => {
    if (!el.current) return;
    chart.current = echarts.init(el.current, undefined, { renderer: "canvas" });
    const ro = new ResizeObserver(() => chart.current?.resize());
    ro.observe(el.current);
    return () => {
      ro.disconnect();
      chart.current?.dispose();
    };
  }, []);
  useEffect(() => {
    const fg = css("--muted-foreground") || "#666";
    const grid = css("--border") || "#ddd";
    chart.current?.setOption(
      {
        textStyle: { color: fg },
        color: [css("--primary"), css("--info"), css("--warning"), css("--destructive")],
        grid: { left: 48, right: 16, top: 36, bottom: 28 },
        tooltip: { trigger: "axis" },
        legend: { top: 0, textStyle: { color: fg } },
        xAxis: { axisLine: { lineStyle: { color: grid } }, axisLabel: { color: fg } },
        yAxis: { splitLine: { lineStyle: { color: grid } }, axisLabel: { color: fg } },
        ...option,
      } as EChartsOption,
      true,
    );
  }, [option]);
  return <div ref={el} role="img" aria-label={label} style={{ height }} className="w-full" />;
}

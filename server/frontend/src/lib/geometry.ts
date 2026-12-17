// Zone outlines on the garden plan: points are fractions (0..1) of the plan's width and height.
export type Point = [number, number];

export function contains(poly: Point[], [x, y]: Point): boolean {
  let inside = false;
  for (let i = 0, j = poly.length - 1; i < poly.length; j = i++) {
    const [xi, yi] = poly[i], [xj, yj] = poly[j];
    if (yi > y !== yj > y && x < ((xj - xi) * (y - yi)) / (yj - yi) + xi) inside = !inside;
  }
  return inside;
}

function edgeDistance(poly: Point[], [x, y]: Point, aspect: number): number {
  let best = Infinity;
  for (let i = 0, j = poly.length - 1; i < poly.length; j = i++) {
    const ax = poly[j][0] * aspect, ay = poly[j][1], dx = poly[i][0] * aspect - ax, dy = poly[i][1] - ay;
    const len = dx * dx + dy * dy;
    const k = len ? Math.min(1, Math.max(0, ((x * aspect - ax) * dx + (y - ay) * dy) / len)) : 0;
    best = Math.min(best, Math.hypot(x * aspect - ax - k * dx, y - ay - k * dy));
  }
  return best;
}

/** Where to put a zone's label: the roomiest spot inside the outline. The mean of the corners can fall outside an
 *  L-shaped zone. `aspect` = plan width / height. */
export function labelPoint(poly: Point[], aspect = 1): Point {
  const xs = poly.map((p) => p[0]), ys = poly.map((p) => p[1]);
  const [x0, x1, y0, y1] = [Math.min(...xs), Math.max(...xs), Math.min(...ys), Math.max(...ys)];
  const mid: Point = [(x0 + x1) / 2, (y0 + y1) / 2];
  const off = (p: Point) => Math.hypot((p[0] - mid[0]) * aspect, p[1] - mid[1]);
  let best = mid, room = -1;
  const N = 24;
  for (let i = 1; i < N; i++) {
    for (let j = 1; j < N; j++) {
      const p: Point = [x0 + ((x1 - x0) * i) / N, y0 + ((y1 - y0) * j) / N];
      if (!contains(poly, p)) continue;
      const d = edgeDistance(poly, p, aspect);
      // A wide rectangle is equally roomy along its axis: then take the spot nearest to the middle.
      if (d > room + 1e-9 || (d > room - 1e-9 && off(p) < off(best))) [best, room] = [p, d];
    }
  }
  return best;
}

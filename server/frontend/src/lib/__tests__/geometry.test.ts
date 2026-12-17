import { describe, expect, it } from "vitest";
import { contains, labelPoint, type Point } from "../geometry";

const square: Point[] = [[0.2, 0.2], [0.6, 0.2], [0.6, 0.6], [0.2, 0.6]];
// A narrow strip with a block at its right end; the mean of the corners lies outside of it.
const lShape: Point[] = [[0, 0], [1, 0], [1, 1], [0.8, 1], [0.8, 0.1], [0, 0.1]];

describe("contains", () => {
  it("tells inside from outside", () => {
    expect(contains(square, [0.4, 0.4])).toBe(true);
    expect(contains(square, [0.7, 0.4])).toBe(false);
    expect(contains(lShape, [0.4, 0.5])).toBe(false);
  });
});

describe("labelPoint", () => {
  it("is the middle of a square", () => {
    const [x, y] = labelPoint(square);
    expect(x).toBeCloseTo(0.4, 5);
    expect(y).toBeCloseTo(0.4, 5);
  });
  it("is the middle of a wide rectangle, not its left end", () => {
    const [x, y] = labelPoint([[0.1, 0.4], [0.9, 0.4], [0.9, 0.5], [0.1, 0.5]], 1.5);
    expect(x).toBeCloseTo(0.5, 5);
    expect(y).toBeCloseTo(0.45, 5);
  });
  it("stays inside an L-shaped zone, where it is widest", () => {
    const p = labelPoint(lShape);
    expect(contains(lShape, p)).toBe(true);
    expect(p[0]).toBeGreaterThan(0.8);
  });
  it("survives an outline without any area", () => {
    expect(labelPoint([[0.1, 0.1], [0.2, 0.2], [0.3, 0.3]]).every(Number.isFinite)).toBe(true);
  });
});

import { describe, expect, it } from "vitest";
import { defaultImageId, defaultReleaseTag, newestFirst, versionKey } from "../firmware";

describe("firmware choices", () => {
  it("orders versions like the server (pre-releases before their release)", () => {
    const v = ["0.4.1", "0.5.0-rc.3", "0.4.0-rc.1", "0.5.0-rc.10", "0.4.0", "0.5.0-beta.1", "custom-build"];
    expect(newestFirst(v.map((version) => ({ version }))).map((x) => x.version)).toEqual([
      "0.5.0-rc.10", "0.5.0-rc.3", "0.5.0-beta.1", "0.4.1", "0.4.0", "0.4.0-rc.1", "custom-build",
    ]);
    expect(versionKey("0.5.0-dev")).toBeNull();
  });

  it("offers the newest stable release for import, else the newest", () => {
    const releases = [
      { tag: "v0.5.0-rc.3", version: "0.5.0-rc.3", prerelease: true },
      { tag: "v0.4.3", version: "0.4.3", prerelease: true }, // no suffix, still a GitHub pre-release
      { tag: "v0.4.1", version: "0.4.1", prerelease: false },
      { tag: "v0.4.0", version: "0.4.0", prerelease: false },
    ];
    expect(defaultReleaseTag(releases)).toBe("v0.4.1");
    expect(defaultReleaseTag(releases.filter((r) => r.prerelease))).toBe("v0.5.0-rc.3");
    expect(defaultReleaseTag([])).toBe("");
  });

  it("offers the newest image of a stable release for sending", () => {
    const images = [
      { id: 7, version: "0.5.0-rc.3", release_tag: "v0.5.0-rc.3" },
      { id: 3, version: "0.4.0", release_tag: "v0.4.0" },
      { id: 5, version: "0.4.1", release_tag: "v0.4.1" },
      { id: 6, version: "0.4.3", release_tag: "v0.4.3" },
      { id: 8, version: "0.4.1", release_tag: "" }, // own upload, origin unknown
    ];
    const stable = new Set(["v0.4.1", "v0.4.0"]);
    expect(defaultImageId(images, stable)).toBe(5);
    expect(defaultImageId(images, new Set())).toBe(7); // no stable image: newest
    expect(defaultImageId(images, null)).toBe(7); // no release list: newest
    expect(defaultImageId([], stable)).toBeUndefined();
  });
});

// Firmware choices in Settings -> Firmware. "Stable" means a GitHub release that is not a pre-release (Promote
// after a HIL report); the server's release list is the only source of that flag.

const PRE_RANK: Record<string, number> = { alpha: 0, beta: 1, rc: 2 };

/** Sort key like gcserver.firmware.version_key: 0.4.0-rc.1 < 0.4.0 < 0.4.1. Null for other version strings. */
export function versionKey(version: string): number[] | null {
  const m = /^(\d+)\.(\d+)\.(\d+)(?:-(alpha|beta|rc)\.(\d+))?$/.exec(version);
  if (!m) return null;
  return [Number(m[1]), Number(m[2]), Number(m[3]), m[4] ? 0 : 1, m[4] ? PRE_RANK[m[4]] : 0, m[5] ? Number(m[5]) : 0];
}

function cmpKeys(a: number[], b: number[]): number {
  for (let i = 0; i < a.length; i++) if (a[i] !== b[i]) return a[i] - b[i];
  return 0;
}

/** Newest version first; versions that are not release numbers keep their order after the others. */
export function newestFirst<T extends { version: string }>(items: T[]): T[] {
  return items
    .map((item, i) => ({ item, i, key: versionKey(item.version) }))
    .sort((a, b) => {
      if (a.key && b.key) return cmpKeys(b.key, a.key) || a.i - b.i;
      if (a.key) return -1;
      if (b.key) return 1;
      return a.i - b.i;
    })
    .map((x) => x.item);
}

/** True when `version` is a release before `installed`; unknown version strings (local builds) are never "older".
 * The server makes the same comparison and asks for a separate confirmation. */
export function isOlder(version: string, installed: string): boolean {
  const a = versionKey(version);
  const b = versionKey(installed);
  return !!a && !!b && cmpKeys(a, b) < 0;
}

type Release = { tag: string; version: string; prerelease: boolean };

/** Release offered for import by default: the newest stable one, else the newest of all. Releases older than the
 * firmware of every controller are not offered while there is something newer. */
export function defaultReleaseTag(releases: Release[], installed: string[] = []): string {
  const all = newestFirst(releases);
  const useful = all.filter((r) => !installed.length || installed.some((v) => !isOlder(r.version, v)));
  const sorted = useful.length ? useful : all;
  return (sorted.find((r) => !r.prerelease) ?? sorted[0])?.tag ?? "";
}

type Image = { id: number; version: string; release_tag: string };

/** Image offered for sending by default: the newest one imported from a stable release; without a release list
 * (GitHub unreachable) or without a stable image, the newest one. Never one older than the installed firmware
 * (undefined: nothing to offer): going back is possible only as a choice of the user. */
export function defaultImageId(images: Image[], stableTags: Set<string> | null, installed = ""): number | undefined {
  const sorted = newestFirst(images).filter((i) => !isOlder(i.version, installed));
  const stable = stableTags ? sorted.find((i) => i.release_tag !== "" && stableTags.has(i.release_tag)) : undefined;
  return (stable ?? sorted[0])?.id;
}

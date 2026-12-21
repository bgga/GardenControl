import { useCallback, useEffect, useRef, useState } from "react";
import { api, ApiError } from "./api";
import { useStore } from "./store";

/** Loads `path` and again whenever it or `deps` change. `key` names what the data is about (default: the path). After an
 * error the previous data stays only while the key is the same: a chart of another sensor would be a wrong answer. */
export function useApi<T>(path: string | null, deps: unknown[] = [], key: string | null = path) {
  const [data, setData] = useState<T | null>(null);
  const [error, setError] = useState<ApiError | null>(null);
  const [loading, setLoading] = useState(false);
  const seq = useRef(0);
  const loadedKey = useRef<string | null>(null);
  const live = useStore((s) => s.ws === "live");
  const load = useCallback(async () => {
    if (!path) return;
    const my = ++seq.current;
    setLoading(true);
    try {
      const r = await api.get<T>(path);
      if (my === seq.current) {
        setData(r);
        loadedKey.current = key;
        setError(null);
      }
    } catch (e) {
      if (my === seq.current) {
        setError(e instanceof ApiError ? e : new ApiError(0, { error: "network" }));
        if (loadedKey.current !== key) setData(null);
      }
    } finally {
      if (my === seq.current) setLoading(false);
    }
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [path, ...deps]);
  useEffect(() => {
    load();
  }, [load]);
  // Back in touch with the server: what failed meanwhile loads by itself.
  const failed = error !== null;
  useEffect(() => {
    if (live && failed) load();
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [live]);
  return { data, error, loading, reload: load, setData };
}

/** Re-render every second (countdowns). */
export function useTick(ms = 1000) {
  const [, set] = useState(0);
  useEffect(() => {
    const id = setInterval(() => set((x) => x + 1), ms);
    return () => clearInterval(id);
  }, [ms]);
}

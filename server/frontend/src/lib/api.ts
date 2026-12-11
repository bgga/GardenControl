// Fetch wrapper: same-origin cookie session + CSRF header on mutations. Errors carry the server's code.
export class ApiError extends Error {
  status: number;
  code: string;
  body: Record<string, unknown>;
  constructor(status: number, body: Record<string, unknown>) {
    super(String(body.error ?? status));
    this.status = status;
    this.code = String(body.error ?? `http_${status}`);
    this.body = body;
  }
}

let csrf = "";
export function setCsrf(v: string) {
  csrf = v;
}
let onUnauthorized: () => void = () => {};
export function setUnauthorizedHandler(fn: () => void) {
  onUnauthorized = fn;
}

async function request<T>(method: string, path: string, body?: unknown, raw?: { data: BodyInit; type: string }): Promise<T> {
  const headers: Record<string, string> = { Accept: "application/json" };
  if (method !== "GET" && csrf) headers["X-CSRF-Token"] = csrf;
  let payload: BodyInit | undefined;
  if (raw) {
    headers["Content-Type"] = raw.type;
    payload = raw.data;
  } else if (body !== undefined) {
    headers["Content-Type"] = "application/json";
    payload = JSON.stringify(body);
  } else if (method !== "GET") {
    headers["Content-Type"] = "application/json";
    payload = "{}";
  }
  const r = await fetch(`/api/${path}`, { method, headers, body: payload, credentials: "same-origin" });
  const text = await r.text();
  let data: unknown = {};
  try {
    data = text ? JSON.parse(text) : {};
  } catch {
    data = { error: `http_${r.status}` };
  }
  if (!r.ok) {
    if (r.status === 401 && !path.startsWith("auth/login") && !path.startsWith("setup")) onUnauthorized();
    throw new ApiError(r.status, (data ?? {}) as Record<string, unknown>);
  }
  return data as T;
}

export const api = {
  get: <T>(p: string) => request<T>("GET", p),
  post: <T>(p: string, b?: unknown) => request<T>("POST", p, b),
  put: <T>(p: string, b?: unknown) => request<T>("PUT", p, b),
  patch: <T>(p: string, b?: unknown) => request<T>("PATCH", p, b),
  del: <T>(p: string) => request<T>("DELETE", p),
  upload: <T>(method: string, p: string, data: BodyInit, type: string) => request<T>(method, p, undefined, { data, type }),
};

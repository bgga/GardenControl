// Small global store (useSyncExternalStore) fed by the WebSocket feed; pages fetch details over REST.
import { useSyncExternalStore } from "react";
import { api, setCsrf } from "./api";
import type { CommandResult, Device, Notification, User } from "./types";

export interface Toast { id: number; kind: "ok" | "warn" | "error"; text: string }

interface State {
  user: User | null;
  // Map, not a plain object: device ids come from the network and must never reach Object.prototype keys.
  devices: ReadonlyMap<string, Device>;
  ws: "connecting" | "live" | "down";
  unread: number;
  mqttConnected: boolean | null;
  toasts: Toast[];
  lastCommand: CommandResult | null;
  eventTick: number;
  alarmTick: number; // the server's alarm list changed
  devicesLoaded: boolean;
}

let state: State = { user: null, devices: new Map(), ws: "down", unread: 0, mqttConnected: null, toasts: [], lastCommand: null, eventTick: 0, alarmTick: 0, devicesLoaded: false };
const listeners = new Set<() => void>();

function set(patch: Partial<State>) {
  state = { ...state, ...patch };
  listeners.forEach((l) => l());
}

export const store = {
  get: () => state,
  subscribe(fn: () => void) {
    listeners.add(fn);
    return () => listeners.delete(fn);
  },
  setUser(u: User | null, csrf?: string) {
    if (csrf !== undefined) setCsrf(csrf);
    set({ user: u });
    if (u) connect();
    else disconnect();
  },
  setDevices(list: Device[]) {
    const now = Date.now();
    set({ devices: new Map(list.map((d) => [d.device_id, { ...d, received_at: now }])), devicesLoaded: true });
  },
  upsertDevice(d: Device) {
    const devices = new Map(state.devices);
    devices.set(d.device_id, { ...d, received_at: Date.now() });
    set({ devices });
  },
  setUnread(n: number) {
    set({ unread: n });
  },
  toast(kind: Toast["kind"], text: string) {
    const t = { id: Date.now() + Math.random(), kind, text };
    set({ toasts: [...state.toasts.slice(-3), t] });
    setTimeout(() => set({ toasts: state.toasts.filter((x) => x.id !== t.id) }), kind === "error" ? 8000 : 4500);
  },
  dismiss(id: number) {
    set({ toasts: state.toasts.filter((x) => x.id !== id) });
  },
};

export function useStore<T>(sel: (s: State) => T): T {
  return useSyncExternalStore(store.subscribe, () => sel(state));
}

// ---- WebSocket ----------------------------------------------------------------------------------------------
let ws: WebSocket | null = null;
let retry = 0;
let timer: number | undefined;
let wanted = false;

function connect() {
  wanted = true;
  if (ws) return;
  set({ ws: "connecting" });
  const proto = location.protocol === "https:" ? "wss:" : "ws:";
  const sock = new WebSocket(`${proto}//${location.host}/api/ws`);
  ws = sock;
  sock.onopen = () => {
    retry = 0;
    set({ ws: "live" });
  };
  sock.onmessage = (ev) => {
    let msg: { type: string; data: any };
    try {
      msg = JSON.parse(ev.data);
    } catch {
      return;
    }
    switch (msg.type) {
      case "hello":
        // After a break the lists may have missed something: load them again, not only the controllers.
        if (state.devicesLoaded) set({ eventTick: state.eventTick + 1, alarmTick: state.alarmTick + 1 });
        store.setDevices(msg.data.devices as Device[]);
        break;
      case "alarms":
        set({ alarmTick: state.alarmTick + 1 });
        break;
      case "device":
        store.upsertDevice(msg.data as Device);
        break;
      case "device_removed": {
        const devices = new Map(state.devices);
        devices.delete(msg.data.device_id);
        set({ devices });
        break;
      }
      case "command":
        set({ lastCommand: msg.data as CommandResult });
        break;
      case "notification":
        set({ unread: state.unread + 1 });
        if ((msg.data as Notification).level !== "info") store.toast("warn", `${msg.data.device_id || ""} ${msg.data.code}`);
        break;
      case "event":
        set({ eventTick: state.eventTick + 1 });
        break;
      case "system":
        if ("mqtt_connected" in msg.data) set({ mqttConnected: !!msg.data.mqtt_connected });
        break;
    }
  };
  sock.onclose = () => {
    ws = null;
    set({ ws: "down" });
    if (!wanted) return;
    retry = Math.min(retry + 1, 6);
    timer = window.setTimeout(connect, 500 * 2 ** retry);
  };
}

function disconnect() {
  wanted = false;
  if (timer) clearTimeout(timer);
  ws?.close();
  ws = null;
}

export async function refreshDevices() {
  const r = await api.get<{ devices: Device[] }>("devices");
  store.setDevices(r.devices);
}

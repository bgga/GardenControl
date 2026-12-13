// GardenControl firmware installer (GitHub Pages). Lists the published releases from firmware/index.json and
// enables ESP Web Tools install buttons only after the safety acknowledgements. No data leaves the browser.
import "./vendor/esp-web-tools/install-button.js";

const T = {
  pl: {
    subtitle: "— instalator firmware (ESP32-S3, Web Serial)",
    warning: "<strong>Wydania „stabilna — HIL zaliczony”</strong> przeszły testy sprzętowe na płytce, ale <strong>bez obciążeń</strong> (raport w docs/hil-reports). Wydania <strong>UNVERIFIED_HARDWARE</strong> (pre-release) testów na płytce nie przeszły. Zawsze instaluj na płytce na stole, <strong>bez podłączonych elektrozaworów i innych obciążeń przekaźników</strong>. Nowa płytka: najpierw obraz <em>commissioning</em> (zawsze rozbrojony), potem procedura HIL z docs/HARDWARE_VALIDATION.md. Przed podłączeniem zaworów potrzebne jest niezależne odcięcie ich zasilania — w trybie pobierania przekaźnik może zostać włączony (docs/SAFETY.md).",
    checks: "Zanim zainstalujesz",
    bench: "Płytka Waveshare ESP32-S3-ETH-8DI-8RO leży na stole i nie ma podłączonych zaworów ani innych obciążeń.",
    unverified: "Rozumiem, że wersje oznaczone UNVERIFIED_HARDWARE nie przeszły testów sprzętowych.",
    gate: "Obraz sterownika (controller): bramka sprzętowa na obrazie commissioning została już zaliczona.",
    browser: "Wymaga przeglądarki z Web Serial (Chrome lub Edge na komputerze) i połączenia HTTPS. Wymazanie pamięci usuwa konfigurację i hasło.",
    none: "Brak opublikowanych wydań. Wydania powstają z tagów vX.Y.Z (workflow Release).",
    commissioning: "Commissioning (testy na stole)",
    controller: "Sterownik (controller)",
    install: "Zainstaluj",
    unsupported: "Ta przeglądarka nie obsługuje Web Serial.",
    notAllowed: "Instalacja wymaga HTTPS.",
    stable: "stabilna — HIL zaliczony",
    prerelease: "UNVERIFIED_HARDWARE",
    local: "kompilacja lokalna",
    commit: "commit",
    release: "wydanie na GitHub",
    verify: "Weryfikacja: każde wydanie ma plik SHA256SUMS i atestację pochodzenia buildu. Po pobraniu: <code>sha256sum -c SHA256SUMS</code> oraz <code>gh attestation verify &lt;plik&gt; --repo {repo}</code>. Sumy SHA-256 obrazów aplikacji poniżej odpowiadają manifestowi wydania.",
    footer: "GardenControl · instalator oparty na ESP Web Tools {ewt} (Apache-2.0, dołączony lokalnie)",
  },
  en: {
    subtitle: "— firmware installer (ESP32-S3, Web Serial)",
    warning: "<strong>Releases marked “stable — HIL passed”</strong> passed hardware tests on the board, but <strong>without loads</strong> (report in docs/hil-reports). <strong>UNVERIFIED_HARDWARE</strong> releases (pre-releases) have not passed tests on the board. Always install on a board on the bench <strong>with no solenoid valves or other relay loads connected</strong>. New board: start with the <em>commissioning</em> image (always disarmed), then follow the HIL procedure in docs/HARDWARE_VALIDATION.md. Before connecting valves, install an independent cut-off of their power supply — a relay may stay on in download mode (docs/SAFETY.md).",
    checks: "Before installing",
    bench: "The Waveshare ESP32-S3-ETH-8DI-8RO board is on the bench with no valves or other loads connected.",
    unverified: "I understand that UNVERIFIED_HARDWARE versions have not passed hardware tests.",
    gate: "Controller image: the hardware gate on the commissioning image has already passed.",
    browser: "Requires a browser with Web Serial (desktop Chrome or Edge) and HTTPS. Erasing the flash deletes the configuration and the password.",
    none: "No published releases yet. Releases are created from vX.Y.Z tags (Release workflow).",
    commissioning: "Commissioning (bench tests)",
    controller: "Controller",
    install: "Install",
    unsupported: "This browser does not support Web Serial.",
    notAllowed: "Installing requires HTTPS.",
    stable: "stable — HIL passed",
    prerelease: "UNVERIFIED_HARDWARE",
    local: "local build",
    commit: "commit",
    release: "GitHub release",
    verify: "Verification: every release has a SHA256SUMS file and a build provenance attestation. After downloading: <code>sha256sum -c SHA256SUMS</code> and <code>gh attestation verify &lt;file&gt; --repo {repo}</code>. The application image SHA-256 values below match the release manifest.",
    footer: "GardenControl · installer based on ESP Web Tools {ewt} (Apache-2.0, bundled locally)",
  },
};

let lang = localStorage.getItem("gc_installer_lang") === "en" ? "en" : "pl";
let index = { releases: [], repo: "", esp_web_tools: "" };
const $ = (id) => document.getElementById(id);
const t = (k, vars = {}) => T[lang][k].replace(/\{(\w+)\}/g, (_, v) => vars[v] ?? "");

function el(tag, attrs = {}, ...kids) {
  const e = document.createElement(tag);
  for (const [k, v] of Object.entries(attrs)) {
    if (k === "class") e.className = v;
    else if (k === "text") e.textContent = v;
    else e.setAttribute(k, v);
  }
  for (const k of kids) if (k) e.append(k);
  return e;
}

function allowed(release, image) {
  if (!$("ack-bench").checked) return false;
  if (release.status !== "stable" && !$("ack-unverified").checked) return false;
  if (image === "controller" && !$("ack-gate").checked) return false;
  return true;
}

function installButton(release, image) {
  const btn = el("button", { slot: "activate", type: "button", class: "primary", text: t("install") });
  const ewt = el("esp-web-install-button", { manifest: release.images[image].manifest },
    btn,
    el("span", { slot: "unsupported", class: "muted", text: t("unsupported") }),
    el("span", { slot: "not-allowed", class: "muted", text: t("notAllowed") }));
  btn.dataset.version = release.version;
  btn.dataset.image = image;
  return ewt;
}

function render() {
  document.documentElement.lang = lang;
  for (const [id, key] of [["subtitle", "subtitle"], ["checks-title", "checks"], ["ack-bench-text", "bench"],
    ["ack-unverified-text", "unverified"], ["ack-gate-text", "gate"], ["browser-note", "browser"]]) {
    $(id).textContent = t(key);
  }
  $("warning").innerHTML = t("warning");  // static, trusted strings only
  const repo = index.repo || "<owner>/GardenControl";
  $("verify").innerHTML = t("verify", { repo: repo.replace(/[<>&]/g, (c) => ({ "<": "&lt;", ">": "&gt;", "&": "&amp;" })[c]) });
  $("footer").textContent = t("footer", { ewt: index.esp_web_tools });
  const list = $("releases");
  list.replaceChildren();
  if (!index.releases.length) list.append(el("p", { class: "card muted", text: t("none") }));
  for (const r of index.releases) {
    const badge = el("span", { class: `badge ${r.status}`, text: t(r.status) });
    const head = el("div", { class: "row" }, el("h2", { text: `GardenControl ${r.version}` }), badge);
    const meta = el("p", { class: "muted" }, `${t("commit")} ${r.git_commit.slice(0, 12)} · ${r.built_utc}`);
    if (index.repo && r.status !== "local") {
      meta.append(" · ", el("a", { href: `https://github.com/${index.repo}/releases/tag/${encodeURIComponent(r.tag)}`, rel: "noopener", text: t("release") }));
    }
    const rows = el("div", { class: "images" });
    for (const image of ["commissioning", "controller"]) {
      const img = r.images[image];
      rows.append(el("div", { class: "image" },
        el("div", {}, el("strong", { text: t(image) }), el("div", { class: "hash", text: `SHA-256 ${img.app_sha256}` })),
        installButton(r, image)));
    }
    list.append(el("section", { class: "card" }, head, meta, rows));
  }
  updateButtons();
}

function updateButtons() {
  for (const btn of document.querySelectorAll("button[data-image]")) {
    const r = index.releases.find((x) => x.version === btn.dataset.version);
    btn.disabled = !r || !allowed(r, btn.dataset.image);
  }
}

for (const b of document.querySelectorAll("[data-lang]")) {
  b.addEventListener("click", () => { lang = b.dataset.lang; localStorage.setItem("gc_installer_lang", lang); render(); });
}
for (const id of ["ack-bench", "ack-unverified", "ack-gate"]) $(id).addEventListener("change", updateButtons);

fetch("firmware/index.json", { cache: "no-store" })
  .then((r) => (r.ok ? r.json() : { releases: [] }))
  .then((j) => { index = j; render(); })
  .catch(() => render());
render();
